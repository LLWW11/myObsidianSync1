

---
## 一、Linux 线程核心本质与进程对比

### 1. 什么是线程？
- **线程（Thread）** 是进程中的实际运作单位，是操作系统 **CPU 调度和分派的基本单位**。
- 一个进程可以包含多个线程，这些线程共享进程的资源（代码段、数据段、堆、文件描述符等），但各自拥有独立的执行控制流（程序计数器、寄存器上下文、栈）。

```
进程地址空间
┌───────────────────────────────────┐
│ 代码段 text                        │ ← 所有线程共享
├──────────────────────────────────┤
│ 全局变量 / 静态变量                  │ ← 共享
├──────────────────────────────────┤
│ 堆 heap                           │ ← 共享
├──────────────────────────────────┤
│       Thread 1 Stack              │
│       PC 计数器、寄存器组            │
├──────────────────────────────────┤
│       Thread 2 Stack              │
│       PC 计数器、寄存器组            │
├──────────────────────────────────┤
│       Thread 3 Stack              │
│       PC 计数器、寄存器组            │
└───────────────────────────────────┘
```

### 2. 线程与进程的区别

| 维度 | 进程（Process） | 线程（Thread） |
| :--- | :--- | :--- |
| **角色定位** | 操作系统**分配资源**的基本单位 | CPU **独立调度和执行**的基本单位 |
| **地址空间与资源** | 拥有独立的虚拟地址空间与页表，进程间内存相互隔离 | 共享所属进程的虚拟地址空间和大部分资源，仅拥有少量私有资源 |
| **创建/销毁开销** | **大**（需分配 PCB、虚拟内存空间、页表等） | **小**（复用进程资源，仅需分配少量栈和控制块） |
| **上下文切换开销** | **大**（需保存/恢复寄存器、切换页表 CR3、刷新 TLB） | **小**（无需切换页表和 TLB，仅需保存/恢复少量寄存器和栈指针） |
| **健壮性与隔离** | **强**（一个进程崩溃通常不影响其他进程） | **弱**（同进程内任一线程出现段错误如野指针，会导致整个进程崩溃退出） |
| **通信方式** | 需借助 IPC（管道、消息队列、共享内存、套接字等） | 直接读写全局变量/堆内存（需注意互斥与同步） |

### 3. Linux 底层实现原理：LWP（轻量级进程）
- 在 Linux 内核中，**并没有专门独立的“线程”结构体**，无论是进程还是线程，在内核中均统一由 `task_struct` 结构体表示。
- Linux 线程在内核中被称为 **轻量级进程（Lightweight Process, LWP）**。
- 底层实现机制：
  - 创建进程使用 `fork()`；
  - 创建线程使用 `clone()` 系统调用，通过传入不同的标志位（如 `CLONE_VM` 共享虚拟内存、`CLONE_FS` 共享文件系统、`CLONE_FILES` 共享打开文件表、`CLONE_SIGHAND` 共享信号处理）实现资源共享。
- **PID 与 TID**：
  - 每个线程在内核中都有独立的 `TID`（通过 `gettid()` 获取，内核调度标识）；
  - 同一进程内的所有线程通过 `getpid()` 获取到的进程号（`TGID`，线程组 ID）相同；
  - `pthread_self()` 返回的是 POSIX 线程库维护的线程 ID（内存地址指针），仅在进程内部唯一。

用户态创建线程不使用`clone()`，基本流程

```c
#include <stdio.h>
#include <pthread.h>
void *thread_func(void *arg)   //新线程执行函数
{
    printf("child thread running\n");
    return NULL;
}

int main()
{
    pthread_t tid; //线程ID
    pthread_create(&tid, NULL, thread_func, NULL);//创建线程，默认属性，没有参数要给新线程函数
    pthread_join(tid, NULL); //阻塞等待 tid 对应的线程退出
    return 0;
}
```

### 4. 线程私有资源 vs 线程共享资源
* **线程私有（Private）**：
  1. **程序计数器（PC / IP）**：记录当前指令执行地址，确保线程时间片切换后能恢复到正确的指令。
  2. **寄存器集合（Registers）**：保存当前执行上下文、局部运算的临时状态。
  3. **线程栈（Stack & Stack Frame）**：存放局部变量、函数参数、返回地址。
  4. **线程局部存储（TLS, Thread Local Storage / `errno`）**。
* **线程共享（Shared）**：
  1. **代码段（Text Segment）** 与 只读常量。
  2. **数据段（Data / BSS）** 与 全局变量 / 静态变量。
  3. **堆（Heap）**：所有动态申请的内存（`malloc` / `new`）。
  4. **系统级资源**：已打开的文件描述符表（FD Table）、信号处理行为、当前工作目录、用户权限。

### 5. 什么时候用多进程？什么时候用多线程？
1. **频繁创建与销毁**：优先使用**线程**（如高并发短连接服务）。
2. **CPU 密集型计算、多核并行**：优先使用**线程**（共享内存高效，避免 IPC 数据拷贝开销）。
3. **任务强相关、高频数据交互**：使用**线程**（如音视频处理管线、游戏引擎物理计算与渲染）。
4. **任务弱相关、需强隔离与容错**：使用**进程**（如 Web 浏览器多标签页、Nginx 多 Worker 进程架构，单个崩溃不影响整体）。
5. **跨机器分布式扩展**：必须使用**多进程**（配合网络 Socket / RPC）。

---

## 二、多任务同步与互斥（Mutex）

### 1. 核心概念
- **临界区（Critical Section）**：访问和修改共享资源（临界资源）的代码段。
- **竞态条件（Race Condition）**：多个线程并发读写共享资源，执行结果取决于线程调度的先后时序。
- **互斥（Mutual Exclusion）**：保证同一时刻最多只有**一个**线程能够进入临界区执行。
- **同步（Synchronization）**：多个线程按照预定的先后次序协调执行（如 A 执行完产生结果后通知 B 处理）。

```mermaid
sequenceDiagram
    autonumber
    participant T1 as 线程 1
    participant M as 互斥锁 (Mutex)
    participant T2 as 线程 2

    T1->>M: pthread_mutex_lock() [获取锁成功]
    Note over T1: 进入临界区，修改共享资源
    T2->>M: pthread_mutex_lock() [获取失败，阻塞挂起]
    T1->>M: pthread_mutex_unlock() [释放锁]
    M-->>T2: 唤醒线程 2 [获取锁成功]
    Note over T2: 进入临界区执行
    T2->>M: pthread_mutex_unlock() [释放锁]
```

### 2. POSIX 互斥锁 API
```c
#include <pthread.h>

// 1. 静态初始化
pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;

// 2. 动态初始化与销毁
int pthread_mutex_init(pthread_mutex_t *mutex, const pthread_mutexattr_t *attr);
int pthread_mutex_destroy(pthread_mutex_t *mutex);

// 3. 加锁与解锁
int pthread_mutex_lock(pthread_mutex_t *mutex);    // 阻塞加锁
int pthread_mutex_trylock(pthread_mutex_t *mutex); // 非阻塞加锁（失败立即返回 EBUSY）
int pthread_mutex_unlock(pthread_mutex_t *mutex);  // 解锁（必须由持锁者释放）
```
一个例子：
```c
#include <stdio.h>
#include <pthread.h>

int count = 0;
pthread_mutex_t mutex;
void *thread_func(void *arg)
{
    int i;
    for (i = 0; i < 100000; i++)
    {
        pthread_mutex_lock(&mutex);
        count++;
        pthread_mutex_unlock(&mutex);
    }
    return NULL;
}

int main()
{
    pthread_t t1;
    pthread_t t2;

    pthread_mutex_init(&mutex, NULL);
    pthread_create(&t1, NULL, thread_func, NULL);
    pthread_create(&t2, NULL, thread_func, NULL);
    pthread_join(t1, NULL);
    pthread_join(t2, NULL);
    printf("count = %d\n", count);
    pthread_mutex_destroy(&mutex);
    return 0;
}
```
理论结果 `count = 200000`

### 3. 互斥锁底层实现：Futex（Fast Userspace Mutex）
- **无竞争情况（快速路径 Fast Path）**：在用户态通过原子汇编指令（如 x86 的 `CMPXCHG` CAS 操作）更新锁状态，无需陷入内核，开销仅几纳秒。
- **有竞争情况（慢速路径 Slow Path）**：当发现锁已被占用时，调用 `sys_futex()` 系统调用进入内核，将线程加入等待队列并挂起（Sleeping），让出 CPU。

### 4. 互斥锁 vs 自旋锁（Spinlock）选型
| 锁类型 | 获取失败行为 | 上下文切换 | 适用场景 |
| :--- | :--- | :--- | :--- |
| **互斥锁（Mutex）** | 线程休眠挂起，让出 CPU | 有（微秒级开销） | 临界区耗时较长、可能包含 I/O 阻塞操作 |
| **自旋锁（Spinlock）**| CPU 忙等待（`while(1)` 轮询） | 无（纳秒级响应） | 临界区极短、多核 CPU 环境、禁止休眠的上下文（如中断下半部） |

---

## 三、条件变量（Condition Variable 与同步机制）

### 1. 为什么有了互斥锁还需要条件变量？
- 如果仅有互斥锁，当线程等待某个条件满足（如队列非空）时，只能循环“加锁 -> 判断 -> 解锁”，导致 **CPU 100% 忙轮询**，浪费算力。
- **条件变量**提供了一种 **等待-通知（Wait-Notify）** 机制：
  - 条件不满足时：挂起线程，让出 CPU；
  - 条件满足时：由其他线程唤醒等待者。

### 2. POSIX 条件变量核心 API
```c
#include <pthread.h>

// 定义一个条件变量
pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
// 初始化与销毁
int pthread_cond_init(pthread_cond_t *cond, const pthread_condattr_t *attr);
int pthread_cond_destroy(pthread_cond_t *cond);
// 等待条件成立（pthread_mutex_t *mutex是已经被持有的）
int pthread_cond_wait(pthread_cond_t *cond, pthread_mutex_t *mutex);
int pthread_cond_timedwait(pthread_cond_t *cond, pthread_mutex_t *mutex, const struct timespec *abstime);
// 通知唤醒
int pthread_cond_signal(pthread_cond_t *cond);    // 唤醒至少一个等待线程
int pthread_cond_broadcast(pthread_cond_t *cond); // 唤醒所有等待线程
```

### 3. 条件变量两大核心面试死穴

#### Q1：为什么 `pthread_cond_wait` 必须传入一个已经持有的互斥锁？
> [!IMPORTANT]
> **核心原因：保证“判断条件”与“进入等待队列休眠”操作的原子性，避免丢失唤醒（Lost Wakeup）。**
> 
> `pthread_cond_wait` 内部由内核原子地完成两步操作：
> 1. **释放传入的互斥锁 `mutex`**（允许生产者获取锁并修改共享数据）；
> 2. **将当前线程挂起到条件变量的等待队列中**。
> 
> **若非原子操作后果**：
> 消费者判断队列为空 -> 释放锁（此时尚未进入休眠） -> 生产者迅速拿到锁，插入数据并发送 `signal` 信号 -> 消费者此时才进入休眠 -> **信号提前触发丢失，消费者陷入永久死等**。

#### Q2：为什么检查条件必须使用 `while` 循环，而不能用 `if`？
```c
// 正确范式：
pthread_mutex_lock(&mutex);
while (is_condition_false()) { // 必须使用 while，严禁使用 if！
    pthread_cond_wait(&cond, &mutex);
}
// 执行业务逻辑
pthread_mutex_unlock(&mutex);
```
> [!WARNING]
> **原因分析：**
> 1. **虚假唤醒（Spurious Wakeup）**：在 Linux 内核调度或异常信号处理时，`pthread_cond_wait` 可能会在没有收到显式 `signal` 的情况下异常返回。
> 2. **多消费者抢占**：若使用 `pthread_cond_broadcast` 唤醒了多个消费者，其中一个消费者先抢到锁并消费掉了数据；后续消费者被唤醒拿到锁时，队列已经变为空。若使用 `if` 会直接向下执行导致非法访问；使用 `while` 则会重新检查条件。

### 4. 经典代码范式：生产者-消费者模型
```c
#include <stdio.h>
#include <pthread.h>

#define CAPACITY 10
int queue[CAPACITY];
int count = 0;

pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t not_full  = PTHREAD_COND_INITIALIZER;
pthread_cond_t not_empty = PTHREAD_COND_INITIALIZER;

void* producer(void* arg) {
    while (1) {
        pthread_mutex_lock(&lock);
        while (count == CAPACITY) { // 队列满，等待不满条件
            pthread_cond_wait(&not_full, &lock);
        }
        queue[count++] = 1; // 生产数据
        printf("[Producer] Produce item, count = %d
", count);
        
        pthread_cond_signal(&not_empty); // 通知消费者
        pthread_mutex_unlock(&lock);
    }
    return NULL;
}

void* consumer(void* arg) {
    while (1) {
        pthread_mutex_lock(&lock);
        while (count == 0) { // 队列空，等待不空条件
            pthread_cond_wait(&not_empty, &lock);
        }
        int item = queue[--count]; // 消费数据
        printf("[Consumer] Consume item, count = %d
", count);
        
        pthread_cond_signal(&not_full); // 通知生产者
        pthread_mutex_unlock(&lock);
    }
    return NULL;
}
```

---

## 四、死锁（Deadlock）深度剖析与解决

### 1. 什么是死锁？
两个或多个线程在执行过程中，因**争夺互斥资源而造成互相等待**的僵死状态。若无外力介入，所有相关线程都将永远无法向前推进。

```mermaid
graph LR
    T1["线程 A (持有资源 1)"]
    T2["线程 B (持有资源 2)"]
    R1["资源 1 (Mutex A)"]
    R2["资源 2 (Mutex B)"]

    T1 -->|占有| R1
    T1 -.->|请求等待| R2
    T2 -->|占有| R2
    T2 -.->|请求等待| R1
```

### 2. 死锁产生的 4 个必要条件（缺一不可）
1. **互斥条件（Mutual Exclusion）**：资源在同一时刻只能被一个线程独占使用。
2. **占有且等待（Hold and Wait）**：线程已经持有了至少一个资源，但又申请新的被其他线程占有的资源，在等待期间对自己已占有的资源不释放。
3. **不可剥夺/不可抢占（No Preemption）**：线程获得的资源在未主动使用完毕释放前，不能被其他线程强行夺走。
4. **循环等待（Circular Wait）**：存在一个线程-资源的环形闭环等待链（如 $T_1 \to R_2 \to T_2 \to R_1 \to T_1$）。

### 3. 常见死锁场景
- **AB-BA 交叉死锁**：线程 1 先拿 Lock A 再申请 Lock B；线程 2 先拿 Lock B 再申请 Lock A。
- **自身递归死锁**：同一个线程对同一个不可重入的普通互斥锁连续调用两次 `pthread_mutex_lock`。
- **中断/信号处理死锁**：主线程持有锁时被信号中断，信号处理函数内又尝试获取同一把锁。

### 4. 死锁预防与规避方案
| 策略 | 具体实现 | 对应破坏的必要条件 |
| :--- | :--- | :--- |
| **严格规定加锁顺序** | 所有线程必须按照全局固定的全局顺序（如内存地址递增或 ID 从小到大）获取锁 | 破坏 **循环等待** 条件 |
| **一次性申请所有资源** | 在进入临界区前原子性获取所有锁（如 C++11 的 `std::lock(m1, m2)`） | 破坏 **占有且等待** 条件 |
| **非阻塞 / 超时回退** | 使用 `pthread_mutex_trylock` 或 `pthread_mutex_timedlock`，一旦拿不到锁则释放自身已有所有锁并随机休眠重试 | 破坏 **不可抢占** 条件 |
| **减小锁粒度与范围** | 尽量缩小临界区，不在持锁期间进行耗时 I/O 或系统调用 | 降低锁冲突发生概率 |

### 5. 线上死锁排查与调试（Linux 工具链）
1. `top -H -p <PID>`：观察发现 CPU 利用率为 0%，且线程长期处于休眠（`S`）状态。
2. `pstack <PID>`：直接打印进程下所有线程的调用栈。
3. `gdb attach <PID>`：
   ```bash
   (gdb) info threads             # 查看所有线程
   (gdb) thread apply all bt      # 打印所有线程调用栈
   ```
   - 检查是否有多个线程停留在 `__lll_lock_wait` 或 `pthread_mutex_lock` 处；
   - 查看传入的锁指针地址，如果存在互相持有并等待的情况，即可精确定位死锁代码行。

---

## 五、八股拓展：死锁 vs 饥饿 vs 活锁

| 状态 | 线程是否阻塞 | CPU 占用率 | 能否自行恢复 | 产生原因 |
| :--- | :--- | :--- | :--- | :--- |
| **死锁（Deadlock）** | **是**（挂起等待） | 极低（0%） | **否**（必须人工或系统重启干预） | 相互争夺资源形成环路等待 |
| **饥饿（Starvation）**| **可能阻塞** | 低 | **能**（高优先级任务结束后可获取资源） | 线程优先级过低，资源一直被高优先级抢占 |
| **活锁（Livelock）** | **否**（处于运行态） | **极高**（忙轮询） | **能/否取决于退避策略** | 过于谦让，不断释放又尝试获取，状态来回跳动但无实质进展 |

---

## 六、多线程三大安全性要素与解决思路

1. **原子性（Atomicity）**：一系列操作要么全部成功完成，要么全部不执行。
   - *解决*：使用互斥锁（Mutex）或原子操作指令（`__atomic_*` / CAS）。
2. **可见性（Visibility）**：一个线程修改了共享变量，其他线程能够立即感知。
   - *解决*：使用内存屏障（Memory Barrier）、互斥锁释放/获取语义、或 `volatile`（防止编译器寄存器缓存）。
3. **有序性（Ordering）**：程序执行顺序按照代码先后逻辑发生，不被编译器优化重排或 CPU 乱序执行破坏。
   - *解决*：内存屏障（Memory Fence）、C++11 内存模型（`std::memory_order`）。
