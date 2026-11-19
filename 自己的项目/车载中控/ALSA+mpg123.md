# 一、整体架构：三层设计

```javascript
┌──────────────────────────────────────────────────────────┐
│  Qt 层: AlsaPlayer.cpp (QObject)                         │
│  - 网络歌曲先由 Downloader 下载到本地缓存                    │
│  - 200ms 定时器轮询进度；把 C 回调转成 Qt 信号                │
├─────────────────────────────────────────────────────────┤
│  控制层: audio/alsa_engine.c (纯 C, 单例 Engine)           │
│  - 一条播放线程: 解码 → 软件音量 → 写 ALSA                   │
│  - 互斥锁 + 条件变量 + 标志位处理 play/pause/seek/stop       │
├──────────────────────────┬─────────────────────────────┤
│  解码层: mp3_decoder.c   │  设备层: alsa_player.c          │
│  (libmpg123 封装)        │  (libasound/ALSA 封装)         │
│  输出: 交错 S16 PCM      │  设备: "default" / CERU_ALSA_DEV│
└──────────────────────────┴───────────────────────────────┘
```

数据流一句话概括：

> **MP3 文件 → mpg123 逐帧解码 → 交错 S16 PCM（44100Hz/2ch）→ 软件音量缩放 → `snd_pcm_writei` 写入 ALSA 环形缓冲 → DMA → 声卡 codec → 扬声器**

---

# 二、MP3 解码部分（mpg123）——`mp3_decoder.c`

## 1. 全局初始化

```c
int mp3_global_init(void)  { return mpg123_init() == MPG123_OK ? 0 : -1; }
void mp3_global_exit(void) { mpg123_exit(); }
```

`mpg123_init()` 在 `engine_init()` 里被调用（只调一次，用 `g_mp3_inited` 防重复）。这是 libmpg123 的进程级初始化（建解码表、检测 CPU 特性选 SIMD 优化路径等），**必须在创建任何 handle 之前调用一次**。

## 2. 打开文件并锁定输出格式（`mp3_open`）

```c
d->mh = mpg123_new(NULL, &err);        // ① 创建解码器句柄（默认参数）
mpg123_open(d->mh, path);              // ② 打开 MP3 文件（内部读 ID3/第一帧头）
mpg123_getformat(d->mh, &r, &c, &enc); // ③ 探测采样率/声道数，如 44100/2
mpg123_format_none(d->mh);             // ④ 清空所有允许的输出格式
mpg123_format(d->mh, r, c, MPG123_ENC_SIGNED_16); // ⑤ 只允许"当前采样率+声道+S16"
```

关键点是 ④⑤ 两步。mpg123 解码器的“输出格式”是可协商的（S16、S32、float、8/16/24 位、各种采样率），**如果不锁定，一旦流中途格式变化，`mpg123_read` 会返回 `MPG123_NEW_FORMAT`，输出的字节布局也可能变**。这里强制锁定为“跟随文件原生采样率/声道 + 交错 S16”，这样：

- 解码层输出格式永远一致，下游 ALSA 只需按一种格式配置；
- 环形缓冲、每帧字节数的计算都简单（`frames × channels × 2` 字节）。

探测到的 `rate/channels` 会传给 `alsa_open`，保证 **ALSA 设备格式与解码输出严格一致**。

## 3. 逐段解码（`mp3_read`）——核心循环

```c
long mp3_read(Mp3Decoder *d, void *pcm, unsigned long frames)
{
    size_t want = frames * d->channels * 2;   // 期望字节数 (S16 = 2字节/样本)
    r = mpg123_read(d->mh, pcm, want, &done);
    ...
    return done / (channels * 2);             // 字节数换回"帧数"(1帧=1个采样点×所有声道)
}
```

`mpg123_read` 的三种关键返回值：

|返回值|含义|代码的处理|
|---|---|---|
|`MPG123_OK`|解出 `done` 字节 PCM|返回 `done/(channels*2)` 帧|
|`MPG123_DONE`|文件播完 (EOF)|返回 0，引擎据此判定“自然结束”|
|`MPG123_NEW_FORMAT`|流中途换了采样率/声道|重新 `getformat` + `format_none/format` 锁定后**继续循环读**（最多重试 4 次）|
|其他|解码错误|记录 `last_error/last_code`，返回 -1|

> 补充：这一层是**接口抽象层**——头文件注释里写明，如果板子上没有 libmpg123 只有 libmad，只需重写 `.c` 文件、保持 `mp3_open/mp3_read/mp3_seek...` 接口不变即可，上层完全不用动。

## 4. Seek 与时长（`mp3_seek_ms` / `mp3_duration_ms`）

- **seek**：把毫秒换算成“采样点位置”（`ms * rate / 1000`），交给 `mpg123_seek(SEEK_SET)`。mpg123 内部对 CBR 会用 Xing/VBRI 头或比特率估算直接定位文件字节偏移，对 VBR 会精确到帧边界。失败时兜底跳回文件头并返回 0。
- **时长**：首次调用 `mpg123_scan()` 扫描全文件得到总样本数，再换算毫秒并缓存（`duration_ms = -1` 表示未扫描）。代码里还有个很实际的嵌入式坑注释：

```c
/* ARM 32 位上 off_t 是 32 位 long, len * 1000 会溢出 32 位,
 * 必须先提升到 64 位再乘, 否则时长会算成 ~36s 之类的错误值 */
d->duration_ms = (long long)len * 1000 / d->rate;
```

---

# 三、ALSA 音频输出部分 —— `alsa_player.c`

## 1. 打开设备并配置硬件参数（`alsa_open`）

ALSA 的配置哲学是：**先取一个“全约束空间”，再逐项收缩（narrow），最后一次性 `snd_pcm_hw_params()` 提交生效**。代码严格遵循这个套路：

```c
snd_pcm_open(&d->pcm, dev, SND_PCM_STREAM_PLAYBACK, 0); // 打开 PCM 设备(回放方向)

snd_pcm_hw_params_any(pcm, hw);                          // ① 取设备支持的完整参数空间
snd_pcm_hw_params_set_access(..., SND_PCM_ACCESS_RW_INTERLEAVED); // ② 读写方式: 交错RW
snd_pcm_hw_params_set_format(..., SND_PCM_FORMAT_S16_LE);         // ③ 样本格式: 小端S16
snd_pcm_hw_params_set_channels(..., channels);           // ④ 声道数(跟随MP3)
snd_pcm_hw_params_set_rate_near(..., &r);                // ⑤ 采样率(取最接近值)
if (r != rate) { ...报错退出; }                          //    严格校验,不允许偏差
```

- `SND_PCM_ACCESS_RW_INTERLEAVED`：表示应用自己准备缓冲、以"写函数"方式送数据，且左右声道样本交错存放（L R L R...），与 mpg123 的输出布局天然匹配，不需要任何重排。
- `set_rate_near` 是"就近协商"：硬件不支持 44100 时 ALSA 会返回最接近的可支持值，代码里校验返回值必须等于请求值才继续，防止出现变速播放。

### 缓冲区结构：buffer 与 period

```c
snd_pcm_uframes_t buf_frames = 16384;  /* ~370ms @44.1kHz */
snd_pcm_uframes_t per_frames = 4096;   /* ~93ms */
snd_pcm_hw_params_set_buffer_size_near(..., &buf_frames);
snd_pcm_hw_params_set_period_size_near(..., &per_frames);
snd_pcm_hw_params(d->pcm, hw);         // 提交,参数从此生效
```

这是理解 ALSA 输出的核心概念。声卡驱动内部维护一个**环形缓冲区（DMA buffer）**：

```javascript
环形缓冲区 (16384 帧 ≈ 370ms)
┌────────────┬────────────┬────────────┬────────────┬─────┐
│  period 0  │  period 1  │  period 2  │  period 3  │ ... │
│  4096帧    │  4096帧    │  4096帧    │  4096帧    │     │
└────────────┴────────────┴────────────┴────────────┴─────┘
     └── 每播完一个 period, DMA 中断一次, 腾出空间让应用继续写 ──┘
```

- **buffer**：驱动整体缓冲，抗调度抖动的余量。太小 → 应用稍有延迟就 underrun（爆音/卡顿）；太大 → stop/seek 响应慢、延迟高。
- **period**：DMA 传输/中断的最小单位。每播完一个 period 产生一次硬件中断，也是 `snd_pcm_writei` 能"批量推进"的粒度。4096 帧 @44.1kHz ≈ 93ms。

### 软件参数（sw_params）——控制启动/唤醒时机

```c
snd_pcm_sw_params_set_start_threshold(d->pcm, sw, buf_frames / 2); // 写满一半才开始真正播放
snd_pcm_sw_params_set_avail_min(d->pcm, sw, per_frames);           // 可写空间>=一个period才唤醒写线程
snd_pcm_sw_params_set_stop_threshold(d->pcm, sw, buf_frames);      //  underrun 严重到空缓冲才自动停
snd_pcm_sw_params(d->pcm, sw);
```

- **start_threshold = buffer/2**：打开设备后先积累约 185ms 数据再启动 DMA 播放，避免一开机缓冲太空、来不及填造成"开头毛刺"。
- **avail_min = period**：决定写线程被唤醒的粒度。
- **stop_threshold = buffer**：缓冲彻底空了才自动停止（之后进入 XRUN 状态）。

## 2. 写数据（`alsa_write`）与错误恢复

```c
long alsa_write(AlsaDevice* d, const void* data, unsigned long frames)
{
    snd_pcm_sframes_t f = snd_pcm_writei(d->pcm, data, frames);
    if (f == -EPIPE) {              /* underrun */
        snd_pcm_prepare(d->pcm);    // 重新准备设备
        f = snd_pcm_writei(d->pcm, data, frames);  // 重写一次
    }
    else if (f == -ESTRPIPE) {      /* 设备被 suspend(如系统休眠) */
        while ((f = snd_pcm_resume(d->pcm)) == -EAGAIN)
            usleep(1000);           // 轮询等驱动恢复
        if (f < 0) { snd_pcm_prepare(d->pcm); f = snd_pcm_writei(...); }
    }
    return (long)f;
}
```

- `snd_pcm_writei` 是**阻塞写**：环形缓冲可用空间不足一个 period 时会睡眠，直到 DMA 播放腾出空间。这正是"天然限速"——解码线程的节奏被声卡消费速度反向约束，天然做到了"解码速度跟随播放速度"。
- **-EPIPE（underrun）**：应用没跟上，缓冲空了，硬件没数据可播。处理办法是 `prepare()` 复位状态机后重写。这是 ALSA 编程最常见的一类错误，必须有恢复逻辑。
- **-ESTRPIPE（suspend）**：电源管理把声卡挂起了，先 `resume`（可能 -EAGAIN 需要等待），失败则退化为 `prepare` + 重写。

## 3. 关闭与 seek 的特殊处理

```c
void alsa_close(AlsaDevice* d) {
    snd_pcm_drain(d->pcm);   /* 自然结束: 把缓冲里剩余 ~370ms 播完再关 */
    snd_pcm_close(d->pcm);
}
void alsa_drop_and_prepare(AlsaDevice* d) {
    snd_pcm_drop(d->pcm);    /* seek: 立即丢弃缓冲里未播的旧数据 */
    snd_pcm_prepare(d->pcm); /* 重新进入 prepared 状态, 可立刻写新数据 */
}
```

`drain` 和 `drop` 是一对相反操作，选择正确与否直接影响听感：

- **drain**：把环形缓冲里已经写入但还没播出的数据播完才返回——歌曲自然结束时不会"吃掉"最后 0.3 秒。
- **drop**：立即丢掉缓冲数据——seek 后必须用它，否则你会先听到"旧位置"残留的约 370ms 音频再跳到新位置。

---

# 四、控制引擎（`alsa_engine.c`）：把两者串起来的播放线程

## 1. 线程模型

`engine_play()` 启动一条 `play_thread`，**所有 `snd_pcm_*` 调用只发生在这条线程里**（避免多线程并发访问 PCM 设备）。主循环骨架：

```c
for (;;) {
    lock();
    while (!stop_req && pause_flag)  { state = PAUSED; cond_wait(...); }  // ① 软件暂停
    if (stop_req) { unlock; break; }                                       // ② 停止
    if (seek_req) { unlock; mp3_seek_ms(...); alsa_drop_and_prepare(...);  // ③ 跳转
                    position = real_ms*rate/1000; continue; }
    unlock();
    n = mp3_read(dec, buf, 4096);          // ④ 解码一段 (~93ms)
    if (n < 0) { 报错; break; }
    if (n == 0) break;                     //    EOF → 自然结束
    apply_volume(buf, n*channels, vol);    // ⑤ 软件音量: 逐样本乘增益+限幅
    if (alsa_write(alsa, buf, n) < 0) ...  // ⑥ 写 ALSA(阻塞, 消费限速)
    position += n;                         // ⑦ 推进播放位置(
```

terminated: SocketError: other side closed (UND_ERR_SOCKET)

Plan

（接上文，继续讲解）

`g_engine.position += n;`）：

```c
pthread_mutex_lock(&g_engine.lock);
g_engine.position += n;      // 累计已写出的样本帧数
pthread_mutex_unlock(&g_engine.lock);
```

上层 `engine_position_ms()` 就是用它换算的：`position * 1000 / rate`，Qt 层的 200ms 定时器轮询这个值来刷新进度条。

这里有一个很关键的设计：**解锁后才做解码和写设备**（上面代码里 `unlock()` 之后才 `mp3_read`/`alsa_write`）。因为这两步是阻塞耗时操作（尤其 `snd_pcm_writei` 可能睡 93ms+），如果持锁去做，`engine_seek`/`engine_stop` 这些控制接口会被卡住，UI 响应就死了。

## 2. 暂停：为什么是“软件暂停”

```c
while (!g_engine.stop_req && g_engine.pause_flag) {
    g_engine.state = ENGINE_PAUSED;
    was_paused = 1;
    pthread_cond_wait(&g_engine.cond, &g_engine.lock);   // 线程挂起，不占CPU
}
```

代码注释点明了原因：**IMX6U 这类板子的内核/驱动常常不支持 `snd_pcm_pause`**（硬件级暂停需要 codec 支持，`snd_pcm_hw_params_can_pause()` 会返回 false）。所以统一用软件方式：

- 暂停 = 播放线程停在 `cond_wait`，不再往 ALSA 写数据。此时环形缓冲里还剩约 370ms 数据会继续播完然后 underrun，但因为设备没有关闭、解码进度也在解码器里保留着，恢复时**从上次解码位置无缝衔接**（中间静音一小段，听感上就是“停住了”）；
- 继续 = 清掉 `pause_flag` + `pthread_cond_broadcast`，线程醒来后从 `continue` 处回到主循环接着解码。

`alsa_player.c` 里其实保留了 `alsa_pause/alsa_resume`（封装 `snd_pcm_pause`），但引擎层没有走这条路径——这是“能力探测后统一退化到可移植方案”的典型做法。

## 3. 各控制接口与线程的通信方式

所有控制都是同一个模式：**置标志位 + 条件变量广播，绝不直接跨线程碰设备**：

```c
// engine_pause:  pause_flag = 1;  pthread_cond_broadcast(...)
// engine_resume: pause_flag = 0;  pthread_cond_broadcast(...)
// engine_seek:   seek_ms = ms; seek_req = 1; broadcast
// engine_stop:   stop_req = 1; pause_flag = 0; broadcast; pthread_join(...)  ← 同步等线程退出
```

`engine_play` 换歌时的衔接也值得注意：如果上一首还在播，先置 `stop_req`，`broadcast` 唤醒线程，**解锁后 `pthread_join` 等旧线程完全退出**（旧线程退出路径会 `alsa_close` + `mp3_close` 释放设备），然后才创建新线程。这保证任意时刻至多一条线程占用 ALSA 设备，避免 `"default" 设备被占用` 之类的错误。

---

# 五、Qt 层（AlsaPlayer.cpp）与 C 引擎的边界

三个 C 回调（状态/错误/结束）运行在**播放线程**上，Qt 侧的处理非常克制：

```cpp
void engineStateCb(int state, void* user) {
    auto* p = static_cast<AlsaPlayer*>(user);
    Q_EMIT p->stateChanged(toQtState(state));   // 只 emit，不调用任何 engine_xxx
}
```

因为 Qt 信号跨线程连接默认是 `QueuedConnection`，`emit` 只是把事件投递到 GUI 线程队列，**非阻塞、无死锁风险**。如果回调里直接调 `engine_stop()`，就是播放线程自己等自己 join，必然死锁——头文件注释里专门警告了这一点。

进度/时长则反其道而行：不用回调推送，而是 200ms `QTimer` **主动轮询** `engine_position_ms()`（内部只是加锁读两个标量），注释写明“比回调简单可靠”。事件（状态）用推送、连续量（进度）用轮询，各取所长。

另外网络歌曲的流程是：`setUrl(url)` → URL 不存在本地 → MD5(url) 生成缓存文件名 → `Downloader` 下载到临时目录 → `onDownloadFinished` → `startPlayback(本地路径)` → `engine_play()`。也就是说**引擎只吃本地文件，网络缓冲问题在 Qt 层就解决了**。

---

# 六、通用视角：任何一个“解码→音频输出”系统长什么样

把这套代码抽象掉细节，就是所有音频播放器（mpg123/mad + ALSA、FFmpeg + SDL、GStreamer、Android AudioTrack、WASAPI……）共有的骨架：

## 1. 固定五阶段流水线

```javascript
① 解复用/定位 → ② 解码 → ③ (可选处理: 重采样/音量/混音) → ④ 环形缓冲 → ⑤ 设备回放
```

本项目中 ①② 合并在 mpg123 里（它直接吃 MP3 文件），③ 只有软件音量，④⑤ 由 ALSA 驱动承担。

## 2. 时钟在哪里？——“消费速度就是时钟”

音频系统最核心的问题是：**谁决定播放节奏？** 答案永远是“声卡”。硬件按采样率精确消费数据（44100 帧/秒由晶振保证），应用层只是个生产者：

- 生产快了 → 缓冲写满 → `writei` 阻塞（或大缓冲方案里丢帧/等待）；
- 生产慢了 → 缓冲空 → underrun（`-EPIPE`），必须 `prepare` 恢复。

所以不需要任何定时器来“按 93ms 间隔写数据”——`snd_pcm_writei` 的阻塞本身就是节拍器。这也是为什么“解码线程 + 阻塞写”是嵌入式上最简单可靠的方案；而专业播放器会用“解码线程 → 有界队列 → 回调式输出（如 ALSA `snd_async`/Jack/`AudioTrack` 回调）”两段式，本质仍然是同一个生产者-消费者模型，只是把环形缓冲从内核显式搬到了应用层。

## 3. 缓冲大小是“延迟 vs 稳定”的权衡

- buffer 越大 → 抗抖动越强、不易卡顿，但 stop/seek/音量生效延迟越高（本例 370ms，所以 seek 时必须 `drop`）；
- period 越小 → 中断越频繁、写线程唤醒越勤、控制粒度越细，但 CPU 开销越大；
- start_threshold 预填一半 → 避免启动毛刺。

桌面系统 buffer 通常几十 ms 就够，嵌入式（调度抖动大、SD 卡读慢）往往要 200ms+ 才稳。

## 4. 格式协商是两端的事

解码端输出格式（S16/S32/float、采样率、声道、交错/planar）必须与设备端配置**逐字段对齐**。两种策略：本项目的“锁定解码器输出跟随文件，设备配置跟随解码器”；另一种是“设备固定一种格式，解码端重采样/转换到它”（PulseAudio/PipeWire 就是这么做的，这也是它们能多应用混音的原因）。裸 ALSA `hw:0` 独占设备，`default` 则经过 plug 层可自动做格式/重采样转换。

## 5. 必须处理的边界情况清单

任何实现都绕不开这几条，本项目一一覆盖了：

|情况|通用解法|本项目对应|
|---|---|---|
|underrun (-EPIPE)|prepare + 重写|`alsa_write`|
|设备 suspend (-ESTRPIPE)|resume 轮询 / prepare|`alsa_write`|
|流中途格式变化 (NEW_FORMAT)|重新 getformat + 锁定|`mp3_read` 重试循环|
|seek 后残留旧音频|drop + prepare|`alsa_drop_and_prepare`|
|自然结尾吃掉尾巴|drain 再 close|`alsa_close`|
|硬件不支持 pause|软件暂停（停喂 + cond_wait）|引擎主循环|
|换歌竞态|标志位 + join 旧线程|`engine_play`|
|VBR 时长/32位溢出|scan + 64 位中间量|`mp3_duration_ms`|

## 6. 为什么用“纯 C 引擎 + 薄 Qt 封装”

这是嵌入式 GUI 开发的常见分层：C 引擎不依赖 Qt，可独立编译测试、可移植到任何 UI 框架；解码器（mpg123）和设备层（ALSA）都用不透明句柄封装，替换实现（比如换 libmad、换 TinyALSA）不动上层。本工程连“换解码库”的路径都在注释里预留好了。

---

**这套代码用一个专门的播放线程，把 mpg123 的“MP3 帧 → 交错 S16 PCM”解码输出，通过阻塞式 `snd_pcm_writei` 灌进 ALSA 的 16384 帧（约 370ms）DMA 环形缓冲；声卡按采样率消费数据形成天然时钟，写阻塞形成天然限速；play/pause/seek/stop 全部通过“互斥锁 + 条件变量 + 标志位”与解码线程异步通信，设备操作严格单线程化**。这与业界通用的“解码—缓冲—回放”三级流水线完全一致，麻雀虽小，五脏俱全——非常适合作为理解 Linux 音频子系统（`aplay` 底下发生的事）的教学样本。

---

## 八、相关链接与知识图谱贯通

### 1. 车载中控项目系列
- [[AVI录像]]：车载视频录像模块——三线程流水线、V4L2 MMAP 采集、JPEG 编码与 AVI 封装落盘
- [[GStreamer+RTSP]]：车载流媒体服务——基于 GStreamer 与 RTSP/RTP 的低延迟视频推流

### 2. Linux 系统编程与驱动底层
- [[Linux线程]]：`pthread_mutex` 互斥锁、`pthread_cond` 条件变量与多线程同步机制
- [[字符设备驱动完整流程]]：Linux 声卡等外设底层字符设备模型、`file_operations` 与系统调用
- [[Linux IO]]：VFS 虚拟文件系统抽象、文件描述符与阻塞/非阻塞 I/O 机制
- [[缓存一致性]]：ALSA 声卡底层 DMA 环形缓冲区与 CPU 缓存一致性问题

### 3. 全局导航
- [[八股文知识图谱]]：嵌入式与系统开发知识图谱全景
- [[README]]：秋招求职知识库中枢导航