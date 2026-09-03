
---

## 一、僵尸进程 vs 孤儿进程

```mermaid
graph LR
    subgraph Z1["僵尸进程 Zombie"]
        direction TB
        A1["子进程先 exit 退出"] --> B1["父进程未 wait/waitpid 回收"]
        B1 --> C1["PCB 未释放，状态为 Z (defunct)"]
        C1 --> D1["危害：占用系统 PID，可能导致无法建新进程"]
    end

    subgraph Z2["孤儿进程 Orphan"]
        direction TB
        A2["父进程先退出/死亡"] --> B2["子进程继续运行"]
        B2 --> C2["1号进程 (init/systemd) 立即领养"]
        C2 --> D2["结果：无危害，退出由 1号进程负责 wait 回收"]
    end

    Z1 ~~~ Z2
```

### 1. 核心对比

| 维度 | 僵尸进程（Zombie） | 孤儿进程（Orphan） |
| :--- | :--- | :--- |
| **触发条件** | **子进程先退出**，父进程未调用 `wait`/`waitpid` | **父进程先退出**，子进程仍在运行 |
| **进程状态** | `Z`（`defunct` 僵尸态） | 状态正常（`S`/`R`），`PPID` 变为 `1` |
| **系统危害** | **有危害**：占用 PID 及内核 PCB 资源，耗尽会导致无法创建新进程 | **无危害**：由 1 号进程统一接管回收 |
| **解决/避免** | 1. 父进程 `wait`/`waitpid` 回收；<br>2. 异步捕获 `SIGCHLD` 循环非阻塞回收；<br>3. 显式忽略：`signal(SIGCHLD, SIG_IGN)`；<br>4. 杀掉父进程（子进程转为孤儿被 1 号进程领养回收） | **无需处理**，1 号进程自动善后 |

### 2. 避免僵尸进程的最佳实践（SIGCHLD 异步回收）
子进程退出时内核向父进程发送 `SIGCHLD`。在 handler 中**必须使用 `while + WNOHANG`**，防止多个子进程同时退出时信号合并导致漏回收：

```c
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>

void sigchld_handler(int sig) {
    // 循环非阻塞回收所有已退出的子进程
    while (waitpid(-1, NULL, WNOHANG) > 0);
}

int main() {
    signal(SIGCHLD, sigchld_handler); // 注册信号
    if (fork() == 0) {
        printf("Child exiting...\n");
        exit(0);
    }
    while (1) sleep(1); // 父进程执行自身业务，不受阻塞
    return 0;
}
```

---

## 二、进程回收：wait 与 waitpid

父进程通过 `wait`/`waitpid` 收集子进程退出状态并彻底释放其 PCB。

### 1. `wait()`
* **原型**：`pid_t wait(int *wstatus);`
* **机制**：**阻塞等待**任意一个子进程退出。
* **局限**：不能指定 PID，且无法非阻塞轮询。

### 2. `waitpid()`
* **原型**：`pid_t waitpid(pid_t pid, int *wstatus, int options);`
* **`pid` 参数**：
  * `> 0`：等待指定 PID 的子进程。
  * `== -1`：等待任意子进程（等价于 `wait`）。
  * `== 0`：等待同进程组（PGID）下的任意子进程。
  * `< -1`：等待进程组 ID 等于 `|pid|` 的任意子进程。
* **`options` 参数**：
  * `0`：默认阻塞。
  * `WNOHANG`：**非阻塞**。若无子进程退出立即返回 `0`；有则返回其 PID。
  * `WUNTRACED`：若有子进程进入暂停状态亦立即返回。

### 3. 解析退出状态（`wstatus` 宏）

| 宏定义 | 作用 |
| :--- | :--- |
| **`WIFEXITED(status)`** | 为真表示**正常退出**（`exit`、`_exit` 或 `main` 返回） |
| **`WEXITSTATUS(status)`** | 在正常退出下，获取**退出码**（低 8 位，0~255） |
| **`WIFSIGNALED(status)`** | 为真表示被**信号异常终止**（如 `SIGKILL`、`SIGSEGV`） |
| **`WTERMSIG(status)`** | 在信号终止下，获取终止进程的**信号编号** |
| **`WIFSTOPPED(status)`** | 为真表示子进程处于**暂停状态** |

```c
int status;
pid_t ret = waitpid(pid, &status, 0);
if (ret > 0) {
    if (WIFEXITED(status)) {
        printf("Normal exit, code = %d\n", WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
        printf("Killed by signal = %d\n", WTERMSIG(status));
    }
}
```

---

## 三、Linux 信号机制

信号是 Linux 中的**异步通信机制**，属于软件层面对硬件中断的模拟。

### 1. 信号处理的三种方式
1. **默认动作（`SIG_DFL`）**：终止进程、产生 Core Dump 或忽略。
2. **忽略信号（`SIG_IGN`）**：直接丢弃不做处理。
3. **捕获信号**：执行自定义信号处理函数。

> ⚠️ **不可变信号**：**`SIGKILL (9)`** 与 **`SIGSTOP (19)`** **不能被捕获、忽略或阻塞**。

### 2. 常用函数与信号
* **`kill(pid_t pid, int sig)`**：
  * `pid > 0`（特定进程）、`pid == 0`（同组进程）、`pid == -1`（广播所有有权进程）。
  * 常见信号：`SIGINT (2)` 中断、`SIGQUIT (3)` 退出Dump、`SIGKILL (9)` 强杀、`SIGSEGV (11)` 段错误、`SIGTERM (15)` 请求终止、`SIGCHLD (17)` 子进程状态改变。
* **`alarm(unsigned int seconds)`**：
  * 设置定时器，倒计时结束发送 **`SIGALRM`**（默认终止进程）。
  * 进程唯一全局定时器；`alarm(0)` 取消定时；新设置会覆盖并返回上个定时器剩余秒数。

### 3. `signal()` vs `sigaction()`

* **`signal()` 的缺陷**：
  1. 跨平台语义不一致（系统调用是否自动重启 `SA_RESTART` 不统一）；
  2. 早期 UNIX 执行 handler 时会自动重置为 `SIG_DFL`；
  3. 无法在处理期间临时阻塞其他指定信号；
  4. 无法传递附加数据。
* **`sigaction()` 现代推荐**：

```c
struct sigaction {
    void     (*sa_handler)(int);                        // 普通处理函数
    void     (*sa_sigaction)(int, siginfo_t *, void *); // 高级处理函数 (配合 SA_SIGINFO)
    sigset_t   sa_mask;                                 // 处理期间临时屏蔽的信号集
    int        sa_flags;                                // 控制标志：SA_RESTART, SA_SIGINFO
    void     (*sa_restorer)(void);                      // 废弃
};
```

* **常见 `sa_flags`**：
  * **`SA_RESTART`**：被该信号打断的慢速系统调用在 handler 返回后**自动重试**，避免返回 `EINTR`。
  * **`SA_SIGINFO`**：启用三参数的 `sa_sigaction`，可从 `siginfo_t` 获取发送者 PID/UID 等数据。

```c
#include <stdio.h>
#include <signal.h>
#include <unistd.h>

void handler(int sig, siginfo_t *info, void *context) {
    printf("Caught signal %d from PID %d\n", sig, info->si_pid);
}

int main() {
    struct sigaction sa = {0};
    sa.sa_sigaction = handler;
    sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigemptyset(&sa.sa_mask);
    sigaddset(&sa.sa_mask, SIGQUIT); // 处理期间临时屏蔽 SIGQUIT

    sigaction(SIGINT, &sa, NULL);    // 捕获 Ctrl+C
    while (1) pause();
    return 0;
}
```

---

## 四、高频面试速查

1. **`wait` 与 `waitpid` 区别？**
   * `wait` 只能阻塞等待任意子进程；`waitpid` 支持非阻塞（`WNOHANG`）并可指定等待特定 PID/进程组。
2. **如何防止僵尸进程？**
   * ① 父进程显式 `wait`/`waitpid`；② 捕获 `SIGCHLD` + `while(waitpid(-1, NULL, WNOHANG) > 0)`；③ `signal(SIGCHLD, SIG_IGN)` 让内核自动回收。
3. **`signal()` vs `sigaction()`？**
   * `signal()` 简单但不可靠且平台差异大；`sigaction()` 健壮，支持临时信号掩码（`sa_mask`）、系统调用自动重启（`SA_RESTART`）及携带参数（`SA_SIGINFO`）。
4. **不能被捕获或忽略的信号？**
   * `SIGKILL (9)` 和 `SIGSTOP (19)`。

---

## 相关笔记

- [[Linux进程1]] — `fork()` 衍生子进程与 `wait()`/`waitpid()` 资源回收
- [[Linux 命令]] — 使用 `ps aux`、`kill` 命令排查与清理僵尸/孤儿进程
- [[进程间通信IPC]] — 子进程退出向父进程发送 `SIGCHLD` 信号机制
- [[八股文知识图谱]] — 嵌入式八股文知识脉络全景
