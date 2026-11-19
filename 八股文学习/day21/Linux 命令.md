


---

## 一、常用文件、进程、网络和权限命令

Linux 应用/驱动开发基本功，面试常要求"口述常用命令"。

### 1. 文件类
| 命令 | 作用 | 易问点 |
|---|---|---|
| `ls -l` | 文件详情 | 第一列权限位 `rwxrwxr-x` 含义 |
| `cp / mv / rm` | 复制/移动/删除 | `rm -rf` 风险；`cp -r` 递归 |
| `find` | 按条件查找 | `find . -name "*.c"`；按大小/时间 |
| `grep -r` | 内容搜索 | `-n` 行号、`-i` 忽略大小写 |
| `cat / more / less` | 查看 | `less` 可翻页看大日志 |
| `head / tail` | 头尾 | `tail -f` 实时跟踪日志（排错高频） |
| `chmod / chown` | 改权限/属主 | `chmod 644` 数字法含义 |
| `ln` | 链接 | 软链接 `ln -s` vs 硬链接 |
| `tar / gzip` | 打包压缩 | `tar -zcvf` / `tar -zxvf` |

### 2. 进程类
| 命令 | 作用 |
|---|---|
| `ps aux` / `ps -ef` | 进程快照 |
| `top` / `htop` | 实时资源/CPU 占用 |
| `kill -9 PID` | 发 SIGKILL 终止进程 |
| `pkill / killall` | 按名杀进程 |
| `jobs / fg / bg` | 前后台作业控制 |
| `nohup ... &` | 后台稳定运行 |
| `strace -p PID` | 跟踪系统调用（驱动调试利器） |

### 3. 网络类
| 命令 | 作用 |
|---|---|
| `ifconfig` / `ip addr` | 查看/配置网卡 |
| `ping` | 连通性测试 |
| `netstat -anp` / `ss -lntp` | 端口监听与连接 |
| `telnet / nc` | 端口连通测试 |
| `tcpdump` | 抓包分析（驱动/协议排错） |
| `route` / `ip route` | 路由表 |
| `scp` | 跨机拷贝（开发板常用） |
| `ethtool` | 网卡速率/双工 |

### 4. 权限类
- `r=4, w=2, x=1` → `755` = `rwxr-xr-x`
- `chmod u+x file`、`chmod o-w file` 符号法
- `chown user:group file` 改属主属组
- `sudo` 提权；`su -` 切换用户环境
- 特殊位：`setuid`(4)、`setgid`(2)、`sticky`(1)

---

## 二、open、read、write、close、lseek

五个 **POSIX 文件 I/O 系统调用**（无缓冲，直接陷入内核），区别于 C 标准库 `fopen/fread/fwrite`（带用户态缓冲）。

### 头文件
```c
#include <fcntl.h>    // open 的 flag 常量
#include <unistd.h>   // read/write/close/lseek
#include <sys/stat.h> // 文件权限
```

### 1. open — 打开/创建文件
```c
int open(const char *pathname, int flags, mode_t mode);
```
- 返回值：成功返回**文件描述符 fd**（非负小整数），失败返回 `-1` 并设置 `errno`
- flags 必选其一：`O_RDONLY` / `O_WRONLY` / `O_RDWR`
- 常用可选：
  - `O_CREAT`：不存在则创建（需第三个参数 `mode`）
  - `O_TRUNC`：打开即清空
  - `O_APPEND`：每次写追加到末尾
  - `O_NONBLOCK`：非阻塞模式（网络/设备文件关键）
- 示例：
```c
int fd = open("test.txt", O_RDWR | O_CREAT, 0644);
if (fd < 0) { perror("open"); return -1; }
```

### 2. read — 读
```c
ssize_t read(int fd, void *buf, size_t count);
```
- 从 `fd` 读最多 `count` 字节到 `buf`
- 返回值：
  - `>0`：实际读到的字节数（可能小于 count，别假设一次读完）
  - `=0`：到达文件末尾（EOF）
  - `-1`：出错（如 `EINTR` 被信号中断）

### 3. write — 写
```c
ssize_t write(int fd, const void *buf, size_t count);
```
- 把 `buf` 中 `count` 字节写入 `fd`
- 返回值：实际写入字节数（常小于 count，需循环写）

### 4. close — 关闭
```c
int close(int fd);
```
- 释放文件描述符，**必须调用**，否则 fd 泄漏（默认上限 1024）

### 5. lseek — 移动读写偏移
```c
off_t lseek(int fd, off_t offset, int whence);
```
- `whence`：`SEEK_SET`(文件头) / `SEEK_CUR`(当前) / `SEEK_END`(文件尾)
- 返回新的偏移量；可用于**文件空洞**（跳过写产生空洞）
- 注意：**不能用于管道、socket、tty**，会返回 `-1`

### 面试高频坑
1. 返回值必须检查，且 `read/write` 要循环处理（"read 一次能读完所有数据吗？" → 不能）
2. 系统调用 vs 库函数：`open` 是系统调用，`fopen` 是库函数（`fopen` 内部调 `open`，多一层 buffer）
3. 普通文件 vs 设备文件：设备文件可能阻塞、可能返回少于请求字节，逻辑要健壮
4. 文件复制框架：
```c
char buf[4096];
ssize_t n;
while ((n = read(src_fd, buf, sizeof(buf))) > 0) {
    ssize_t w = 0;
    while (w < n) {
        ssize_t r = write(dst_fd, buf + w, n - w);
        if (r < 0) { perror("write"); break; }
        w += r;
    }
}
close(src_fd); close(dst_fd);
```

---

## 三、文件描述符和标准输入输出错误

### 1. 什么是文件描述符（fd）
- fd 是**内核为管理打开文件而分配给进程的非负整数索引**（0、1、2、3…）
- 进程通过 fd 表 → 内核打开文件表 → inode，间接访问文件
- 每个进程有独立 fd 表，默认上限 `ulimit -n`（常见 1024）
- **Linux 一切皆文件**：普通文件、设备(`/dev/xxx`)、管道、socket、标准输入输出，全用 fd 表示 → 统一 I/O 接口思想

### 2. 三个标准 fd（重点）
进程启动时内核自动打开三个 fd：

| fd | 宏 | 名称 | 对应设备 | 说明 |
|---|---|---|---|---|
| `0` | `STDIN_FILENO` | 标准输入 | 键盘 | `scanf`/`read(0,...)` 来源 |
| `1` | `STDOUT_FILENO` | 标准输出 | 终端 | `printf`/`write(1,...)` 去向 |
| `2` | `STDERR_FILENO` | 标准错误 | 终端 | `perror` 去向 |

**面试关键区别**：
- `stdout` 是**行缓冲**（连终端遇 `\n` 才刷；重定向到文件变全缓冲）
- `stderr` 是**无缓冲**（立即输出，保证错误不丢失）
- 重定向：`cmd > out.txt 2>&1`（stderr 并入 stdout）；`2>/dev/null`（丢弃错误）

### 3. fd 分配规则与复制
- `open` 返回**当前未使用的最小 fd 编号**
- 重定向底层原理：`close(1); open("log.txt", O_WRONLY|O_CREAT|O_TRUNC, 0644);` → 新文件占 fd=1，此后 `printf` 写进文件
- `dup` / `dup2` 复制 fd：`dup2(oldfd, newfd)` 让 newfd 指向 oldfd 同一文件（管道、重定向常用）
- `fork` 后父子**共享**同一 fd 表项，但关闭时各自独立引用计数

### 4. 与文件 I/O 的整体关系
```
用户程序
  │  write(1, ...)  /  read(0, ...)
  ▼
文件描述符表 (进程私有)
  │  fd → 打开文件表项(file struct)
  ▼
内核打开文件表 (offset、flags、引用计数)
  │
  ▼
inode (真正的文件/设备驱动)
```
理解链路可解释：
- 两个 fd（dup 或 fork）为何共享同一文件偏移
- `lseek` 改的是打开文件表里的 offset 而非 inode

---

## 自测题（建议脱稿）
1. `open` 返回 -1 说明什么？如何看到原因？
2. `read` 一次一定能读完 `count` 字节吗？写出健壮读取循环。
3. 系统调用 `open` 和标准库 `fopen` 的区别？
4. fd=0/1/2 分别是什么？`stdout` 和 `stderr` 缓冲策略有何不同？
5. `lseek` 能否用于 socket？为什么？
6. 如何用 `close(1)+open()` 或 `dup2` 实现输出重定向？

---

## 相关笔记

- [[Linux IO]] — 查看和重定向文件描述符、管道命令与标准流
- [[Linux进程1]] — `ps`、`top` 进程监控与生命周期排查
- [[进程间通信IPC]] — `ipcs`、`ipcrm` 检查和清理共享内存与消息队列
- [[网络编程基础]] — `netstat`、`ss`、`lsof` 网络连接与端口调试
- [[八股文知识图谱]] — 嵌入式八股文知识脉络全景
