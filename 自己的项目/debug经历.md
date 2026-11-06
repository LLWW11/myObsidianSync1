


## 一、你真正需要补的是“调试方法论”

以后别人问：

> 项目过程中遇到过什么问题？怎么解决的？

千万不要只回答：

> 遇到了 XXX，然后我查资料，最后解决了。

面试官真正想听的是这条链：

**现象 → 如何稳定复现 → 初步判断 → 用什么手段收集证据 → 缩小范围 → 找到原因 → 修改 → 如何验证**

比如：

> 程序偶发崩溃。

低质量回答是：

> 我用 GDB 找到了问题，然后修掉了。

好的回答应该是：

> 我首先确认这个问题是否可以稳定复现，然后通过日志确定崩溃发生在哪个业务阶段。程序是 Linux 用户态程序，所以先开启 core dump。崩溃后用 GDB 加载可执行文件和 core，通过 `bt` 查看调用栈，再切换到对应栈帧检查局部变量。如果涉及多线程，我会通过 `info threads` 和 `thread apply all bt` 看各线程状态。最后发现某个对象生命周期管理有问题，例如线程仍然访问已经释放的对象。修改对象销毁顺序以后，再做重复测试确认问题不再出现。

即使最后根因很简单，这种回答也比“我查代码发现了”强很多。

------

# 二、实际上你已经有不少可以讲的 Debug 经历

你现在最大的误区可能是：

> “这些不是我从零写出来的，所以不算调试经历。”

不是这样的。

你之前在 i.MX6ULL 上遇到的很多问题，其实都比普通学生项目里的问题更适合面试。

例如你的**触摸屏失效问题**就非常适合。

你完全可以把这个问题整理成：

### 现象

原厂 eMMC 系统触摸正常，但换成自己裁剪的 Linux 内核和设备树后，Qt 界面显示正常，触摸没有响应。

第一层排查：

```bash
cat /proc/bus/input/devices
```

发现：

```bash
N: Name="EP0670M09"
H: Handlers=mouse0 event1
```

说明 input 设备已经注册。

然后：

```bash
hexdump /dev/input/event1
```

点击触摸屏没有数据。

于是得到一个非常关键的结论：

> **问题已经可以从 Qt 应用层排除掉了。**

因为连 `/dev/input/event1` 都没有事件，Qt 再怎么改都没有意义。

接着检查：

```bash
ls /sys/bus/i2c/devices/
```

发现：

```bash
1-0038
1-005d
```

进一步查看 driver link，确认 0x38 对应触摸控制器已经绑定驱动。

再观察：

```bash
cat /proc/interrupts
```

点击触摸屏时对应中断计数没有增加。

于是问题范围进一步缩小到：

**I2C 设备存在 → 驱动已经 probe → input_dev 已经注册 → 但是触摸中断/数据通路没有工作。**

然后再比较：

```text
原厂 kernel + DTB：正常
自己裁剪 kernel + 修改 DTB：异常
```

所以进一步将排查重点放在：

```
kernel config
设备树
IRQ GPIO
reset GPIO
pinctrl
触摸驱动差异
```

这就是一个非常标准的 Linux Debug 故事。

哪怕最后没有完全修复，这个故事依然能讲。

因为面试官非常看重：

> “你是怎么证明 Qt 没问题的？”

> “为什么怀疑中断？”

> “为什么不是 I2C 地址错误？”

这些问题你是能回答出来的。 

------

# 三、你的摄像头问题其实也是一个很好的案例

你之前遇到：

```
1024×600 @ 30fps -> 花屏
1024×600 @ 15fps -> 正常
720×480 @ 30fps -> 正常
```

这种问题非常适合讲“控制变量”。

你的排查思路可以整理成：

```
Qt 显示？
    ↓
直接抓 V4L2 原始帧验证
    ↓
改变 resolution
    ↓
改变 fps
    ↓
发现问题只和特定 resolution + fps 组合相关
```

最后你可以说：

> 当时没有草率地认为是 Qt 绘制的问题，而是绕过 Qt，直接验证 V4L2 采集结果，然后分别控制分辨率和帧率。测试发现 1024×600@15fps 正常、720×480@30fps 正常，但 1024×600@30fps 异常，所以把范围缩小到了摄像头采集链路以及该模式下的驱动/时序，而不是 GUI 层。

注意这个回答很重要的一点：

**不要为了面试硬编一个你没验证过的“最终根因”。**

如果当时只定位到了这里，就说：

> 最终定位到了这一层，但是当时没有继续深入到 OV5640 驱动寄存器级别，所以我不能说已经完全确认底层根因。

这种回答反而靠谱。

------

# 四、GDB 你不需要先学成高手

针对校招嵌入式 Linux，先学会下面这些已经能覆盖绝大多数追问：

```bash
break / b          下断点
run / r            运行
continue / c       继续
next / n           单步，不进入函数
step / s           单步，进入函数
print / p          打印变量
bt                  查看调用栈
frame              切换栈帧
info threads        查看线程
thread              切换线程
thread apply all bt 查看所有线程调用栈
watch               数据观察点
```

再重点学两个场景。

### 场景 1：Linux 程序崩溃

编译：

```bash
gcc -g -O0 ...
```

或者 CMake：

```bash
set(CMAKE_BUILD_TYPE Debug)
```

开启 core：

```bash
ulimit -c unlimited
```

程序发生：

```
Segmentation fault (core dumped)
```

然后：

```bash
gdb ./myapp core
```

第一件事：

```
bt
```

然后：

```
frame 3
info locals
p variable
```

这就是面试中非常常见的：

> Linux 程序段错误你怎么定位？

------

# 五、你的 i.MX6ULL 特别适合练 gdbserver

这才是你接下来最应该实际做一次的东西。

开发板：

```bash
gdbserver :1234 ./your_app
```

PC：

```bash
arm-poky-linux-gnueabi-gdb ./your_app
```

然后：

```bash
target remote 192.168.10.50:1234
```

之后：

```
b main
c
```

就能远程调试。

你的架构是：

```
Ubuntu PC
    │
    │ Ethernet
    ↓
i.MX6ULL
```

PC 负责：

```
arm-poky-linux-gnueabi-gdb
源码
符号表
```

开发板只跑：

```
gdbserver
应用程序
```

**你只需要实际跑通一次。**

下一次面试再问：

> 你在嵌入式 Linux 上用过 GDB 吗？

你就可以真正说：

> 用过 gdbserver 做远程调试，Host 上使用交叉 GDB，通过 target remote 连接开发板，主要用断点、调用栈以及多线程相关命令定位问题。

这和“我知道 GDB 是什么”完全是两个级别。

------

# 六、内存泄漏这个问题，千万别硬编

如果面试官问：

> 你项目里有没有遇到过内存泄漏？

你没有真正遇到过，完全可以这么回答。

我目前这个项目里还没有定位到过一个最终确认的内存泄漏问题，所以这部分我不会说自己实际解决过。

不过如果程序运行过程中发现 RSS 持续增长，我不会直接判断为内存泄漏，因为也可能是缓存、内存碎片或者业务数据持续积累。

我会首先让问题能够稳定复现，然后观察进程内存随时间的变化。如果确认存在异常增长，在能够使用 Valgrind 的环境下，我会通过 Memcheck 检查 malloc/new 分配以后没有释放的内存，并结合调用栈定位具体分配位置。

如果程序本身发生崩溃，我会通过 core dump 加 GDB 看调用栈；如果可以重新编译程序，也可以使用 AddressSanitizer 辅助检查越界、use-after-free 和 double free。

对于嵌入式板卡，因为 Valgrind 本身开销比较大，还需要结合实际运行环境决定是在板端直接分析，还是先在 Host 环境复现用户态逻辑。

这个答案其实比：

> “遇到过，我用 Valgrind 修了。”

强很多。

因为后面面试官很可能马上问：

> Valgrind 怎么执行？

> `definitely lost` 是什么意思？

> RSS 增长一定是泄漏吗？

> malloc 了 1 KB 没 free，Valgrind 是怎么定位到代码行的？

如果你是编的，基本两轮就穿。

------

# 七、Valgrind 你至少实际跑一次

例如故意写：

```
#include <cstdlib>

void test()
{
    int *p = new int[100];
}

int main()
{
    for (int i = 0; i < 100; ++i)
        test();

    return 0;
}
```

编译：

```bash
g++ -g -O0 main.cpp -o test
```

运行：

```bash
valgrind --leak-check=full \
         --show-leak-kinds=all \
         ./test
```

然后你需要真正看懂：

```
HEAP SUMMARY
LEAK SUMMARY
definitely lost
indirectly lost
possibly lost
still reachable
```

尤其记住：

**Valgrind 是运行时检查，不是编译期检查。**

ASan 才是编译时加入 instrumentation，然后**运行程序时检测**：

```bash
g++ -g -fsanitize=address test.cpp
```

------

# 八、面试官问“怎么判断发生内存泄漏”，不要直接回答 Valgrind

这是很多人容易犯的问题。

比较成熟的回答应该是：

```
程序长期运行
        ↓
观察 RSS/PSS 是否持续增长
        ↓
确认是不是业务缓存/正常增长
        ↓
建立稳定复现场景
        ↓
Valgrind / ASan / heap profiling
        ↓
定位 allocation stack
        ↓
检查对象生命周期
        ↓
修改
        ↓
压力测试验证
```

也就是说：

> **工具只是 Debug 流程的一部分。**

面试官真正考的是这个。

------

# 九、多线程调试是你必须重点补的

因为你简历明确写了：

> V4L2 MMAP 采集、JPEG 编码、AVI 存储与 RTSP 推流拆为四条线程。    7951c4b4-5087-478e-b9b1-f3f16c6…

面试官完全可能继续：

> 有发生过死锁吗？

> 怎么判断死锁？

> 程序 CPU 100% 怎么查？

> 一个线程卡住怎么查？

> condition variable 丢唤醒怎么办？

> 怎么看四个线程分别卡在哪里？

你至少得知道这种场景：

程序卡住。

先：

```bash
ps -T -p PID
```

如果已经 GDB attach：

```bash
gdb -p PID
```

然后：

```bash
info threads
thread apply all bt
```

如果看到：

```bash
Thread 1 -> pthread_mutex_lock()
Thread 2 -> pthread_mutex_lock()
```

继续检查它们分别在哪把锁上等待。

如果：

```bash
Thread A:
lock(mutex1)
wait mutex2

Thread B:
lock(mutex2)
wait mutex1
```

这就是经典死锁排查过程。

这种东西非常适合你的行车记录项目。

------

# 十、你现在不要再去“扩项目功能”了

你目前项目真正缺的不是：

```
再加 MQTT
再加一个 UI
再加一个传感器
再加一个协议
```

而是主动把项目搞坏。

我建议你接下来专门做一轮 **Debug Lab**：

1. 在 i.MX6ULL Qt/C++ 程序里故意制造 `nullptr`/野指针导致 SIGSEGV，用 `core + GDB` 定位。
2. 故意 `new` 不 `delete`，用 Valgrind 真正找到泄漏调用栈。
3. 故意制造 `use-after-free`，用 ASan 找。
4. 故意制造两个线程互相拿锁的死锁，用 `gdb -p + thread apply all bt` 找。
5. 故意让一个线程 while(1) 空转，用 `top`/`ps` 找 CPU 异常，再用 GDB 找线程。
6. 把你过去真实遇到的摄像头花屏、触摸无响应、RTSP 卡顿重新整理成三份 Debug 记录。

每一个都写成：

```
Bug：
现象：
复现条件：
第一判断：
使用工具：
获得证据：
排除什么：
最终原因：
解决方案：
验证方法：
```

只要做完这六个，下一轮面试的状态会完全不同。

------

# 十一、你以后面试最关键的一句话

遇到自己确实没处理过的问题，不要说：

> “这个我不知道。”

然后结束。

应该是：

> “这个问题我项目里没有实际遇到过，不过如果让我定位，我会先……”

然后给出排查路径。

例如：

> 有没有遇到过内存泄漏？

不要硬编。

你可以回答：

> 项目中没有定位到过明确的内存泄漏，所以我不能说实际解决过。不过如果线上发现进程内存持续增长，我首先会确认是不是正常缓存导致 RSS 增长，然后建立稳定复现场景。之后根据环境使用 Valgrind 或 ASan 定位分配调用栈。如果涉及嵌入式板卡资源受限，也可以先通过 `/proc/PID/status` 或 `smaps` 观察进程内存，再进一步缩小模块范围。

这样你仍然可以继续和面试官讨论。

------

## 最后一个很关键的问题：你不是“没有 Debug 经历”

你目前至少已经经历过：

**设备树和驱动绑定异常、I2C 设备探测、input 子系统没有事件、摄像头特定帧率花屏、Linux 内核/驱动问题、RTSP 卡顿、GStreamer 编译与运行问题。**

这些问题其实比很多学生“空指针崩了一下”的项目更有内容。

真正的问题是你过去的习惯是：

> 遇到问题 → 搜索/问 AI → 改代码 → 能跑了 → 继续下一项。

你需要把习惯改成：

> 遇到问题 → 先观察 → 提出假设 → 用工具验证 → 缩小范围 → 定位根因 → 修改 → 再验证 → 留下 Debug 记录。

**面试官所谓的“你有没有真正做过项目”，很大程度上就是在检查这个闭环。**

如果你接下来只补一个方向，我建议暂时别继续刷新的 Linux 知识点，而是拿你现在这个 **i.MX6ULL 车载中控项目，实际做一轮 `GDB + core dump + gdbserver + Valgrind + ASan + 多线程死锁` 调试训练**。这会直接补上你这次面试暴露出来的最大短板。