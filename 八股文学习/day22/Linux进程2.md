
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

## 四、守护进程（Daemon）

### 1. 概念与核心特征
* **定义**：Linux/Unix 系统中在后台长周期运行的特殊进程。独立于控制终端，通常随系统启动而启动、系统关闭而终止。
* **命名惯例**：系统服务进程名通常以 `d` 结尾（如 `sshd`、`systemd`、`crond`、`rsyslogd`）。
* **解决的问题**：
  * **脱离终端生命周期**：普通前台/后台进程受控于所属终端。终端关闭或网络中断时内核向会话内进程发送 `SIGHUP` 信号致其退出。守护进程脱离终端，**不受终端关闭影响**。
  * **切断不必要交互**：无需且不应占用前台标准输入/输出。

### 2. 守护进程 vs 普通后台进程 vs nohup

| 维度 | 普通前台进程 | 后台进程（`./app &`） | `nohup ./app &` | 守护进程（Daemon） |
| :--- | :--- | :--- | :--- | :--- |
| **所属终端 (TTY)** | 绑定当前终端 | 仍绑定当前终端 | 仍绑定当前终端 | **无终端（`?`）** |
| **终端关闭 (`SIGHUP`)** | 收到 `SIGHUP` 终止 | 收到 `SIGHUP` 终止 | 忽略 `SIGHUP` 继续运行 | **不受影响，长周期运行** |
| **父进程 (PPID)** | 当前 Shell 进程 | 当前 Shell 进程 | Shell 退出后被 1 号进程接管 | **启动后立即由 1 号进程（`init`/`systemd`）接管** |
| **工作目录与 FD** | 继承当前工作目录 | 继承当前工作目录 | 继承原目录与文件掩码 | **切换至根目录 `/`，重定向 0/1/2 至 `/dev/null`** |

### 3. 经典创建七步法与机制

```text
+-----------------------------------------------------+
| 1. fork() + exit() (父进程退出，子进程成为孤儿进程)      |
+-----------------------------------------------------+
                           |
                           v
+-----------------------------------------------------+
| 2. setsid() (脱离原终端与进程组，创建独立的新会话)        |
+-----------------------------------------------------+
                           |
                           v
+-----------------------------------------------------+
| 3. 第二次 fork() (可选但推荐：确保永不重新打开终端)       |
+-----------------------------------------------------+
                           |
                           v
+-----------------------------------------------------+
| 4. chdir("/") (切换工作目录，避免占用可卸载文件系统)      |
+-----------------------------------------------------+
                           |
                           v
+-----------------------------------------------------+
| 5. umask(0) (重设文件掩码，获取完全的文件创建控制权)      |
+-----------------------------------------------------+
                           |
                           v
+-----------------------------------------------------+
| 6. 关闭继承的文件描述符 / 重定向 0, 1, 2 到 /dev/null    |
+-----------------------------------------------------+
```

#### 关键步骤深度解析：

1. **第一次 `fork()` 并让父进程 `exit(0)`**：
   * 子进程变为孤儿进程，立即被 1 号进程接管。
   * **核心原因**：为 `setsid()` 铺垫。系统规定**进程组组长（Process Group Leader）不能调用 `setsid()`**。父进程通常是组长（`PID == PGID`），而 `fork()` 出的子进程虽然在父进程组中，但 `PID != PGID`，具备调用 `setsid()` 的资格。
2. **调用 `setsid()` 创建新会话**：
   * 使子进程脱离原控制终端（TTY）、原进程组（PGID）和原会话（SID）。
   * 此时子进程成为**新会话的会话首进程（Session Leader）**，摆脱旧终端控制。
3. **第二次 `fork()` 并让第一代子进程 `exit(0)`（高频考点）**：
   * 再次 `fork()` 后，第二代子进程继承新会话，但**不再是会话首进程**。
   * **目的**：在 System V 规范中，只有会话首进程打开终端设备（如 `/dev/tty*`）时才会自动建立控制终端。非会话首进程**永远无法再打开任何控制终端**，彻底杜绝隐患。
4. **改变工作目录 `chdir("/")`**：
   * 进程若留在原挂载目录（如 `/mnt/usb`、`/home/user`），该挂载点将因被占用而无法执行 `umount`。通常切至根目录 `/`。
5. **重设文件掩码 `umask(0)`**：
   * 清除从父进程继承的限制性 `umask`，使守护进程创建文件时能自由指定所需的完整权限。
6. **关闭并重定向标准 I/O（0, 1, 2）到 `/dev/null`**：
   * 脱离终端后，标准输入、输出、错误已无终端对接。残留的 `printf` 或输入调用可能引发 I/O 错误或 `SIGPIPE`。
   * 通常打开 `/dev/null`，使用 `dup2()` 将 0、1、2 统一重定向到黑洞设备。

### 4. C 语言代码实现

```c
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>

int init_daemon(void) {
    // 1. 第一次 fork，让父进程退出
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid > 0) exit(0); // 父进程退出

    // 2. 创建新会话，脱离原终端
    if (setsid() < 0) return -1;

    // 3. 第二次 fork，杜绝再次获取控制终端
    pid = fork();
    if (pid < 0) return -1;
    if (pid > 0) exit(0); // 第一代子进程退出

    // 4. 重设文件权限掩码
    umask(0);

    // 5. 切换工作目录至根目录
    if (chdir("/") < 0) return -1;

    // 6. 重定向标准输入、标准输出、标准错误到 /dev/null
    int fd = open("/dev/null", O_RDWR);
    if (fd != -1) {
        dup2(fd, STDIN_FILENO);
        dup2(fd, STDOUT_FILENO);
        dup2(fd, STDERR_FILENO);
        if (fd > 2) close(fd);
    }

    return 0;
}

int main() {
    if (init_daemon() < 0) {
        exit(1);
    }

    // 守护进程主业务循环
    while (1) {
        // 实际业务通常借助 syslog() 记录运行状态
        sleep(5);
    }
    return 0;
}
```

> **系统库函数封装**：
> Glibc 提供了现成的系统函数 `daemon(int nochdir, int noclose)`：
> * `nochdir == 0`：自动切换工作目录到根目录 `/`；
> * `noclose == 0`：自动将标准 I/O（0, 1, 2）重定向到 `/dev/null`。

### 5. 守护进程的排查与观察

在 Linux 终端通过 `ps` 命令查看：
```bash
ps -axj | grep 守护进程名
```
关键字段特征：
* **`PPID`**：为 `1`（由 `systemd` 或 `init` 接管）。
* **`TTY`**：显示为 **`?`**（脱离控制终端）。
* **`TPGID`**：显示为 **`-1`**（无前台进程组）。

---

## 五、高频面试速查

1. **`wait` 与 `waitpid` 区别？**
   * `wait` 只能阻塞等待任意子进程；`waitpid` 支持非阻塞（`WNOHANG`）并可指定等待特定 PID/进程组。
2. **如何防止僵尸进程？**
   * ① 父进程显式 `wait`/`waitpid`；② 捕获 `SIGCHLD` + `while(waitpid(-1, NULL, WNOHANG) > 0)`；③ `signal(SIGCHLD, SIG_IGN)` 让内核自动回收。
3. **`signal()` vs `sigaction()`？**
   * `signal()` 简单但不可靠且平台差异大；`sigaction()` 健壮，支持临时信号掩码（`sa_mask`）、系统调用自动重启（`SA_RESTART`）及携带参数（`SA_SIGINFO`）。
4. **不能被捕获或忽略的信号？**
   * `SIGKILL (9)` 和 `SIGSTOP (19)`。
5. **守护进程创建中，为什么 `setsid()` 之前必须执行一次 `fork()`？**
   * 调用 `setsid()` 的进程不能是进程组组长（`PID == PGID`）。父进程往往是组长，通过 `fork()` 分配的新子进程 PID 满足 `PID != PGID` 的硬性约束。
6. **为什么推荐二次 `fork()`？**
   * 第一次 `fork()` 并在子进程调用 `setsid()` 后，该子进程成为新会话首进程（Session Leader）。某些 UNIX/Linux 实现下，会话首进程调用 `open()` 打开终端设备文件可能会自动重新关联控制终端。二次 `fork()` 后的孙子进程不再是会话首进程，彻底杜绝了重新绑定控制终端的可能。
7. **守护进程与 `nohup ... &` 的本质区别？**
   * `nohup` 仅指示进程忽略 `SIGHUP` 信号，并未脱离原会话与终端（TTY 仍有绑定），且仍受原有文件掩码和目录限制；守护进程通过 `setsid()` 彻底创建独立新会话、脱离终端（TTY 为 `?`），重定向标准 I/O 并由 1 号进程接管。

---

## 相关笔记

- [[Linux进程1]] — `fork()` 衍生子进程与 `wait()`/`waitpid()` 资源回收
- [[Linux 命令]] — 使用 `ps aux`、`kill` 命令排查与清理僵尸/孤儿进程
- [[进程间通信IPC]] — 子进程退出向父进程发送 `SIGCHLD` 信号机制
- [[八股文知识图谱]] — 嵌入式八股文知识脉络全景
