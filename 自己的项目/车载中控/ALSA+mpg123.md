这套播放器分成四层：
QML 界面
  -> MusicEngine              Qt 属性、歌曲切换、歌词和封面
  -> AlsaPlayer               Qt/C 桥接、下载本地化、进度通知
  -> alsa_engine.c            播放线程、暂停/停止/跳转、音量控制
  -> mpg123 + ALSA
       MP3 压缩数据 -> S16 PCM -> 声卡 PCM 缓冲 -> 驱动/DMA -> Codec/扬声器
工程在 musicV2.pro:51-66 链接了：
- libmpg123：MP3 解码库
- libasound：ALSA 用户态库
- pthread：播放线程和同步
从点击播放到有声音
1. QML 调用 MusicEngine.play()，或设置 MusicEngine.source。
2. MusicEngine 若本地没有歌曲缓存，会经 MusicApi 获取真实播放 URL。
3. 收到 URL 后，MusicEngine::onUrlReady() 调用 AlsaPlayer::playUrl()，见 MusicEngine.cpp:220-224。
4. 该项目不做边下载边播放。AlsaPlayer 会先用 Downloader 将整首 MP3 下载到缓存文件，再启动播放，见 AlsaPlayer.cpp:81-91、183-187。
5. startPlayback() 停止旧曲，调用 engine_play(path)，见 AlsaPlayer.cpp:117-129。
6. engine_play() 创建一个 pthread 播放线程并立即返回，所以不会阻塞 QML/GUI 线程，见 alsa_engine.c:285-318。
7. 播放线程内依次：
mp3_open()
-> 读取格式与时长
-> alsa_open()
-> 循环：mp3_read() -> 软件音量 -> alsa_write()
-> EOF 后 drain、关闭 ALSA、关闭解码器
MP3 与 PCM 是什么关系
MP3 文件不是能直接由扬声器播放的采样数据，而是有损压缩的 MPEG Audio 数据流。它包含压缩帧，内部可能涉及位分配、Huffman 编码、频域系数、比例因子、位储备等信息。
扬声器真正需要的是随时间排列的 PCM 采样，例如常见的：
44,100 Hz / 双声道 / 有符号 16 位小端 / 交错布局
其中：
- 44,100 Hz：每个声道每秒 44,100 个采样。
- 16 位：每个采样占 2 字节，取值范围约为 -32768 到 32767。
- 双声道：左、右声道各有一个采样。
- 交错：内存排列为 L0, R0, L1, R1, ...。
因此，一帧 PCM 不等于一帧 MP3。此工程中“一帧”指每个声道同一时刻的一组采样：
立体声 S16：1 PCM frame = 左声道 2 字节 + 右声道 2 字节 = 4 字节
4096 PCM frames = 4096 * 4 = 16384 字节
mpg123 在本项目中的工作
mp3_decoder.c 是对 libmpg123 的薄封装，目的是向播放引擎提供稳定统一的接口。
1. 进程级初始化  
engine_init() 调用 mp3_global_init()，最终执行 mpg123_init()，见 alsa_engine.c:252-271、mp3_decoder.c:47-54。  
这是 mpg123 的全局初始化，整个进程只应做一次。
2. 创建一个解码上下文  
mp3_open() 先分配 Mp3Decoder，再调用：
mpg123_new(NULL, &err)
mpg123_open(handle, path)
见 mp3_decoder.c:57-79。  
一个 mpg123_handle 对应当前正在读取和解码的一首 MP3。
3. 读取源文件的格式  
mpg123_getformat() 取得采样率、声道数和当前输出编码，见 mp3_decoder.c:81-88。常见结果是 44100 Hz / 2 声道，但不能写死，因为 MP3 也可能是单声道或其他采样率。
4. 固定解码输出为 S16 PCM  
mpg123_format_none(handle);
mpg123_format(handle, rate, channels, MPG123_ENC_SIGNED_16);
见 mp3_decoder.c:90-100。  
这一步的作用是：无论 mpg123 内部原本想输出什么格式，项目都要求它输出“交错的有符号 16 位 PCM”。后续 ALSA、音量处理代码都只需处理一种数据格式。
5. 扫描时长  
mp3_duration_ms() 首次调用 mpg123_scan() 和 mpg123_length()，见 mp3_decoder.c:167-183。  
这对 VBR MP3 尤其有意义，因为单纯用文件大小不能准确推导时长。扫描完成后代码又执行 mp3_seek_ms(dec, 0) 回到开头，见 alsa_engine.c:110-112。
6. 分块解码  
播放循环每次要求解码 4096 个 PCM 帧：
long n = mp3_read(dec, buf, ENGINE_PERIOD_FRAMES);
见 alsa_engine.c:199-210。  
mp3_read() 内部调用 mpg123_read()，由 mpg123 完成 MP3 帧解析、解压和重建 PCM，见 mp3_decoder.c:112-146。
7. 处理格式切换  
MPG123_NEW_FORMAT 表示流中途报告格式变化。代码会重新获取格式并再次限定为 S16，见 mp3_decoder.c:118-136。普通本地 MP3 通常不会发生，但这是健壮性处理。
8. 跳转  
界面传入毫秒位置，代码换算为每声道采样位置：
target = ms * rate / 1000
mpg123_seek(handle, target, SEEK_SET)
见 mp3_decoder.c:149-165。  
MP3 的跳转通常按压缩帧定位，不一定精确到单个采样点，因此返回位置可能略小于目标位置。
ALSA 在本项目中的工作
ALSA 是 Linux 的声音架构。这里用的是 ALSA 的 PCM playback 接口：
应用程序
  -> libasound
  -> ALSA 内核 PCM 子系统
  -> 声卡驱动
  -> DMA
  -> I2S/Codec
  -> 功放/扬声器
alsa_open() 在 alsa_player.c:29-87 完成设备与参数配置。
9. 打开播放设备  
snd_pcm_open(&pcm, dev, SND_PCM_STREAM_PLAYBACK, 0)
dev 默认是 "default"，可通过 CERU_ALSA_DEV 覆盖，见 alsa_engine.c:120-124。  
"default" 可能经过 ALSA 的 plug 插件做格式转换；"hw:0" 更接近直接访问硬件，但要求格式必须被硬件原生支持。
10. 配置硬件参数  
代码指定：
SND_PCM_ACCESS_RW_INTERLEAVED
SND_PCM_FORMAT_S16_LE
channels = MP3 实际声道数
rate = MP3 实际采样率
见 alsa_player.c:43-60。  
这与 mpg123 的输出约定完全对应：S16、小端、交错、相同采样率和声道数。
11. 配置 ALSA 环形缓冲区  
buffer size = 16384 frames，44.1kHz 下约 370ms
period size = 4096 frames，44.1kHz 下约 93ms
见 alsa_player.c:62-65。  
应用不断把 PCM 写入这个环形缓冲区；硬件/DMA 按真实时间从缓冲区取走 PCM 并播放。
12. 设置启动阈值  
snd_pcm_sw_params_set_start_threshold(..., buf_frames / 2)
见 alsa_player.c:68-75。  
即积累到半个缓冲区，约 185ms 的音频后再启动硬件播放，避免刚启动就因为供给不足产生爆音或 underrun。
13. 写 PCM  
snd_pcm_writei(pcm, data, frames)
见 alsa_player.c:89-106。  
这里的 i 表示 interleaved，正好对应 L, R, L, R... 的 PCM 内存布局。默认打开方式是阻塞式；当 ALSA 缓冲没有足够空位时，这个调用会等待。
14. 处理 underrun 和 suspend  
- -EPIPE：应用供给 PCM 不够快，硬件缓冲已经播放空了。代码执行 snd_pcm_prepare() 恢复，再尝试重写。
- -ESTRPIPE：设备被挂起，先 snd_pcm_resume()，恢复失败则 prepare()。
对应实现见 alsa_player.c:91-104。
7. 自然结束  
alsa_close() 会先调用 snd_pcm_drain()，让已经提交给 ALSA、但尚未播放的尾部 PCM 播完，然后关闭设备，见 alsa_player.c:129-137。
播放主循环与控制操作
核心循环位于 alsa_engine.c:159-249：
检查 stop
  -> 如果暂停：条件变量等待
  -> 如果 seek：mpg123 seek，清空 ALSA 的旧缓冲
  -> mpg123 解出一块 PCM
  -> 按音量缩放 PCM 样本
  -> 写入 ALSA
  -> 更新播放进度
- pause：设置 pause_flag，播放线程下一轮进入条件变量等待，见 alsa_engine.c:321-344。  
这是软件暂停，没有依赖 snd_pcm_pause()，因为部分嵌入式 ALSA 驱动并不支持硬件暂停。
- resume：清除暂停标志并唤醒播放线程。
- seek：不直接在 GUI 线程操作解码器或声卡，而是设置 seek_req。播放线程检测到后调用：
mpg123_seek()
-> snd_pcm_drop()
-> snd_pcm_prepare()
见 alsa_engine.c:183-194。  
drop 的关键作用是丢弃声卡缓冲中“跳转前但尚未播放”的旧声音，否则拖动进度条后会短暂听到旧位置的音频。
- stop：设置 stop_req，唤醒暂停状态下的线程，再 pthread_join() 等线程真正结束，见 alsa_engine.c:363-376。
- volume：不是调系统 Mixer，而是在 PCM 写入 ALSA 前逐样本乘以 volume / 100，见 alsa_engine.c:74-85、212-217。  
好处是无需依赖具体声卡 Mixer；代价是会占用少量 CPU，且不是对数音量曲线。
线程分工
GUI 线程
  MusicEngine / AlsaPlayer / QML
  - 切歌、暂停、音量、进度条
  - 接收状态和错误通知

Qt 网络异步回调
  Downloader
  - 完整下载 MP3 到本地缓存
  - 当前代码没有单独创建 Downloader 线程，但网络请求是异步的

pthread 播放线程
  alsa_engine 的 play_thread()
  - mpg123 解码
  - PCM 音量缩放
  - 全部 snd_pcm_* 调用
  - 触发状态、错误、结束回调
ALSA 调用只在播放线程发生，见 alsa_engine.c:4-12。这是正确的设计：同一个 snd_pcm_t 不应被 GUI 线程和播放线程同时操作。
播放线程的回调在 AlsaPlayer.cpp:23-40 中只发送 Qt 信号，不反向调用 engine_stop()、engine_seek() 等引擎接口，避免播放线程锁与 GUI 调用形成死锁。
该实现与常见播放器的区别
这个工程是适合嵌入式、实现清晰的“文件型播放器”：
下载完整 MP3
-> 一条线程同步解码
-> 一条线程同步向 ALSA 写 PCM
常见的完整播放器会进一步拆成：
网络读取线程
-> 压缩数据队列
-> 解码线程
-> PCM 队列
-> 音频输出线程
这样可以支持边下载边播放、自适应网络抖动、多音轨、音效、重采样、混音和音视频同步，但复杂度明显更高。
本项目的优点是结构直接、线程边界明确、适合 IMX6ULL 这类资源有限的平台；限制是网络歌曲必须下载完成才开始播放，且仅能处理 mpg123 支持的音频格式，主要是 MP3。