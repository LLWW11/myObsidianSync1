

## 1. 一句话理解

**IO 多路复用（I/O Multiplexing）**：一个线程/进程通过一个系统调用，同时监视多个文件描述符（file descriptor，简称 FD）的 IO 事件；当某个 FD 就绪后，再对它进行 `read`、`write` 或 `accept`。

它解决的是：**一个线程如何高效管理大量连接**，而不是让一次 IO 操作同时读取多个文件。

典型应用：网络服务器、反向代理、Redis、Nginx、事件循环框架。

---

## 2. 先区分几个概念

### 2.1 文件描述符 FD

Linux 中，文件、管道、Socket 等都可以抽象为文件描述符。进程通过 FD 操作对应资源：

- `0`：标准输入；
- `1`：标准输出；
- `2`：标准错误；
- Socket 创建后也会得到一个 FD。

### 2.2 阻塞 IO 与非阻塞 IO

- **阻塞 IO**：调用 `read`/`recv` 后，如果暂时没有数据，线程会睡眠，直到数据到达或发生错误。
- **非阻塞 IO**：调用 `read`/`recv` 后，如果暂时没有数据，立即返回 `EAGAIN`/`EWOULDBLOCK`。

多路复用通常与**非阻塞 Socket**一起使用，但二者不是同一个概念：

- 非阻塞：解决“单个 FD 的 IO 调用是否阻塞”；
- 多路复用：解决“一个线程如何等待多个 FD 的事件”。

### 2.3 就绪（ready）不等于完成（complete）

多路复用返回的是“这个 FD 现在进行某种 IO 大概率不会阻塞”，例如：

- Socket 接收缓冲区有数据，可以读；
- 连接的发送缓冲区有空间，可以写；
- 监听 Socket 有新连接，可以 `accept`；
- 对端关闭连接，读事件通常也会触发，此时 `read` 返回 `0`。

它不是 Windows IOCP、Linux `io_uring` 那种“内核已经完成 IO 并返回结果”的完成通知模型。

---

## 3. 为什么需要 IO 多路复用

假设服务器有 1 万个客户端连接。

### 3.1 一个连接一个线程

每个连接创建一个线程，线程阻塞等待数据：

```text
线程1 -> 等待客户端1
线程2 -> 等待客户端2
...
线程10000 -> 等待客户端10000
```

问题：

- 线程栈占用大量内存；
- 线程创建、销毁和上下文切换成本高；
- 大部分线程都在睡眠，CPU 和调度资源利用率低；
- 并发量增大后，线程模型难以扩展。

### 3.2 非阻塞 IO + 轮询所有 FD

一个线程循环调用 `recv` 检查所有连接：

```text
for fd in all_fds:
    recv(fd)
```

如果大量 FD 都没有数据，就会产生很多无效系统调用，CPU 空转。

### 3.3 IO 多路复用

线程把多个 FD 交给内核，由内核负责等待：

```text
while (running) {
    ready_fds = wait_for_events(all_fds);
    for (fd in ready_fds) {
        handle(fd);
    }
}
```

线程只处理就绪 FD，不必为每个连接创建线程，也不必反复检查无事件 FD。

---

## 4. 工作流程

以 TCP 服务器为例：

1. 创建监听 Socket；
2. `bind` 绑定 IP 和端口；
3. `listen` 转为监听状态；
4. 创建多路复用实例（`select`/`poll`/`epoll`）；
5. 将监听 FD 加入事件集合，监听读事件；
6. 调用等待函数；
7. 如果监听 FD 就绪，说明有新连接，循环调用 `accept`；
8. 将新的客户端 FD 加入事件集合；
9. 如果客户端 FD 可读，循环 `read`/`recv` 读取数据并处理；
10. 如果读到 `0`，说明对端关闭连接，移除 FD 并关闭；
11. 如果数据未发送完，关注可写事件，发送完后及时取消可写监听。

伪代码：

```c
for (;;) {
    n = event_wait(events);

    for (each ready fd) {
        if (fd == listen_fd) {
            while ((client_fd = accept(listen_fd, ...)) >= 0) {
                set_nonblocking(client_fd);
                add_event(client_fd, READ);
            }
        } else if (readable(fd)) {
            while ((len = recv(fd, buf, sizeof(buf), 0)) > 0) {
                process(buf, len);
            }
            if (len == 0) {
                remove_event(fd);
                close(fd);
            }
        }
    }
}
```

---

## 5. select、poll、epoll 对比

### 5.1 select

#### API 特点

```c
int select(int nfds,
           fd_set *readfds,
           fd_set *writefds,
           fd_set *exceptfds,
           struct timeval *timeout);
```

使用步骤：

1. 用 `FD_SET` 将 FD 放入集合；
2. 调用 `select` 阻塞等待；
3. 返回后遍历 FD，使用 `FD_ISSET` 判断哪些 FD 就绪；
4. 处理事件。

#### 缺点

- 每次调用都要把 FD 集合从用户态复制到内核态；
- 返回后需要从 `0` 遍历到 `nfds - 1`，查找就绪 FD；
- `fd_set` 通常有 `FD_SETSIZE` 限制，Linux 常见默认值为 1024；
- `select` 会修改传入的集合，下一轮需要重新构造；
- 跨平台性较好，但性能和扩展性有限。

时间复杂度通常可理解为 **O(n)**，其中 n 是监视范围内的 FD 数量。

### 5.2 poll

#### API 特点

```c
int poll(struct pollfd *fds, nfds_t nfds, int timeout);

struct pollfd {
    int   fd;
    short events;   // 关注的事件
    short revents;  // 实际发生的事件
};
```

相比 select，poll 使用动态数组描述 FD，不需要 `FD_SETSIZE` 这种位图大小限制，接口也更直观。

#### 缺点

- 每次调用仍要把整个数组复制到内核；
- 返回后仍需遍历整个数组寻找就绪 FD；
- 监视 FD 数量大、但活跃 FD 很少时，遍历成本明显；
- 仍然没有保存内核中的事件注册关系，每轮都要传递完整集合。

时间复杂度通常为 **O(n)**。

### 5.3 epoll

epoll 是 Linux 特有的高性能 IO 多路复用机制，主要 API：

```c
int epoll_create1(int flags);
int epoll_ctl(int epfd, int op, int fd, struct epoll_event *event);
int epoll_wait(int epfd,
               struct epoll_event *events,
               int maxevents,
               int timeout);
```

#### 两类数据结构

- **interest list**：内核保存的“需要关注哪些 FD 及哪些事件”；
- **ready list**：内核维护的“当前已经就绪的 FD”。

`epoll_ctl` 负责增删改关注项，`epoll_wait` 只返回 ready list 中的就绪事件，因此不必每次把全部 FD 重新传入内核，也不必扫描全部 FD。

#### 常见操作

```c
struct epoll_event ev;
ev.events = EPOLLIN;
ev.data.fd = client_fd;

epoll_ctl(epfd, EPOLL_CTL_ADD, client_fd, &ev);

int n = epoll_wait(epfd, events, MAX_EVENTS, -1);
for (int i = 0; i < n; i++) {
    int fd = events[i].data.fd;
    // 处理 events[i].events
}
```

#### 特点

- 事件注册与等待分离，FD 集合不必每轮重复传递；
- 返回就绪事件，避免遍历全部 FD；
- 适合大量连接、少量活跃连接的场景；
- FD 数量主要受进程资源限制，而不是 `FD_SETSIZE` 限制；
- 只适用于 Linux，代码不可直接跨平台。

就绪事件较少时，`epoll_wait` 的获取成本通常接近 **O(k)**，k 为本次就绪 FD 数；但事件处理、内核唤醒和特殊场景仍会带来额外开销，不能简单理解为任何情况下都严格 O(1)。

---

## 6. select、poll、epoll 总结表

| 对比项 | select | poll | epoll |
|---|---|---|---|
| 平台 | 跨平台 | 跨平台 | Linux 特有 |
| FD 集合 | 位图 | `pollfd` 数组 | 内核维护注册表 |
| FD 数量限制 | 常见有 `FD_SETSIZE` 限制 | 无固定位图上限，受资源限制 | 受系统/进程资源限制 |
| 每轮传递全部 FD | 是 | 是 | 否，注册与等待分离 |
| 返回后是否遍历全部 FD | 是 | 是 | 通常只处理就绪 FD |
| 时间复杂度 | O(n) | O(n) | 常见为 O(k) |
| 事件触发模式 | 一般水平触发 | 一般水平触发 | 支持 LT/ET |
| 使用难度 | 简单 | 简单 | 较复杂 |
| 适用场景 | FD 少、重视兼容性 | 需要更灵活的数组接口 | Linux 高并发网络服务 |

---

## 7. epoll 的 LT 与 ET

### 7.1 水平触发 LT（Level Triggered）

默认模式。只要条件仍然满足，就会持续通知：

- 接收缓冲区还有数据，就继续报告可读；
- 发送缓冲区仍有空间，就可能继续报告可写。

优点：编程简单，不容易因为一次没有读完而永久丢事件。

### 7.2 边缘触发 ET（Edge Triggered）

只在状态发生变化时通知，例如从“不可读”变为“可读”。

使用 ET 时必须：

- 将 FD 设置为非阻塞；
- 收到事件后循环读，直到返回 `EAGAIN`/`EWOULDBLOCK`；
- 写数据同样应尽量写到 `EAGAIN`；
- 正确保存未发送完的数据。

否则可能出现：第一次通知只读了一部分数据，剩余数据没有新的边沿事件，导致连接“看起来卡住”。

### 7.3 LT 与 ET 面试对比

| 项目 | LT | ET |
|---|---|---|
| 通知条件 | 条件满足就通知 | 状态变化时通知 |
| 编程难度 | 低 | 高 |
| 是否必须非阻塞 | 实践中建议使用 | 基本必须 |
| 处理方式 | 可一次处理一部分 | 必须循环处理到 `EAGAIN` |
| 事件通知次数 | 可能较多 | 通常较少 |

---

## 8. 常见事件与注意事项

### 8.1 可读事件不只代表“有数据”

可读可能表示：

- 接收缓冲区有数据；
- 对端正常关闭，`read` 返回 `0`；
- 发生错误，需要检查错误状态。

因此不能只判断“可读就直接处理业务”，还要处理 `0` 和错误码。

### 8.2 可写事件不要永久监听

大多数时候 Socket 都是可写的。如果一直监听 `EPOLLOUT`，事件循环可能被可写事件占满，造成 CPU 空转。

通常做法：只有发送缓冲区有未发送数据时才注册可写事件，发送完后立即取消。

### 8.3 必须处理部分读写

`recv`/`send` 一次返回的字节数不一定等于应用层消息长度：

- TCP 是字节流，没有消息边界；
- `send` 可能只发送一部分；
- 非阻塞 IO 可能返回 `EAGAIN`。

应用层需要自行设计消息边界，例如固定长度、分隔符或“长度字段 + 消息体”。

### 8.4 惊群问题

多个线程/进程等待同一个监听 Socket 时，一个连接到来可能唤醒多个等待者，但最终只有一个能成功处理，其他线程被无效唤醒，这称为惊群。

Linux epoll 支持 `EPOLLEXCLUSIVE` 等机制缓解部分场景；工程上也常采用单线程事件循环、负载均衡或合理的进程模型。

### 8.5 关闭与错误事件

实际代码通常需要关注：

- `EPOLLIN`：可读；
- `EPOLLOUT`：可写；
- `EPOLLERR`：错误；
- `EPOLLHUP`：挂断；
- `EPOLLRDHUP`：对端半关闭。

错误和挂断事件通常需要及时清理 FD。具体处理仍应结合 `read`、`write` 和 `getsockopt(SO_ERROR)` 的结果。

---

## 9. 一组高频面试题

### Q1：IO 多路复用的优点是什么？

一个线程可以同时等待多个 FD，只在有事件时处理，减少线程数量、上下文切换和无效轮询，适合高并发连接管理。

### Q2：select 和 poll 的主要区别？

select 使用固定大小的 FD 位图，并且存在常见的 `FD_SETSIZE` 限制；poll 使用 `pollfd` 动态数组，接口更灵活。但二者每次都要传递并遍历全部 FD，整体复杂度都是 O(n)。

### Q3：epoll 为什么比 select/poll 高效？

epoll 通过 `epoll_ctl` 将关注的 FD 注册到内核，只在注册关系变化时修改；等待时由内核直接返回就绪 FD，不需要每轮复制和扫描全部 FD，因此在大量连接、少量活跃连接时更有优势。

### Q4：epoll 的 LT 和 ET 有什么区别？

LT 是条件满足就持续通知，编程简单；ET 只在状态变化时通知，减少重复通知，但必须使用非阻塞 FD，并循环读写直到 `EAGAIN`，否则可能漏处理数据。

### Q5：为什么 epoll 一般要配合非阻塞 IO？

多路复用只保证事件发生瞬间操作大概率不阻塞，不保证后续每次操作都不阻塞。设为非阻塞后，即使数据被其他线程抢先读走、或者一次读写未完成，事件循环也不会被单个 FD 卡住。

### Q6：epoll 是同步 IO 还是异步 IO？

通常认为 epoll 属于**同步 IO 多路复用**：它只负责通知 FD 就绪，真正的 `read`/`write` 仍由应用线程主动执行。它不是严格意义上的异步 IO 完成通知。

### Q7：多路复用适合所有场景吗？

它主要优化“连接很多、每个连接大部分时间在等待”的场景。如果单个连接上的计算很重，仍会阻塞事件循环，需要拆分任务、线程池或进程池；如果连接数很少，select/poll 的简单性可能更重要。

---

## 10. 最终背诵版

IO 多路复用允许一个线程同时监视多个文件描述符，内核在 FD 就绪时通知线程，线程再执行实际的读写。select 使用位图，存在 FD 数量限制，每次需要复制并遍历 FD；poll 使用动态数组，解决了位图大小问题，但仍需每次复制和遍历；epoll 将 FD 注册关系保存在内核，并维护就绪队列，等待时直接返回就绪 FD，在高并发、低活跃连接场景下效率更高。epoll 支持 LT 和 ET：LT 条件满足就通知，ET 只在状态变化时通知，ET 必须配合非阻塞 IO 并循环处理到 `EAGAIN`。
