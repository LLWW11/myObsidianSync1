
---

## 1. 基本概念

IO 多路复用：**一个线程通过一次系统调用，同时监视多个文件描述符（FD）**。当某个 FD 就绪后，再执行 `read`、`write` 或 `accept`。

它解决的是“一个线程管理多个连接”，不是一次读取多个文件。

- 阻塞 IO：没有数据时，线程等待。
- 非阻塞 IO：没有数据时，立即返回 `EAGAIN`。
- 多路复用：统一等待多个 FD 的事件。

多路复用返回的是“FD 就绪”，不代表 IO 已经完成；真正的读写仍由应用程序执行，因此它属于**同步 IO**。

## 2. 为什么需要

一个连接一个线程：线程数量、内存占用和上下文切换成本高。

非阻塞 IO 轮询所有 FD：大量无效检查，浪费 CPU。

IO 多路复用：内核负责等待，线程只处理就绪的 FD，适合高并发连接。

## 3. 基本流程

1. 创建监听 Socket，执行 `bind`、`listen`。
2. 将监听 FD 加入事件集合。
3. 调用 `select`、`poll` 或 `epoll_wait` 等待事件。
4. 监听 FD 就绪：循环 `accept`，并将客户端 FD 加入集合。
5. 客户端 FD 可读：循环 `recv` 并处理数据。
6. `recv` 返回 `0`：对端关闭，移除并关闭 FD。
7. 有未发送完的数据时监听可写，发送完后取消可写监听。

## 4. select、poll、epoll

### select

**基本特点：**

- 使用 `fd_set` 位图保存 FD（位集）。
- 每次调用都要将 FD 集合传入内核，等待完成后返回。
- 返回后需要遍历 FD，使用 `FD_ISSET(fd, &set)` 判断是否就绪。
- 常见存在 `FD_SETSIZE` 限制（通常为 1024，部分系统可达 2048）。
- 时间复杂度：`O(n)`。
- 优点是简单、跨平台；缺点是扩展性差。

**代码示例：**（同时监听键盘输入和socket）

```c
#include <stdio.h>
#include <sys/select.h>
#include <unistd.h>
#include <sys/socket.h>

int main() {
    int sock = socket(...);  // 假设已创建并连接
    fd_set readfds;
    int max_fd = (sock > STDIN_FILENO) ? sock : STDIN_FILENO;

    while (1) {
        FD_ZERO(&readfds);         //清空位图
        FD_SET(STDIN_FILENO, &readfds);
        FD_SET(sock, &readfds);    //添加到可读事件集合

        struct timeval tv = {5, 0}; // 5 秒超时
        //这个不是 fd 数量而是 fd 本身，因此是0~max_fd,总共(max_fd + 1)个
        int ret = select(max_fd + 1, &readfds, NULL, NULL, &tv);
        if (ret == -1) {
            perror("select");
            break;
        } else if (ret == 0) {
            printf("超时，无事件\n");
            continue;
        }

        if (FD_ISSET(STDIN_FILENO, &readfds)) {
            // 处理标准输入
            char buf[256];
            read(STDIN_FILENO, buf, sizeof(buf));
        }
        if (FD_ISSET(sock, &readfds)) {
            // 处理 socket 数据
            char buf[1024];
            recv(sock, buf, sizeof(buf), 0);
        }
    }
    return 0;
}
```

**系统调用过程：**

1. **用户态**：将 FD 集合复制到内核，设置超时时间。
2. **内核态**：阻塞等待，直到有 FD 就绪或超时。
3. **返回**：内核修改 FD 集合（标记就绪 FD），返回就绪 FD 数量。
4. **用户态**：遍历 FD，使用 `FD_ISSET` 检查哪些就绪。

**FD_SETSIZE 限制和解决方法：**

- **限制原因**：使用整数数组实现，每个 FD 占用一位。
- **解决方案**：
  1. 使用 `pselect` + `sigprocmask`，间接绕过。
  2. 使用多个 `select`，每个处理部分 FD。
  3. 升级系统或使用其他 API（如 epoll）。

**性能瓶颈：**

1. **每次调用都要复制 FD 集合**：每次 select 都要将整个 FD 集合从用户态复制到内核态，高频率调用时开销大。
2. **需要遍历全部 FD**：即使只有少量 FD 就绪，也要遍历整个位图。
3. **FD_SETSIZE 限制**：连接数超过 1024 时无法直接使用。

### poll

- 使用 `pollfd` 数组保存 FD 和事件：

```c
struct pollfd {
    int   fd;
    short events;
    short revents;
};
```

- 没有 select 的固定大小位图限制。
- 但每次仍需复制整个数组到内核，并遍历全部 FD。
- 时间复杂度：`O(n)`。

### epoll

Linux 特有，主要 API：

```c
epoll_create1();             // 创建实例
epoll_ctl(epfd, op, fd, event); // 增删改 FD
epoll_wait(epfd, events, maxevents, timeout); // 等待事件
```

- 内核保存关注的 FD（interest list）。
- 内核维护已经就绪的 FD（ready list）。
- FD 只需通过 `epoll_ctl` 注册一次，等待时直接返回就绪 FD。
- 不需要每轮复制、扫描全部 FD。
- 大量连接、少量活跃连接时效率高，常见复杂度接近 `O(k)`，k 为就绪 FD 数。

## 5. 对比表

| 对比项 | select | poll | epoll |
|---|---|---|---|
| 平台 | 跨平台 | 跨平台 | Linux |
| FD 结构 | 位图 | 数组 | 内核注册表 + 就绪队列 |
| 每轮传入全部 FD | 是 | 是 | 否 |
| 返回后遍历全部 FD | 是 | 是 | 否，处理就绪 FD |
| 复杂度 | O(n) | O(n) | 通常 O(k) |
| FD 数量限制 | 常有 `FD_SETSIZE` | 受系统资源限制 | 受系统资源限制 |
| 触发模式 | LT | LT | LT/ET |
| 适用场景 | FD 少、重视兼容性 | 接口灵活的普通场景 | Linux 高并发服务 |

## 6. epoll 的 LT 与 ET

### LT：水平触发

只要条件满足就持续通知。例如接收缓冲区还有数据，就持续报告可读。

- 默认模式；
- 编程简单；
- 一次没有读完，下次仍会收到通知。

### ET：边缘触发

只在状态发生变化时通知，例如从不可读变为可读。

- 必须使用非阻塞 FD；
- 收到事件后要循环读写，直到返回 `EAGAIN`；
- 未处理完的数据要由应用层保存；
- 编程复杂，但通知次数更少。

## 7. 常见注意点

- 可读事件也可能代表对端关闭或发生错误，要处理 `recv == 0`。
- TCP 是字节流，没有消息边界，需要自行设计协议格式。
- `send` 可能只发送部分数据，必须维护发送缓冲区。
- 不要一直监听可写事件，否则 Socket 通常可写，可能导致 CPU 空转。
- 实际项目中应将 Socket 设置为非阻塞，避免单个 FD 阻塞事件循环。

## 8. 面试背诵版

IO 多路复用允许一个线程同时监视多个 FD，只有 FD 就绪时才进行读写。select 使用位图，每次需要复制并遍历 FD，且有 FD 数量限制；poll 使用动态数组，解决了位图限制，但仍需每次复制和遍历；epoll 将 FD 注册到内核并维护就绪队列，等待时直接返回就绪 FD，在高并发、低活跃连接场景下更高效。epoll 支持 LT 和 ET，ET 必须配合非阻塞 IO，并循环处理到 `EAGAIN`。
