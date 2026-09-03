
---


## 一、为什么需要进程间通信？

每个进程拥有独立的**虚拟地址空间**与**页表**，用户空间相互隔离（保护模式），一个进程无法直接读写另一个进程的内存。
为了实现多进程协同、数据传输、事件通知或资源共享，操作系统内核必须提供专门的跨进程通信通道，即 **IPC（Inter-Process Communication）机制**。

```mermaid
graph TD
    subgraph UserSpace["用户空间（隔离）"]
        PA["进程 A (Virtual Memory A)"]
        PB["进程 B (Virtual Memory B)"]
    end
    subgraph KernelSpace["内核空间（共享通道）"]
        IPC["IPC 通信机制（管道 / 消息队列 / 共享物理内存 / 信号 / 套接字）"]
    end

    PA <-->|系统调用 read/write/msg/shm| IPC
    PB <-->|系统调用 read/write/msg/shm| IPC
```

---

## 二、管道（Pipe & FIFO）

### 1. 匿名管道（Anonymous Pipe）

* **定义**：由系统调用 `int pipe(int fd[2])` 创建的内核环形缓冲区。
  * `fd[0]`：读端（Read）
  * `fd[1]`：写端（Write）
* **核心特征**：
  1. **半双工（单向流动）**：数据只能由写端流向读端。如需全双工双向通信，必须创建**两条**管道。
  2. **仅限亲缘关系进程**：没有文件系统路径与实体标识，只能通过 `fork()` 让子进程继承文件描述符来建立通信。
  3. **无格式字节流**：数据没有消息边界，读进程无法预知单次写入的边界，需应用层自行解析协议。
  4. **生命周期随进程**：当所有打开管道两端的进程都关闭了对应的文件描述符后，内核自动释放管道缓冲区。
  5. **拷贝存在开销**：数据暂存于Linux 内核中的 Pipe Buffer，要经历“用户态→内核态→用户态”，存在数据拷贝开销。

```mermaid
graph LR

subgraph Parent["父进程"]
    PW["fd[1] 写端
    write(fd[1], buf, size);"]
end

subgraph Kernel["Kernel Pipe Buffer"]
    BUF["单向 FIFO 字节流"]
end

subgraph Child["子进程"]
    CR["fd[0] 读端
    read(fd[0], buf, size);"]
end

PW -->|"write()"| BUF
BUF -->|"read()"| CR

```

典型程序：
```c
int fd[2];
pipe(fd);
pid_t pid = fork();
if (pid == 0) { 
    close(fd[1]);//子进程只读
    read(fd[0], buf, sizeof(buf));
} else {
    close(fd[0]);//父进程只写
    write(fd[1], "hello", 5);
}
```

---

### 2. 有名管道（FIFO / Named Pipe）

* **定义**：在文件系统中拥有一个**实体路径节点（FIFO 特殊文件，`p` 类型）**，可通过 shell 命令 `mkfifo <filename>` 或 C API `mkfifo()` 创建，比如`mkfifo("/tmp/myfifo", 0666);`，然后`ls -l /tmp/myfifo`可以看到这个特殊文件
* **核心特征与区别**：
  1. **突破亲缘限制**：任何拥有访问权限的进程都可以通过路径 `open()` 打开该管道并进行通信。
  2. **数据依然驻留内核**：文件系统中的实体仅作为**寻址路径与索引节点（inode）**，文件在磁盘上的大小始终为 0，数据不会落盘。
  3. **打开与阻塞行为**：
     * 默认（阻塞模式下），只读打开（`O_RDONLY`）会阻塞，直到有进程以写方式打开；
     * 只写打开（`O_WRONLY`）同理阻塞，直到有进程以读方式打开。
* **工作模式**：
```text
Process A
open("/tmp/myfifo")
write()
	↓
Kernel FIFO Buffer
	↓
read()
Process B
```

---

### 3. 管道的高频边界考点（必背）
#### ① 读端全部关闭，继续写入会发生什么？
* 内核向写入进程发送 **`SIGPIPE` 信号**（默认动作：**异常终止进程**，即 *Broken pipe*）。
* `write()` 系统调用返回 `-1`，`errno` 设为 `EPIPE`。
* **规避方案**：网络或长连接服务中通常需要显式忽略 `SIGPIPE` 信号（如 `signal(SIGPIPE, SIG_IGN)`），避免进程因对端关闭而意外崩溃。
#### ② 写端全部关闭，继续读取会发生什么？
* 读进程将缓冲区中剩余的数据全部读出后，下一次 `read()` 将直接返回 **`0`**（代表读取到文件结尾 EOF）。

#### ③ 管道的原子性保证与容量
* **原子写入大小（`PIPE_BUF`）**：
  * POSIX 规定，当单次写入字节数 $\le$ `PIPE_BUF`（Linux 下通常为 **4096 字节 即 4KB**）时，内核保证写入操作具有**原子性**（多进程并发写入不会交叉错乱）。
  * 若写入数据 $> 4096$ 字节，内核可能会拆分数据块，不保证原子性。
* **管道总容量（Pipe Capacity）**：
  * Linux 2.6.35 起，默认管道缓冲区大小为 **65536 字节（64KB）**。
  * 可通过 `fcntl(fd, F_SETPIPE_SZ, size)` 进行动态调整。

---

## 三、消息队列（Message Queue）

### 1. 概念与结构
消息队列是保存在**内核**中的消息链表（分为 System V IPC 和 POSIX IPC 两套规范）。
每个消息都是一个具有固定结构的独立数据块：

```c
struct msgbuf {
    long mtype;       // 消息类型（必须 > 0）
    char mtext[512];  // 消息正文数据（自定义结构体或字符串）
};
```
例如：
```c
struct msgbuf msg;
msg.mtype = 1;
strcpy(msg.mtext, "hello");
msgsnd(msgid, &msg, strlen(msg.mtext) + 1, 0);
```
另一个进程只接受 type=1 的类型：
```c
msgrcv(msgid, &msg, sizeof(msg.mtext), 1, 0);
```
### 2. 核心特征
1. **自带消息边界与类型过滤**：
   * 克服了管道“无格式纯流式字节”的缺点。
   * 接收方不仅能按 FIFO 读取，还可以**按特定 `mtype` 有选择性地接收消息**。
2. **生命周期随内核**：
   * 不随创建/读写进程的退出而销毁，除非显式调用 `msgctl(..., IPC_RMID, ...)` 删除，或操作系统重启。
3. **单条消息与队列容量限制**：
   * System V 中 `msgsnd` 单条消息长度 `msgsz` 有内核上限（默认常用 `DFLT_MSGSIZEMAX = 8192` 字节，超限返回 `EINVAL`）。
4. **管理与排查命令**：
   * 查看消息队列：`ipcs -q`
   * 删除消息队列：`ipcrm -q <msqid>`

```mermaid
graph LR
    subgraph P1["发送进程"]
        M1["Type=1: 订单消息"]
        M2["Type=2: 日志消息"]
    end
    subgraph KernelQueue["内核消息队列 (Linked List)"]
        Q1["[Type=1|Data]"] --> Q2["[Type=2|Data]"] --> Q3["[Type=1|Data]"]
    end
    subgraph P2["订单处理进程 (只收 Type=1)"]
        R1["msgrcv(type=1)"]
    end
    subgraph P3["日志收集进程 (只收 Type=2)"]
        R2["msgrcv(type=2)"]
    end

    M1 -->|msgsnd| KernelQueue
    M2 -->|msgsnd| KernelQueue
    KernelQueue -->|过滤提取| R1
    KernelQueue -->|过滤提取| R2
```

### 3. 为什么使用消息队列？（三大核心思想）
* **解耦（Decoupling）**：生产者与消费者互不依赖，无需感知对方进程的生命周期。
* **异步（Asynchronous）**：生产者推入消息后即可返回，无需同步阻塞等待消费者处理完成。
* **削峰填谷（Peak Shaving）**：应对高并发突发流量，消息排队缓冲，消费者匀速消费，防止下游过载崩溃。

---

## 四、共享内存（Shared Memory）—— 速度天花板

### 1. 概念与底层原理
* 操作系统通过修改页表项，将**同一段物理内存空间（Page Frames）**映射到**不同进程各自的虚拟地址空间**中。
* 进程获得映射指针后，可以直接像操作本地数组/变量一样读写该内存，**无需内核介入数据搬运**。

```mermaid
graph TB
    subgraph ProcA["进程 A 虚拟地址空间"]
        VA["共享区虚拟内存 (0x7ffe...)"]
    end
    subgraph Physical["物理内存 (Physical RAM)"]
        PM["同一段物理内存页 (0x1000...)"]
    end
    subgraph ProcB["进程 B 虚拟地址空间"]
        VB["共享区虚拟内存 (0x55aa...)"]
    end

    VA -.->|"页表映射 Page Table"| PM
    VB -.->|"页表映射 Page Table"| PM
    ProcA ==>|"直接指针读写 (零拷贝)"| PM
    ProcB ==>|"直接指针读写 (零拷贝)"| PM

```

### 2. 为什么共享内存是速度最快的 IPC？
传统 IPC 机制（管道、消息队列、Socket）传输数据时，通常需要 **2 次内核态与用户态之间的数据拷贝**：
1. 发送方：`用户空间缓冲区` $\xrightarrow{copy}$ `内核空间缓冲区`（系统调用 `write/msgsnd`）
2. 接收方：`内核空间缓冲区` $\xrightarrow{copy}$ `用户空间缓冲区`（系统调用 `read/msgrcv`）

**共享内存全程 0 次内核数据拷贝**，数据直接写入物理内存，速度仅受限于硬件总线与内存带宽。

### 3. 致命缺陷与配合机制
* **缺乏同步互斥保护**：内核不提供任何并发控制机制。如果多个进程同时写同一块内存，会产生**数据竞争（Race Condition）**与脏读脏写。
* **黄金搭档**：共享内存**必须配合 信号量（Semaphore）或 进程间互斥锁（pthread_mutex with PSHARED）** 一起使用，用信号量来实现临界区的互斥访问与同步通知。
* **管理命令**：
  * 查看共享内存：`ipcs -m`
  * 删除共享内存：`ipcrm -m <shmid>`
### 4. System V 经典 API
```c
int shmid;
shmid = shmget(key, 4096, IPC_CREAT | 0666);//创建 Shared Memory
char *ptr;
ptr = shmat(shmid, NULL, 0);//映射到进程虚拟地址空间
strcpy(ptr, "hello");       //写入
```
另一个进程：

```c
ptr = shmat(shmid, NULL, 0);
printf("%s\n", ptr); //读取
```

### 5.POSIX 共享内存API
进程 A（创建者）

```c
int fd = shm_open("/my_shm", O_CREAT | O_RDWR, 0666);// 创建 + 打开
ftruncate(fd, 4096);// 设置大小（只有创建者需要做）
void *ptr = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);// 映射
// 写入数据...
```

进程 B（使用者）

```c
int fd = shm_open("/my_shm", O_RDWR, 0);// 仅打开
// 不需要 ftruncate
void *ptr = mmap(NULL, 4096, PROT_READ|PROT_WRITE, MAP_SHARED, fd, 0);// 映射（参数必须进程A一致）
// 读取数据...
```
之后二者共享这块内存

---

## 五、套接字（Socket）
本机进程间通信可以用Unix Domain Socket：本机进程通信可以使用：`AF_UNIX`或者：`AF_LOCAL`

结构：

```
Process A

socket()
connect()
	↓
Unix Domain Socket
	↑
accept()
socket()

Process B
```

例如：`socket(AF_UNIX, SOCK_STREAM, 0);`而普通 TCP：`socket(AF_INET, SOCK_STREAM, 0);`，最大的区别：
```
AF_INET → IP 网络（需要TCP/IP协议栈）
AF_UNIX → 本机 IPC（无需TCP/IP协议栈）
```

---

## 六、完整 IPC 机制横向对比与选型指南

| IPC 方式            | 通信形式         | 数据载体    | 拷贝次数     | 生命周期            | 同步/互斥           | 适用场景                                      |
| :---------------- | :----------- | :------ | :------- | :-------------- | :-------------- | :---------------------------------------- |
| **Pipe**          | 半双工字节流       | 内核环形缓冲区 | 2 次      | 随进程             | 内核自动阻塞同步        | 具有亲缘关系（父子/兄弟）的轻量单向数据流                     |
| **FIFO**          | 半双工字节流       | 内核环形缓冲区 | 2 次      | 随进程（inode随文件系统） | 内核自动阻塞同步        | 单机任意非亲缘进程间简单单向传递                          |
| **Message Queue** | 结构化消息块       | 内核链表    | 2 次      | **随内核**         | 内核自动阻塞同步        | 少量、格式固定、需要类型过滤或解耦异步的通信                    |
| **Shared Memory** | 内存直接映射       | 物理内存页   | **0 次**  | **随内核**         | **无（需外接信号量/锁）** | 大数据量、低延迟、追求极致吞吐的频繁交换                      |
| **Semaphore**     | 计数器 / P-V 操作 | 内核变量    | 无（只传控制量） | **随内核**         | 本身就是同步机制        | 多进程对共享资源/临界区的并发互斥与协调                      |
| **Signal**        | 异步通知事件       | 信号编号    | 0 次      | 瞬时              | 异步触发中断回调        | 异常捕获、控制通知（如 `kill -9`、`SIGINT`）           |
| **Socket**        | 全双工双向流 / 数据报 | 内核网络缓冲区 | 2 次以上    | 随连接/随进程         | 协议栈管理           | **跨主机网络通信** 或 单机高性能通信（Unix Domain Socket） |



---

## 六、面试核心问答（高频连环炮）

> **Q1：进程间通信有哪些方式？各自有什么优缺点？**
> * **答题切入点**：按“管道 $\to$ 消息队列 $\to$ 共享内存 $\to$ 信号量/信号 $\to$ Socket”依次展开。
> * **重点突出**：管道简单但单向且无格式；消息队列有类型且解耦但有单条大小限制；共享内存最快（零拷贝）但必须搭配信号量做同步；跨网络用 Socket。

> **Q2：为什么共享内存最快？**
> * **答题切入点**：从“内存映射与数据拷贝次数”切入。
> * 传统 IPC 需要经历用户态到内核态、内核态再到用户态的 **2 次数据拷贝**，并伴随系统调用的上下文切换；共享内存让多个进程通过页表映射直接读写同一段物理内存，**0 次内核数据拷贝**。

> **Q3：管道写端还在但读端全部关闭，写入会怎样？**
> * **答题切入点**：触发 **`SIGPIPE` 信号**，默认导致进程异常退出，系统调用返回 `-1`，`errno = EPIPE`。通常在网络编程或长通信中会主动忽略或捕获该信号。

> **Q4：管道的容量和原子写入限制是多少？**
> * **答题切入点**：区分 `PIPE_BUF`（原子写入限制，通常 **4KB**）和管道总缓冲区容量（默认 **64KB**，`fcntl` 可调）。单次写入小于等于 4KB 时保证不被其他写入穿插。

---

## 相关笔记

- [[Linux进程1]] — 进程独立内存空间壁垒与跨进程通信必要性
- [[LinuxIO]] — 管道（Pipe/FIFO）基于 VFS 环形缓冲区的读写操作
- [[Linux线程]] — IPC 信号量与多线程互斥锁/条件变量对比
- [[RTOS同步通信与优先级反转]] — Linux IPC 与 FreeRTOS Queue/Semaphore/Mutex 的横向映射
- [[缓存一致性]] — 共享内存（shm）多核访问与内存屏障
- [[八股文知识图谱]] — 嵌入式八股文知识脉络全景
