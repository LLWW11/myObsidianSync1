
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

**代码示例：**

```c
int listenfd;
int clientfd;

fd_set master;
fd_set readfds;

FD_ZERO(&master);
FD_SET(listenfd, &master);

int maxfd = listenfd;
while (1)
{
    readfds = master;
    int ret = select(maxfd + 1,
                     &readfds,
                     NULL,
                     NULL,
                     NULL);
    for (int fd = 0; fd <= maxfd; fd++)
    {
        if (!FD_ISSET(fd, &readfds))
            continue;
        if (fd == listenfd)
        {   // 监听fd，每来一个就将其加入到
            clientfd = accept(listenfd, NULL, NULL);
            FD_SET(clientfd, &master);
            if (clientfd > maxfd)
                maxfd = clientfd;
        }
        else
        {
            char buf[1024];
            int n = read(fd, buf, sizeof(buf));
            if (n <= 0)
            {
                close(fd);
                FD_CLR(fd, &master);
            }
            else
            {
                // 处理数据
            }
        }
    }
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

#### 基本原理

`poll` 与 `select` 类似，也是 Linux/Unix 下的多路复用机制，但它解决了 `select` 的主要限制。

**核心思想：**
- 使用 `pollfd` 结构数组代替 `fd_set` 位图
- 不限制 FD 数量（仅受系统资源限制）
- 每次调用仍需传入所有感兴趣的 FD

#### 数据结构

```c
struct pollfd {
    int   fd;      // 文件描述符
    short events;  // 关注的事件类型（输入参数）
    short revents; // 实际发生的事件（输出参数）
};
```

**常用事件宏：**

| 事件 | 常量 | 说明 |
|------|------|------|
| 可读 | `POLLIN` | 缓冲区有数据可读 |
| 可写 | `POLLOUT` | 缓冲区可写入 |
| 错误 | `POLLERR` | 发生错误 |
| 关闭 | `POLLHUP` | 对端挂断 |
| 就绪 | `POLLIN \| POLLRDNORM` | 正常数据就绪 |

#### 系统调用流程

```
用户态                                      内核态
1. 创建 pollfd 数组
   ├─ 设置 fd（要监视的 FD）
   └─ 设置 events（感兴趣的事件）

2. 调用 poll()，传入数组

3. 内核复制 pollfd 数组

4. 内核阻塞等待事件发生

5. 某个 FD 就绪，内核修改 revents

6. 返回就绪的 FD 数量，用户态检查 revents
```

#### 代码示例

```c
int listenfd = socket(AF_INET, SOCK_STREAM, 0);
bind(listenfd, ...);
listen(listenfd, 10);

// 创建 pollfd 数组
struct pollfd fds[MAX_EVENTS];
int num_fds = 0;

// 添加监听 FD
fds[num_fds].fd = listenfd;
fds[num_fds].events = POLLIN;
num_fds++;

while (1) {
    
    int ret = poll(fds, num_fds, -1);// 调用 poll，timeout 为 -1 表示阻塞

    for (int i = 0; i < num_fds; i++) {
        if (fds[i].revents & POLLIN) {
            if (fds[i].fd == listenfd) {
                int clientfd = accept(listenfd, NULL, NULL);// 接受新连接
                fds[num_fds].fd = clientfd;
                fds[num_fds].events = POLLIN;
                num_fds++;
            } else {
                char buf[1024];// 读取数据
                int n = recv(fds[i].fd, buf, sizeof(buf), 0);

                if (n <= 0) {
                    close(fds[i].fd); // 客户端关闭
                    fds[i] = fds[num_fds - 1];
                    num_fds--; // 将最后一个 FD 移到当前位置，并减少数量
                }
                // 处理数据...
            }
        }
    }
}
```

#### poll vs select 对比

| 特性 | select | poll |
|------|--------|------|
| FD 结构 | `fd_set` 位图（固定大小） | `pollfd` 数组（动态大小） |
| FD 数量限制 | 1024（可调整） | 受系统资源限制 |
| 每轮开销 | 复制整个位图 | 复制整个数组 |
| 检查方式 | `FD_ISSET()` | 直接检查 `revents` |
| 时间复杂度 | O(n) | O(n) |

#### 优缺点

**优点：**
- ✅ 不限制 FD 数量（解决了 select 的主要瓶颈）
- ✅ API 灵活，可以同时监视多种事件
- ✅ 跨平台兼容性好

**缺点：**
- ❌ 每次调用仍需传入所有 FD（复制开销大）
- ❌ 仍需遍历全部 FD 来判断就绪状态（O(n)）
- ❌ 监视大量 FD 时性能不佳

#### 适用场景

```
适用：中小规模连接（几千到几万）
不适合：超大连接数（几十万以上）
```

**实际应用：**
- 网络服务器连接数适中
- 需要同时监视多种 I/O 事件
- 想要比 select 灵活但不需要 epoll

#### 性能优化建议

```c
// 1. 复用 pollfd 数组，避免重复分配
static struct pollfd fds[MAX_CONNECTIONS];

// 2. 使用非阻塞 I/O
int flags = fcntl(fd, F_GETFL, 0);
fcntl(fd, F_SETFL, flags | O_NONBLOCK);

// 3. 只关注真正需要的事件，避免不必要的检查
fds[i].events = POLLIN; // 只监听可读事件
```

---

#### 总结

**poll 的本质**：用数组代替位图，解决了 FD 数量限制，但保留了 `select` 的性能瓶颈。

**核心区别**：
- `select`：固定大小位图，FD 数量受限
- `poll`：动态数组，FD 数量无限制
- `epoll`：内核维护，仅返回就绪 FD（最优方案）

**面试回答模板**：
> poll 使用 `pollfd` 结构数组监视多个 FD，没有 FD 数量限制，但每次仍需复制和遍历全部 FD，时间复杂度 O(n)，适合中小规模高并发场景。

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
