结合 `000final/004camrecorder/camrecorder` 里的实际代码，详细讲解 AVI 的编码和落盘过程，最后再对比“一般通用过程”。

---

## 一、整体架构：三个线程 + 一个“最新帧交换区”

```
CameraCapture 线程          FrameStore (最新单帧+版本号)        AviRecorderWorker 线程
V4L2 采集 30FPS RGB565  ──►  QMutex + QWaitCondition  ──►  每2帧取1帧 → JPEG编码 → 写AVI
        │                                                    │
   预览线程读 latest()                              finalize + fsync + 改名 .avi.part → .avi
```

- **采集线程**（`cameracapture.cpp`）：V4L2 MMAP 方式从 `/dev/video1` 拿 640×480 RGB565 帧（`kCaptureFps = 30`），`captureOneFrame()` 里把帧拷成 `QByteArray` 后调用 `m_frameStore->publish(...)`。
- **FrameStore**（`framestore.cpp`）：不是队列，而是**只保留最新一帧**的交换区。`publish()` 里 `++m_generation` 加版本号并 `wakeAll()`；`waitForNewFrame(previousGeneration, timeout, &frame)` 在版本号没变时阻塞等待。这样做的意义：**录像线程编码慢了就自然丢帧，绝不会反过来阻塞采集**，预览和推流也共享同一份数据。
- **录像线程**（`avirecorderworker.cpp`）：独立的 `QThread`，从交换区取帧做降采样、编码、写盘。

## 二、录像线程主循环

`AviRecorderWorker::run()`（avirecorderworker.cpp:50-104）：

```cpp
AviWriter writer;
writer.open(m_partPath, 640, 480, kRecordFps=15, kJpegQuality=85);  // 1. 建文件+写头
Q_EMIT recordingStarted();

while (m_stopRequested == 0) {
    if (!m_frameStore->waitForNewFrame(previousGeneration, 100, &frame))
        continue;                        // 100ms 超时轮询停止标志
    if ((capturedFrames++ % 2) != 0)     // 2. 30FPS 采集 → 每两帧取一帧 = 15FPS 录像
        continue;
    writer.appendFrame(frame);           // 3. 编码+写一帧
}
writer.finalize();                       // 4. 写索引、回填头、fsync
QFile::rename(m_partPath, m_finalPath);  // 5. .part → .avi 原子改名
```

要点：
- **降帧**：摄像头固定 30FPS，录像按 `kCaptureToRecordDivider = 2` 隔帧取样成 15FPS，降低 U 盘带宽和 CPU 负担。
- **停止是协作式的**：`requestStop()` 置原子标志并 `wakeAll()`，让阻塞在 `waitForNewFrame` 的线程立刻醒来退出，不需要粗暴 terminate。
- **失败路径**：任何一步失败都 `writer.abort()`（只 fclose，不写收尾），`.part` 文件保留供排查，绝不报告为成功。

## 三、AVI 文件是什么：RIFF 容器结构

本项目的文件结构（`buildHeader()` 构造的 232 字节头）：

```
RIFF [总长-8] 'AVI '
├── LIST 200 'hdrl'
│   ├── avih 56        主头：帧间隔 1000000/fps、总帧数、建议缓冲、宽高
│   └── LIST 124 'strl'
│       ├── strh 64    流头：'vids'/'MJPG'、帧率(fps/1)、长度(帧数)
│       └── strf 40    BITMAPINFOHEADER：宽、高(负数=自上而下)、24bit、'MJPG'
├── LIST ??? 'movi'    ★ 真正的媒体数据
│   ├── 00dc [JPEG大小] <一帧JPEG>
│   ├── 00dc [JPEG大小] <一帧JPEG>
│   └── ...
└── idx1 [帧数*16]     ★ 索引：每帧16字节 {fourcc, flags, offset, size}
```

AVI 的关键特征（也是后面“回填”的原因）：**所有长度字段都在数据之前**，而录像开始时根本不知道总帧数和总大小。

## 四、编码过程：RGB565 → JPEG（帧内编码）

`AviWriter::encodeJpeg()`（aviwriter.cpp:347-423）分三步：

**1) 色彩空间转换（逐行手写位运算）**

```cpp
const quint16 pixel = source[0] | (source[1] << 8);   // RGB565 小端像素
destination[0] = (pixel >> 8) & 0xf8;   // R：高5位
destination[1] = (pixel >> 3) & 0xfc;   // G：中6位
destination[2] = (pixel << 3) & 0xf8;   // B：低5位
```
libjpeg 不吃 RGB565，所以每行先转成 3 字节/像素的 RGB888，再喂给 `jpeg_write_scanlines()`。

**2) libjpeg 标准压缩流程**

```cpp
jpeg_create_compress(&c);
jpeg_mem_dest(&c, &out, &outSize);   // 压缩到内存，不落盘
c.image_width = 640; c.image_height = 480;
c.in_color_space = JCS_RGB;
jpeg_set_defaults(&c);
jpeg_set_quality(&c, 85, TRUE);      // JPEG 质量 85
jpeg_start_compress(&c, TRUE);
while (next_scanline < height)
    jpeg_write_scanlines(&c, rowPointer, 1);  // 一行一行喂
jpeg_finish_compress(&c);
jpeg_destroy_compress(&c);
```

**3) 错误处理（C 库的 setjmp/longjmp 惯用法）**

libjpeg 出错默认直接 `exit()` 进程，所以代码自定义 `error_exit`，在里面 `longjmp` 跳回函数开头的 `setjmp`，然后统一清理。注意第 352 行注释：**编码状态全部放堆上**（`JpegEncodeState *state = new ...`），因为 C 标准规定 `longjmp` 跨越后局部非 volatile 自动变量的值是不确定的，放在堆上才安全。

**MJPEG 的本质**：AVI 里每帧就是一个独立完整的 JPEG，**没有帧间预测、没有 GOP/I/B 帧概念**，所以每个 `00dc` chunk 都是关键帧（索引里 flags 写 `0x10 = AVIIF_KEYFRAME`）。代价是压缩率远低于 H.264（码率高、文件大），换来的是极低 CPU（IMX6ULL 无硬编码 H.264 时也能实时跑）和断电任意点都可解码的健壮性。

## 五、落盘过程：四步走

### 1. open()：先写一个“占位头”的 `.avi.part`

```cpp
m_file = std::fopen(partPath, "wb");   // 注意：写的是 .avi.part 临时文件
const QByteArray header = buildHeader();  // 232 字节，长度字段留 0/占位
writeBytes(header);
```

初始头里 `RIFF size`(偏移4)、`avih.dwTotalFrames`(48)、`dwSuggestedBufferSize`(60)、`strh` 长度(140)、缓冲大小(144)、`movi` LIST 大小(224) **都还不知道，先不填**。

### 2. appendFrame()：一帧一帧追加（aviwriter.cpp:142-189）

每帧做四件事：

```cpp
encodeJpeg(frame, &jpeg);                     // 编码成 JPEG
m_index.append({m_chunkOffset, jpeg.size()}); // 记录索引（先存内存）
putFourcc(chunkHeader, "00dc");               // chunk 四字符码
putLe32(chunkHeader + 4, jpeg.size());        // chunk 长度
writeBytes(chunkHeader, 8);                   // 写 chunk 头
writeBytes(jpeg.constData(), jpeg.size());    // 写 JPEG 数据
if (jpeg.size() & 1) writeBytes(&pad, 1);     // RIFF 规定：奇数字节补 1 字节对齐
m_chunkOffset += 8 + size;                    // 维护相对 movi 起点的偏移
```

注意**失败回滚**：写盘失败时 `m_index.removeLast()`，保证内存索引和文件内容一致。此时数据以 `fwrite` 进入 C 库缓冲/Page Cache，还没真正落物理盘。

### 3. finalize()：写索引 + 回填头 + 强制同步（aviwriter.cpp:194-268）

这是 AVI 收尾最核心的一步，顺序不能乱：

```cpp
const long moviEnd = ftell(m_file);          // movi 结束位置

// (a) 写 idx1 索引：每帧 16 字节
putFourcc("idx1"); putLe32(m_index.size() * 16);
for (entry : m_index)
    { "00dc", 0x10 /*AVIIF_KEYFRAME*/, entry.offset, entry.size }

fflush(m_file);                              // 先把数据全部推给内核
const long fileSize = ftell(m_file);         // 现在才知道总大小

// (b) fseek 回填 6 个长度字段
patchLe32(4,   fileSize - 8);                // RIFF 总长
patchLe32(48,  m_frames);                    // avih 总帧数
patchLe32(60,  m_maxFrameSize);              // 主头建议缓冲
patchLe32(140, m_frames);                    // strh 播放长度(帧)
patchLe32(144, m_maxFrameSize);              // 流头建议缓冲
patchLe32(224, moviEnd - 232 + 4);           // movi LIST 大小

// (c) 双重同步后关闭
fflush(m_file);
fsync(fileno(m_file));                       // ★ 强制内核把数据刷到 U 盘物理介质
fclose(m_file);
```

`fsync` 在这里非常重要：目标是 **U 盘（可随时拔出的介质）**，只 `fclose` 的话数据可能还在内核缓存里，拔盘就丢。`fsync` 强制等待块设备真正写完才继续。

### 4. 改名：`.avi.part` → `.avi`

```cpp
if (QFile::exists(m_finalPath) || !QFile::rename(m_partPath, m_finalPath))
    ...  // 失败则报"改名失败"，不假装成功
Q_EMIT recordingFinished(true, m_finalPath, ...);
```

`rename` 在同一文件系统上是**原子操作**。这样保证了一个不变式：**只要用户看到 `.avi` 文件，它一定是已经完整收尾并 fsync 过的可播放文件**；中途断电/拔盘只会留下 `.part` 残骸，不会被误认为有效录像。UI 上也配合：`requestExit()` 在录像中直接拒绝退出，`~AviRecorderWorker` 里 `wait(5000)` 保证线程收完尾。

## 六、一般（通用）的编码落盘过程长什么样

把上面的特例抽象掉，任何录像系统都是同一条流水线：

```
采集 ──► 预处理 ──► 压缩编码 ──► 复用封装(mux) ──► 缓冲写盘 ──► 收尾(trailer) ──► 可用化
```

| 阶段 | 本项目 | 通用做法（如 ffmpeg） |
|---|---|---|
| 采集 | V4L2 MMAP + FrameStore 交换区 | 同类：Camera/V4L2/MediaCodec，队列或最新帧 |
| 预处理 | RGB565→RGB888 手写转换 | 色彩空间/缩放/去交织（swscale 等） |
| 编码 | libjpeg 逐帧 MJPEG（帧内） | H.264/H.265 帧间编码（I/P/B 帧、GOP、参考帧、码控） |
| 封装 | 手写 RIFF/AVI：movi chunk + idx1 | `avformat_write_header()` → `av_write_frame()` |
| 收尾 | 写 idx1 + fseek 回填 6 处 + fsync + rename | `av_write_trailer()`（MP4 还要写/挪 moov box） |
| 可用化 | `.part` 原子改名 `.avi` | 同思路：临时文件 + rename，避免半截文件 |

**几条普遍规律，都能在这份代码里找到对应：**

1. **容器头里放长度 → 必须占位后回填**。AVI 的 RIFF size、movi 大小在文件开头；MP4 的 moov 同理（moov 在尾部也算一种“回填”，faststart 则是收尾后整体重排）。所以任何 muxer 都有“header 写占位 → 写数据 → trailer 收尾回填”三段式。

2. **写盘三件事：缓冲、对齐、同步**。数据先进用户态缓冲（fwrite）→ 内核 Page Cache（fflush）→ 物理介质（fsync）。对可拔出介质，fsync 不可省。RIFF 还要求 chunk 奇数字节补齐，这就是代码里那个 `padding`。

3. **索引与容错**。AVI 靠 idx1 支持随机 seek；MJPEG 每帧独立，任意断点都能解，所以这个设计对行车记录/哨兵这类“随时可能断电”的场景特别合适。反过来，H.264 必须定期插 I 帧（GOP），且断电时 GOP 尾部的 P/B 帧全废，所以可靠录像通常还要配“断电后只保留到最后一个 I 帧”的恢复逻辑。

4. **线程解耦 + 丢弃策略**。采集与编码落盘解耦是嵌入式录像的标配；用“最新帧+版本号”的交换区，宁可丢帧也不让慢消费者拖垮采集，这份代码是一个很干净的教科书实现。

5. **最终文件只能“原子出现”**。`.part` → `rename` 的模式保证用户看到的要么是完整文件、要么没有文件，这是所有落盘类应用（录像、下载、日志）通用的技巧。

**一句话总结**：这份代码把“通用录像流水线”里除帧间压缩外的每一步都手写了一遍——RGB565→JPEG 的帧内编码、RIFF 容器封装、占位头 + idx1 索引 + fseek 回填、fsync 落盘、原子改名——正因为全手动，它比调 ffmpeg 的方案更能说明 AVI 编码和落盘的本质过程。

---

## 相关链接与知识图谱贯通

### 1. 车载中控项目系列
- [[ALSA+mpg123]]：车载音频播放模块——纯 C 引擎、ALSA PCM 驱动与互斥条件变量多线程模型
- [[GStreamer+RTSP]]：车载流媒体推流——RTSP (TCP) 状态会话与 RTP (UDP) 实时视频推流

### 2. Linux 系统与驱动底层
- [[Linux IO]]：Linux 虚拟文件系统（VFS）、用户缓冲区、Page Cache 与 `fsync` 物理落盘原理
- [[字符设备驱动完整流程]]：V4L2 摄像头设备节点交互与 Linux 字符设备框架
- [[Linux线程]]：多线程架构（采集/交换/录像）、互斥锁、条件变量与生产者-消费者模型

### 3. 全局导航
- [[八股文知识图谱]]：嵌入式与系统开发知识图谱全景
- [[README]]：秋招求职知识库中枢导航