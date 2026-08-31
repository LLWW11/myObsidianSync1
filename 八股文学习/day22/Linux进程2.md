

---

## 一、僵尸进程 vs 孤儿进程

在 Linux 进程树中，父子进程的生命周期往往不同步，从而产生了僵尸进程与孤儿进程这两种典型状态。

```mermaid
graph LR
    subgraph Z1["僵尸进程 Zombie"]
        direction TB
        A1["子进程先 exit 退出"] --> B1["父进程未调用 wait/waitpid"]
        B1 --> C1["子进程 PCB 残留，状态为 Z"]
        C1 --> D1["危害：占用 PID 资源，可能导致系统无法建新进程"]
    end

    subgraph Z2["孤儿进程 Orphan"]
        direction TB
        A2["父进程先退出/异常死亡"] --> B2["子进程仍在继续运行"]
        B2 --> C2["1号进程 init/systemd 立即领养"]
        C2 --> D2["结果：无危害，退出时由 1号进程自动 wait 回收"]
    end

    Z1 ~~~ Z2



```

### 1. 核心对比表

| 对比维度 | 僵尸进程（Zombie Process） | 孤儿进程（Orphan Process） |
| :--- | :--- | :--- |
| **产生原因** | **子进程先死**，父进程没有调用 `wait()`/`waitpid()` 回收其资源 | **父进程先死**，子进程还在继续运行 |
| **进程状态** | `ps` 查看到状态为 `Z`（`defunct` 僵尸态） | 状态正常（`S` 或 `R`），但其 `PPID` 变为 `1`（`systemd`/`init`） |
| **系统危害** | **有危害**。虽然已释放代码/堆栈，但 **PCB 和 PID 未被释放**。大量僵尸进程会耗尽系统 PID，导致新进程无法创建 | **无危害**。1 号进程会负责它的一切善后工作 |
| **处理/解决方式**| 1. 父进程调用 `wait()` / `waitpid()`；<br>2. 捕获 `SIGCHLD` 信号异步回收；<br>3. 显式忽略：`signal(SIGCHLD, SIG_IGN)`；<br>4. 杀死父进程（子进程转为孤儿被 1 号进程领养后回收） | **无需特殊处理**，1 号进程会周期性调用 `wait()` 自动回收 |

---

### 2. 避免僵尸进程的最佳实践（面试高频）

子进程退出时，内核会向其父进程发送 `SIGCHLD` 信号。最佳处理方案是在父进程中注册 `SIGCHLD` 信号处理函数，并在处理函数中**循环非阻塞回收**：

```c
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>

void sigchld_handler(int sig) {
    // 必须使用 while + WNOHANG:
    // 防止多个子进程同时退出时，信号合并导致只触发一次 handler 而产生漏回收
    while (waitpid(-1, NULL, WNOHANG) > 0) {
        // 成功回收一个子进程
    }
}

int main() {
    // 注册 SIGCHLD 信号处理函数
    signal(SIGCHLD, sigchld_handler);

    pid_t pid = fork();
    if (pid == 0) {
        // 子进程逻辑
        printf("Child process exiting...\n");
        exit(0);
    }

    // 父进程继续执行自身业务，不受阻塞
    while (1) {
        sleep(1);
    }
    return 0;
}
```

---

## 二、进程回收：wait 与 waitpid

父进程创建子进程后，必须通过 `wait`/`waitpid` 获取子进程的退出状态，并彻底释放子进程的 PCB。

### 1. `wait()` 函数
```c
#include <sys/types.h>
#include <sys/wait.h>

pid_t wait(int *wstatus);
```
* **工作方式**：**阻塞等待**当前进程的**任意一个**子进程退出。
* **返回值**：
  * 成功：返回退出子进程的 PID。
  * 失败：返回 `-1`（如没有任何子进程，`errno = ECHILD`）。
* **局限性**：只能阻塞等待，且无法指定回收某一个特定子进程。

---

### 2. `waitpid()` 函数
```c
#include <sys/types.h>
#include <sys/wait.h>

pid_t waitpid(pid_t pid, int *wstatus, int options);
```

#### （1）参数 `pid` 的灵活取值
* **`pid > 0`**：只等待进程 ID 为该 `pid` 的**特定子进程**。
* **`pid == -1`**：等待**任意一个**子进程（功能等价于 `wait()`）。
* **`pid == 0`**：等待**同一进程组（PGID）**下的任意子进程。
* **`pid < -1`**：等待进程组 ID 等于 `|pid|` 的任意子进程。

#### （2）参数 `options`
* **`0`**：默认行为，阻塞等待。
* **`WNOHANG`**（Wait No Hang）：**非阻塞轮询**。
  * 若指定子进程尚未结束，不阻塞，**立即返回 `0`**；
  * 若已有子进程结束，返回该子进程的 PID。
* **`WUNTRACED`**：若子进程处于暂停状态（`SIGSTOP` 等），也立即返回。

---

### 3. 解析子进程退出状态（`wstatus` 常用宏）

`wstatus` 存储了内核编码的子进程退出信息，需使用 POSIX 宏进行解析：

| 宏定义 | 作用说明 |
|---|---|
| **`WIFEXITED(status)`** | 若为真，表示子进程**正常退出**（调用 `exit()`、`_exit()` 或 `main` 中 `return`） |
| **`WEXITSTATUS(status)`** | 在正常退出前提下，获取子进程的**退出码**（0 ~ 255） |
| **`WIFSIGNALED(status)`** | 若为真，表示子进程被**异常信号终止**（如收到 `SIGKILL`、`SIGSEGV` 等） |
| **`WTERMSIG(status)`** | 在信号终止前提下，获取导致子进程终止的**信号编号** |
| **`WIFSTOPPED(status)`** | 若为真，表示子进程当前处于**暂停状态** |

```c
int status;
pid_t ret = waitpid(pid, &status, 0);
if (ret > 0) {
    if (WIFEXITED(status)) {
        printf("Child exited normally, exit code = %d\n", WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
        printf("Child terminated by signal, signal number = %d\n", WTERMSIG(status));
    }
}
```

---

## 三、Linux 信号机制

信号（Signal）是 Linux 系统中唯一的**异步通信机制**，属于软件层次对硬件中断的一种模拟。

### 1. 信号处理的三种方式
1. **执行默认动作（SIG_DFL）**：绝大多数信号的默认动作是终止进程，部分信号会产生 Core Dump（如 `SIGSEGV`），少量信号默认被忽略（如 `SIGCHLD`）。
2. **忽略信号（SIG_IGN）**：进程收到该信号后不做任何处理。
3. **捕获信号（自定义处理函数）**：内核在递达信号时，跳转执行用户自定义的信号处理函数。

> ⚠️ **两大不可变信号（高频考点）**：  
> **`SIGKILL (9)`** 和 **`SIGSTOP (19)`** **不能被捕获、不能被忽略、不能被阻塞**！确保系统管理员（root）始终对进程有绝对控制权。

---

### 2. `kill()` —— 信号发送
```c
#include <signal.h>

int kill(pid_t pid, int sig);
```
* **参数 `pid` 规则**：
  * `pid > 0`：发送给指定 PID 的进程。
  * `pid == 0`：发送给调用进程同组（PGID）的所有进程。
  * `pid == -1`：广播发送给所有调用进程有权限发送的进程（除 1 号进程）。
  * `pid < -1`：发送给进程组 ID 为 `|pid|` 的所有进程。
* **常用信号**：
  * `SIGINT (2)`：终端中断符（`Ctrl + C`）。
  * `SIGQUIT (3)`：终端退出符（`Ctrl + \`，产生 Core Dump）。
  * `SIGKILL (9)`：立即强制杀死进程。
  * `SIGTERM (15)`：请求进程终止（可捕获以进行清理工作）。
  * `SIGSEGV (11)`：非法内存访问（段错误）。
  * `SIGCHLD (17)`：子进程状态改变（退出或暂停）时发送给父进程。

---

### 3. `alarm()` —— 进程闹钟
```c
#include <unistd.h>

unsigned int alarm(unsigned int seconds);
```
* **功能**：设置一个定时器，在 `seconds` 秒后由内核向当前进程发送 **`SIGALRM`** 信号。
* **特性**：
  * 每个进程**只有一个**全局闹钟定时器。
  * `SIGALRM` 默认动作是**直接终止进程**。
  * `alarm(0)` 用于**取消之前设置的闹钟**。
  * 重复调用 `alarm(n)` 会覆盖旧定时器，并**返回上一个闹钟剩余的秒数**。

---

### 4. `signal()` —— 传统信号注册
```c
#include <signal.h>

typedef void (*sighandler_t)(int);
sighandler_t signal(int signum, sighandler_t handler);
```
* **参数 `handler` 取值**：
  * `SIG_DFL`：恢复默认动作
  * `SIG_IGN`：忽略信号
  * 自定义函数指针 `void my_handler(int sig)`
* **局限与缺陷（面试考点）**：
  1. 早期 UNIX 中信号响应后会自动重置为 `SIG_DFL`，易出现竞态条件；
  2. 无法在信号处理期间自动屏蔽指定的其他信号；
  3. 无法获取信号伴随的额外数据；
  4. 跨平台语义不统一（对被中断的慢速系统调用是否自动重启 `SA_RESTART` 处理不一致）。

---

### 5. `sigaction()` —— 现代健壮的信号处理系统调用
```c
#include <signal.h>

int sigaction(int signum, const struct sigaction *act, struct sigaction *oldact);
```

#### 核心结构体 `struct sigaction`
```c
struct sigaction {
    void     (*sa_handler)(int);                        // 普通信号处理函数
    void     (*sa_sigaction)(int, siginfo_t *, void *); // 三参数高级处理函数
    sigset_t   sa_mask;                                 // 执行处理函数期间临时阻塞的信号集
    int        sa_flags;                                // 控制标志位
    void     (*sa_restorer)(void);                      // 废弃不用
};
```

#### 常用 `sa_flags` 标志位
* **`SA_RESTART`**：如果阻塞的系统调用（如 `read`/`write`/`accept`）被该信号打断，在信号处理函数返回后**自动重新执行系统调用**，避免返回 `EINTR` 错误。
* **`SA_SIGINFO`**：指定使用三参数的 `sa_sigaction` 回调函数，可从 `siginfo_t` 结构体中读取发送者 PID、UID、信号附加数据 `sigval`。
* **`SA_NODEFER`**：处理信号时不自动阻塞自身信号（默认情况下进入 handler 会自动屏蔽当前信号，防止重入）。

#### `sigaction` 代码示例：
```c
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>

void handler(int sig, siginfo_t *info, void *context) {
    printf("Received signal %d from PID %d\n", sig, info->si_pid);
}

int main() {
    struct sigaction sa;
    sa.sa_sigaction = handler;
    sigemptyset(&sa.sa_mask);          // 处理期间不屏蔽其他额外信号
    sigaddset(&sa.sa_mask, SIGQUIT);   // 处理期间临时屏蔽 SIGQUIT
    sa.sa_flags = SA_SIGINFO | SA_RESTART; // 使用高级处理函数 + 自动重启被中断的系统调用

    if (sigaction(SIGINT, &sa, NULL) < 0) {
        perror("sigaction error");
        exit(1);
    }

    printf("Waiting for SIGINT (Ctrl+C)...\n");
    while (1) {
        pause(); // 挂起进程等待信号
    }
    return 0;
}
```

---

## 四、高频面试速查清单

1. **`wait` 和 `waitpid` 的主要区别？**
   * `wait` 只能阻塞等待任意子进程；`waitpid` 支持非阻塞（`WNOHANG`），支持指定等待特定 PID 或进程组。
2. **如何防止僵尸进程？**
   * ① 父进程显式 `wait`/`waitpid`；② 捕获 `SIGCHLD` 并在 handler 中循环 `waitpid(-1, NULL, WNOHANG)`；③ `signal(SIGCHLD, SIG_IGN)` 让内核自动回收。
3. **`signal()` 和 `sigaction()` 的区别？**
   * `signal()` 简单但机制不可靠、跨平台行为不统一；`sigaction()` 可靠，支持设置临时信号屏蔽集（`sa_mask`）、支持系统调用自动重启（`SA_RESTART`）、支持携带附加信息（`SA_SIGINFO`）。
4. **哪些信号不能被捕获或忽略？**
   * `SIGKILL (9)` 和 `SIGSTOP (19)`。
