

---

## 一、交叉编译工具链基础

### 1. 什么是交叉编译？
* **本地编译（Native Compilation）**：编译源代码的平台与运行可执行程序的平台是同一个（如在 x86 PC 上编译并运行 x86 程序）。
* **交叉编译（Cross Compilation）**：在一个平台（宿主机 Host，通常是性能强劲的 x86 PC）上编译出在另一个体系结构不同、资源受限的平台（目标机 Target，如 ARM / MIPS / RISC-V 嵌入式板卡）上运行的代码。
* **为什么需要交叉编译？**
  1. **算力与资源限制**：嵌入式开发板 CPU 算力低、RAM 和 Flash 存储空间小，无法高效运行庞大的编译器（GCC）与完整源码树。
  2. **系统初期无编译环境**：在板卡上电初期尚未运行操作系统和编译工具时，必须先在 PC 上编译出 Bootloader、Linux 内核和根文件系统。

### 2. 交叉工具链命名规则（GNU 三段式/四段式）
格式：`[arch]-[vendor]-[os]-[abi]`
* 示例：`arm-linux-gnueabihf-gcc`
  * `arm`：目标架构为 ARM 32 位（64 位则为 `aarch64`）。
  * `linux`：运行的目标操作系统是 Linux（裸机开发通常为 `none`，如 `arm-none-eabi-gcc`）。
  * `gnu`：遵循 GNU C 库标准（glibc）。
  * `eabihf`：嵌入式 ABI 规范，`hf` 代表硬件浮点（Hard Float）；若为 `eabi` 则通常为软浮点（Soft Float）。

---

## 二、嵌入式 Linux 启动链完整流程

嵌入式 Linux 系统的启动是一个 **“由小到大、逐级接力、由硬件固化到软件灵活”** 的阶梯式引导过程。

```
+---------------------------------------------------------+
| 1.BootROM (Stage 0)                                     |
| 固化在芯片内部ROM, 检测启动引脚, 加载SPL到片内SRAM            |
+---------------------------------------------------------+
                            ↓
+---------------------------------------------------------+
| 2.SPL (Stage 1)                                         | 
| 运行于片内SRAM，关看门狗/Cache，初始化DDR，加载U-Boot到DDR    |
+---------------------------------------------------------+
                            ↓
+---------------------------------------------------------+
| 3.U-Boot (Stage 2)                                      |
| 运行于DDR，初始化串口/网卡/存储外设，加载Kernel+DTB，传参并跳转 |
+---------------------------------------------------------+
                            ↓
+---------------------------------------------------------+
| 4.Linux Kernel                                          |
| 解压内核,解析DTB, 初始化内存/调度器/驱动，挂载根文件系统(rootfs)|
+---------------------------------------------------------+
                            ↓
+---------------------------------------------------------+
| 5.Init Process                                          |
| 启动用户空间第一个进程 (PID 1: /sbin/init)，启动系统服务与应用 |
+---------------------------------------------------------+
```

### 1. BootROM (Stage 0 / 固化引导)
* **存储位置**：出厂固化在 SoC 片内 ROM 中（只读，无法修改）。
* **硬件环境**：此时外部 DDR 内存尚未初始化，仅有 SoC 片内极少量的 **SRAM (通常 32KB ~ 256KB)** 可用。
* **执行任务**：
  1. CPU 上电复位后，第一条指令从复位向量地址（如 ARM 的 `0x00000000` 或 `0xFFFF0000`）执行。
  2. 读取硬件 Boot 引脚电平或 eFuse 熔丝配置，确定引导介质（eMMC、SD 卡、NAND/NOR Flash、USB、UART 串口下载等）。
  3. 将第二阶段引导程序（SPL / 镜像头部）从引导介质读取并加载到 **片内 SRAM**。
  4. 校验合法性后跳转到 SRAM 中的入口地址。

---

### 2.二级程序加载器 SPL (Secondary Program Loader, Stage 1)
* **为什么需要 SPL？**
  * 完整版 U-Boot 功能丰富（包含网络、USB、文件系统等各类驱动），二进制文件通常有几百 KB 到数 MB，片内 SRAM 空间不足以容纳。
  * 而外部大容量 DDR 内存必须经过复杂的时序与控制器初始化后才能使用。SPL 就是在 SRAM 中运行的“轻量级前驱”。
* **执行任务**：
  1. 关中断、关看门狗、关 MMU 和 Cache。
  2. 初始化基础时钟树（PLL）。
  3. **初始化外部 DDR 控制器与内存芯片**（核心任务）。
  4. 将完整版 U-Boot（`u-boot.bin` / `u-boot.img`）从 Flash/SD 读取并写入已经就绪的 **DDR 内存**。
  5. 跳转到 DDR 中的 U-Boot 代码入口。

---

### 3. U-Boot (Universal Boot Loader, Stage 2)
* **运行位置**：DDR 外部内存。
* **主要职责**：
  1. **全面初始化外设硬件**：串口 (UART)、以太网卡 (ETH)、存储设备 (MMC/SD/NAND)、I2C/SPI 等。
  2. **提供交互控制台与网络调试支持**：通过串口命令行支持环境变量读写 (`setenv`/`saveenv`)、TFTP 网络下载、Flash 读写烧录。
  3. **加载内核镜像与设备树到 DDR**：
     * 内核镜像（`zImage` / `uImage` / `Image`）读取到指定物理内存地址（如 `0x80800000`）。
     * 设备树二进制文件（`.dtb`）读取到指定物理内存地址（如 `0x83000000`）。
     * （可选）Initramfs 内存根文件系统加载到指定内存。
  4. **准备启动参数 (`bootargs`)**：
     * 常见参数：`console=ttymxc0,115200 root=/dev/mmcblk0p2 rootwait rw`
  5. **引导并跳转内核**：
     * 执行 `bootz` (针对 zImage) 或 `bootm` (针对 uImage)。
     * 清理现场：禁用中断、刷新并关闭 D-Cache、保持 I-Cache 与 MMU 处于特定状态。
     * 将传参放入特定寄存器（如 ARM32 约定：`r0 = 0`, `r1 = 机器码(Machine ID)`, `r2 = 设备树物理地址`；ARM64 约定：`x0 = 设备树物理地址`）。
     * 将 PC 指针跳转到内核入口地址，U-Boot 生命期彻底结束。

---

### 4. Linux 内核初始化与根文件系统挂载
1. **解压与自定位**：若为压缩内核 `zImage`，开头的自解压代码先将真正内核解压到内存目标位置。
2. **启动汇编阶段 (`stext`)**：校验 CPU ID、架构匹配性、校验设备树合法性、建立初始临时页表并开启 MMU。
3. **C 语言主入口 (`start_kernel`)**：
   * `setup_arch()`：解析设备树，初始化平台特定硬件架构与物理内存布局。
   * 初始化核心子系统：内存管理（Buddy、SLUB）、中断子系统（GIC 注册）、调度器（CFS 初始化）、定时器、工作队列。
   * `rest_init()`：创建内核线程 `kernel_init`（最终演变为 PID 1）和 `kthreadd`（内核线程管理守护者 PID 2）。
4. **驱动探测与根文件系统挂载**：
   * 总线扫描设备树节点并与驱动匹配，执行各设备驱动的 `probe()`。
   * 存储控制器驱动就绪后，内核根据 `bootargs` 中的 `root=` 参数挂载根文件系统（eMMC、NAND 或 NFS）。

---

### 5. Init 进程与用户空间
1. 内核在根文件系统中寻找第一个用户空间可执行程序：依次尝试 `/sbin/init`、`/etc/init`、`/bin/init`、`/bin/sh`。
2. `init` 进程运行于用户态，分配 **PID = 1**。
3. `init` 解析 `/etc/inittab`、执行 rc 启动脚本或由 `systemd` / `busybox init` 接管，启动日志服务、网络后台守护进程并拉起用户应用程序。

---

## 三、Linux 内核架构与核心子系统

Linux 采用 **宏内核（Monolithic Kernel）** 设计，内核各功能模块运行在统一的特权级地址空间（内核态，ARM 的 EL1 / x86 的 Ring 0），用户程序运行在非特权级地址空间（用户态，ARM 的 EL0 / x86 的 Ring 3），两者通过系统调用（`syscall` / `svc`）进行隔离与交互。

```
+--------------------------------------------------------------------+
|                   User Space (用户态 / EL0 / Ring 3)                |
|       C 库 (glibc/musl)、应用程序、后台守护进程 (Daemons)              |
+--------------------------------------------------------------------+
                                   │ 系统调用 (syscall / svc)
+--------------------------------------------------------------------+
|                  Kernel Space (内核态 / EL1 / Ring 0)               |
|  ┌─────────────────────┬───────────────────┬────────────────────┐  |
|  | 进程与调度 (CFS)    | 虚拟内存管理(VMM) | 虚拟文件系统 (VFS) |  |
|  ├─────────────────────┼───────────────────┼────────────────────┤  |
|  | 网络协议栈 (TCP/IP) | 设备驱动模型(DDM) | 中断子系统 (GIC)   |  |
|  └─────────────────────┴───────────────────┴────────────────────┘  |
+--------------------------------------------------------------------+
                                   │ 硬件控制与中断
+--------------------------------------------------------------------+
|                 Hardware (CPU, MMU, GIC, DDR, 外设)                |
+--------------------------------------------------------------------+
```

### 1. 内存管理体系 (MMU / Buddy / SLUB)
* **MMU 与虚拟地址**：以 32 位系统为例，4GB 虚拟地址通常划分为 3GB 用户空间（`0x00000000 ~ 0xBFFFFFFF`）和 1GB 内核空间（`0xC0000000 ~ 0xFFFFFFFF`）。
* **伙伴系统 (Buddy System)**：
  * 管理物理内存的**页框（Page，标准大小 4KB）**。
  * 将连续物理页组织成 $2^0, 2^1, \dots, 2^{10}$ 个页块链表。
  * 核心目标：消除**外部碎片**。
* **SLAB / SLUB 分配器**：
  * 建立在伙伴系统之上，专门解决小内存对象（如几十字节到几 KB 的结构体 `task_struct`、`sk_buff`）的频繁申请与释放。
  * 核心目标：消除**内部碎片**，提高缓存局部性。

### 2. 进程管理与 CFS 调度器
* **task_struct**：内核描述进程/线程的进程控制块（PCB），包含 PID、状态、内存指针 `mm_struct`、打开文件表 `files_struct`、调度实体 `sched_entity` 等。
* **CFS (Completely Fair Scheduler, 完全公平调度器)**：
  * **核心指标**：虚拟运行时间 $vruntime$。
    $$vruntime = \text{实际物理运行时间} \times \frac{\text{NICE\_0\_LOAD}}{\text{进程权重 weight}}$$
    优先级越高的进程权重越大，$vruntime$ 增长越慢，从而能获得更多 CPU 调度时间。
  * **底层数据结构**：**红黑树 (Red-Black Tree)**。红黑树的最左侧叶子节点（`rb_leftmost`）即为 $vruntime$ 最小的进程，调度器每次直接选取该节点运行。
* **实时调度策略**：`SCHED_FIFO`（先进先出直到主动让出或被更高优先级抢占）和 `SCHED_RR`（基于时间片轮转），实时优先级（0~99）始终高于普通 CFS 进程（100~139）。

### 3. 设备驱动模型 (Bus-Device-Driver)
* **三要素架构**：
  * **Bus（总线）**：维护设备链表和驱动链表，负责匹配。
  * **Device（设备）**：描述硬件物理资源（寄存器物理基址、中断号、引脚配置等），在现代内核中主要通过 **设备树（Device Tree, `.dts`）** 描述。
  * **Driver（驱动）**：实现设备的操作逻辑（`file_operations`、中断处理函数等）。
* **Platform 平台总线机制**：针对 SoC 内部非 PCI/USB 等自枚举总线的控制器和外设提供虚拟总线。
* **匹配与 Probe 流程**：
  1. 内核解析设备树中的节点，将其转化为 `platform_device` 结构并注册到 `platform_bus_type`。
  2. 驱动通过 `platform_driver_register()` 注册到平台总线。
  3. 总线根据驱动中的 `of_match_table` 的 `compatible` 字符串与设备树节点的 `compatible` 属性进行比对。
  4. 匹配成功后，触发执行驱动的 `probe()` 函数完成硬件资源获取（`ioremap` 映射寄存器、`request_irq` 申请中断）及设备注册。

---

## 四、Linux 中断子系统 (Interrupt Subsystem)

### 1. 中断硬件分层 (以 ARM GIC 通用中断控制器为例)
* **SGI (Software Generated Interrupt, 软件生成中断)**：ID 0~15。由软件写寄存器触发，主要用于多核 CPU 之间的核间通信（IPI）。
* **PPI (Private Peripheral Interrupt, 私有外设中断)**：ID 16~31。每个 CPU 核心独占的外设中断（如 CPU 核心私有本地定时器）。
* **SPI (Shared Peripheral Interrupt, 共享外设中断)**：ID 32~1019。由片上外设或外部引脚触发，可路由到指定的一个或多个 CPU 核心处理（如 GPIO、网卡、UART 等）。

---

### 2. 顶半部与底半部机制 (Top Half & Bottom Half)

> **设计冲突**：中断处理必须迅速退出以保证系统响应性与实时性，但实际硬件事件的处理（如网络包解析、磁盘数据校验）往往非常耗时。

```
硬件触发中断
    │
    ▼
【顶半部 (Top Half / HardIRQ)】 ── 极短、关中断/屏蔽当前中断
  1. 读取硬件状态寄存器
  2. 清除硬件中断标志 (ACK)
  3. 登记/唤醒底半部处理
    │
    ▼ 快速恢复现场并开中断
【底半部 (Bottom Half)】 ───────── 稍后执行、开中断、负责耗时数据处理
  (SoftIRQ / Tasklet / Workqueue / 线程化中断)
```

#### 📌 顶半部 (HardIRQ)
* **执行环境**：硬中断上下文，通常关闭本地 CPU 中断。
* **核心职责**：仅做最紧急、不可延误的操作：读取状态、**清除硬件中断标志**、登记底半部，然后立刻退出。

#### 📌 底半部机制全方位对比表

| 机制 | 执行上下文 | 能否休眠 / 阻塞 | 并发性与多核行为 | 典型应用场景 |
| :--- | :--- | :--- | :--- | :--- |
| **SoftIRQ (软中断)** | 中断上下文 | ❌ **绝对不能** | **同一种软中断可在多个 CPU 上同时并发执行**（必须保证代码可重入，需自旋锁保护） | 对性能要求极高的核心子系统：网络收发包 (`NET_RX_SOFTIRQ` / `NET_TX_SOFTIRQ`)、定时器 (`TIMER_SOFTIRQ`)、RCU |
| **Tasklet** | 中断上下文 | ❌ **绝对不能** | 基于软中断实现，但**同一个 Tasklet 实例同一时刻只能在一个 CPU 上运行**（不同 Tasklet 可并发） | 常规硬件设备驱动（实现比 SoftIRQ 简单，无需考虑重入安全） |
| **Workqueue (工作队列)** | **进程上下文** (由内核守护线程 `kworker` 执行) | ✅ **可以休眠**（允许调用 `msleep`、获取 `mutex`、进行阻塞 I/O） | 由内核工作线程池动态调度运行 | 耗时较长、涉及锁等待或大量 I/O 交互的中断处理 |
| **Threaded IRQ (中断线程化)** | **独立内核线程** | ✅ **可以休眠** | 每个中断可拥有独立内核线程，受 Linux 调度器统一管理，支持优先级配置与实时抢占 | PREEMPT_RT 实时系统、现代复杂驱动（使用 `request_threaded_irq`） |

---

### 3. 中断上下文的关键禁忌（高频核心考点）

在中断上下文（HardIRQ、SoftIRQ、Tasklet）中执行代码必须遵守以下底线原则：

1. **绝对不能执行任何可能引起睡眠或调度的操作**：
   * ❌ 禁止调用 `msleep()`、`usleep_range()`、`wait_event()`、`schedule()`。
   * ❌ 禁止使用会导致睡眠的锁机制：**信号量 `down()` / 互斥锁 `mutex_lock()`**（只能使用**自旋锁 `spin_lock_irqsave()`**）。
   * ❌ 内存分配必须使用 `kmalloc(..., GFP_ATOMIC)`，**严禁使用 `GFP_KERNEL`**（因为 `GFP_KERNEL` 在内存紧张时会进入睡眠等待页面置换）。
2. **绝对不能直接访问用户空间虚拟地址**：
   * ❌ 禁止调用 `copy_to_user()` / `copy_from_user()`（可能引发缺页异常导致睡眠，且中断发生时处于随机被中断的进程上下文）。
3. **为什么中断上下文不能睡眠？**
   * 中断上下文**没有独立的进程控制块 (`task_struct`)**，它借用了被中断进程的内核栈或 CPU 独立的中断栈。
   * 操作系统调度器只能调度和恢复具有 `task_struct` 的进程/线程。一旦中断上下文睡眠挂起，调度器将永远无法再将其唤醒，直接导致系统死锁与崩溃（Kernel Panic / Oops）。

---

### 4. 典型驱动开发范式：中断线程化代码

```c
#include <linux/module.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/platform_device.h>

// 1. 顶半部 (Primary Handler)：快速确认并清中断
static irqreturn_t my_hardirq_handler(int irq, void *dev_id)
{
    // 读取状态寄存器，判断是否是本设备中断
    u32 status = read_hw_status();
    if (!(status & IRQ_FLAG_DATA_READY))
        return IRQ_NONE;

    // 清除硬件中断标志位，避免中断风暴
    clear_hw_irq();

    // 唤醒底半部内核线程继续处理
    return IRQ_WAKE_THREAD;
}

// 2. 底半部 (Threaded Handler)：运行于进程上下文，可休眠
static irqreturn_t my_threaded_handler(int irq, void *dev_id)
{
    // 允许加互斥锁、允许休眠、进行大数据量解析
    mutex_lock(&my_dev_mutex);
    process_device_bulk_data();
    mutex_unlock(&my_dev_mutex);

    return IRQ_HANDLED;
}

// 3. 驱动 Probe 函数中申请中断
static int my_driver_probe(struct platform_device *pdev)
{
    int irq = platform_get_irq(pdev, 0);
    if (irq < 0)
        return irq;

    int ret = devm_request_threaded_irq(
        &pdev->dev,
        irq,
        my_hardirq_handler,   // 顶半部 HardIRQ
        my_threaded_handler,  // 底半部线程
        IRQF_TRIGGER_RISING | IRQF_ONESHOT,
        "my_sample_irq",
        pdev
    );
    return ret;
}
```

---

## 五、经典八股问答与面试速记

### Q1: 简述从板子上电到进入 main 函数/应用程序的完整过程？
> **答**：
> 1. **BootROM**：上电复位从片内 ROM 执行，读取启动引脚，将 SPL 加载到片内 SRAM。
> 2. **SPL**：初始化系统时钟、关看门狗、初始化外部 DDR 内存控制器，将 U-Boot 镜像加载到 DDR。
> 3. **U-Boot**：初始化外设（串口、网卡、存储），将内核镜像（zImage）和设备树（DTB）加载到 DDR，组装 bootargs 参数并跳转内核。
> 4. **Linux 内核**：解压内核，解析设备树，初始化 MMU/Buddy/SLUB 内存管理、调度器和外设驱动，挂载根文件系统 rootfs。
> 5. **Init 进程**：启动用户空间第一个进程 `/sbin/init` (PID 1)，解析 inittab，拉起用户应用程序。

### Q2: 为什么有了 U-Boot 还需要 SPL？
> **答**：因为 SoC 上电初期 **外部 DDR 内存尚未初始化** 无法直接使用，此时只有片内几十到几百 KB 的 SRAM。而完整的 U-Boot 功能全面、体积通常达数 MB，无法放入 SRAM。因此需要体积仅几 KB 到十几 KB 的轻量级 SPL 率先进入 SRAM，负责初始化 DDR 并将完整 U-Boot 搬移至 DDR 中执行。

### Q3: 软中断 (SoftIRQ) 和 Tasklet 的核心区别是什么？
> **答**：
> * **并发性差异**：同一个 SoftIRQ 可以同时在多个不同的 CPU 核心上并发运行，因此 SoftIRQ 代码必须具备**重入安全性**且需加锁保护；而同一个 Tasklet 实例同一时刻**严格限制只能在一个 CPU 上运行**，天然避免了同类并发冲突。
> * **使用灵活性**：SoftIRQ 在内核编译时静态定义（数量固定且少，如网络/定时器/RCU），普通驱动不允许随意扩展；Tasklet 支持在模块中动态创建与注册，是常规设备驱动编写底半部的首选轻量方案。

### Q4: 为什么中断上下文中不能调用 `msleep()`，也不能使用互斥锁 `mutex`？
> **答**：
> * 中断上下文是异步触发的，借用了当前被中断进程的内核栈或独立中断栈，**没有独立的进程描述符 (`task_struct`)**。
> * `msleep()` 或 `mutex_lock()` 获取锁失败时会调用 `schedule()` 将当前实体加入等待队列并让出 CPU。然而由于中断上下文没有 `task_struct`，操作系统调度器无法在未来将其重新唤醒并加入就绪队列，从而导致系统发生死锁或崩溃（Kernel Oops/Panic）。
