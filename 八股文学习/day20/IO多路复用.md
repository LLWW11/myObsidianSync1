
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

#### 核心原理

epoll 是 Linux 特有的高效 I/O 多路复用机制，核心思想是**"内核驱动，应用参与"**。

**数据结构：**

1. **红黑树**：保存所有关注的 FD
   - 由内核维护
   - 插入、删除、查找都是 O(log n)
   - 每个节点关联一个 `epitem` 结构

2. **双向链表**：保存就绪的 FD
   - 只包含已就绪的 FD
   - 从内核返回给用户
   - 用户不需要遍历全部 FD

3. **回调机制**：内核事件驱动
   - 当某个 FD 就绪时，内核通过回调函数将其加入就绪链表
   - 用户调用 `epoll_wait` 时，直接返回就绪链表

#### 核心 API

```c
// 1. 创建 epoll 实例
int epoll_create1(int flags);
// flags = 0：创建
// flags = EPOLL_CLOEXEC：关闭时自动关闭 FD（推荐）

// 2. 控制 epoll 实例（增删改 FD）
int epoll_ctl(int epfd, int op, int fd, struct epoll_event *event);
// op：
//   EPOLL_CTL_ADD：添加新 FD
//   EPOLL_CTL_MOD：修改已有 FD
//   EPOLL_CTL_DEL：删除 FD

struct epoll_event {
    uint32_t     events;  // 事件类型（EPOLLIN、EPOLLOUT 等）
    epoll_data_t data;    // 用户数据（文件描述符或指针）
};

// 3. 等待事件
int epoll_wait(int epfd, struct epoll_event *events, int maxevents, int timeout);
// 返回就绪的 FD 数量
// timeout：毫秒
//   -1：阻塞等待，直到有事件
//   0：立即返回，不阻塞
//   >0：最多等待指定毫秒

// 4. ET 模式专用 API（可选）
int epoll_pwait(int epfd, struct epoll_event *events, int maxevents, int timeout, const sigset_t *sigmask);
// 类似 epoll_wait，但可以指定信号掩码
```

#### 工作流程

```
┌─────────────────────────────────────────────────────────────┐
│                        用户程序                              │
└─────────────────────────────────────────────────────────────┘
                              │
                              ▼
                    ┌────────────────┐
                    │ epoll_create1  │  ← 创建 epoll 实例
                    │    (1)         │
                    └────────────────┘
                              │
                              ▼
                    ┌────────────────┐
                    │ epoll_ctl      │  ← 添加 FD 到红黑树
                    │ (EPOLL_CTL_ADD)│
                    └────────────────┘
                              │
                              ▼
                    ┌────────────────┐
                    │ epoll_wait     │  ← 等待事件
                    │    (2)         │
                    └────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────┐
│                        内核空间                              │
└─────────────────────────────────────────────────────────────┘
                              │
                    ┌────────────────┐
                    │   红黑树        │  ← 维护所有 FD
                    │   (所有FD)      │
                    └────────────────┘
                              │
                              ▼
                    ┌────────────────┐
                    │   就绪链表      │  ← 只存就绪的 FD
                    │   (回调机制)    │
                    └────────────────┘
```

**详细步骤：**

1. **创建实例**：
   ```c
   int epfd = epoll_create1(0);  // 返回 epoll 实例的文件描述符
   ```

2. **添加 FD**：
   ```c
   struct epoll_event ev;
   ev.events = EPOLLIN;  // 监听可读事件
   ev.data.fd = listenfd;  // 关联 FD
   epoll_ctl(epfd, EPOLL_CTL_ADD, listenfd, &ev);
   ```

3. **等待事件**：
   ```c
   struct epoll_event events[MAX_EVENTS];
   int nfds = epoll_wait(epfd, events, MAX_EVENTS, -1);
   ```

4. **处理就绪 FD**：
   ```c
   for (int i = 0; i < nfds; i++) {
       if (events[i].data.fd == listenfd) {
           // 新连接到来
       } else {
           // 处理数据
       }
   }
   ```

#### epoll vs select/poll 性能优势

| 对比项 | select/poll | epoll |
|--------|-------------|-------|
| **数据结构** | 位图/数组 | 红黑树 + 就绪链表 |
| **FD 数量限制** | select：1024 | 理论无限制 |
| **每次调用开销** | 复制 FD 集合 | 无需复制 |
| **遍历范围** | 全部 FD | 仅就绪 FD |
| **时间复杂度** | O(n) | O(1) 或 O(k) |
| **内核空间占用** | 每次复制到内核 | 只注册一次 |
| **事件驱动** | 轮询 | 回调机制 |

**性能优势解释：**

1. **零拷贝**：FD 只需通过 `epoll_ctl` 注册一次，不需要每次调用都复制
2. **事件驱动**：基于回调机制，只在 FD 就绪时加入就绪链表
3. **精确遍历**：只需处理就绪的 FD，而不是全部 FD

**复杂度分析：**

- **select/poll**：O(n)，无论多少 FD 就绪，都需要遍历全部
- **epoll**：
  - 链表查找：O(k)，k 为就绪 FD 数
  - 红黑树操作：O(log n)，n 为 FD 总数
  - 理想情况：O(k)，只有少量 FD 就绪时效率极高

#### LT vs ET 模式

epoll 支持两种触发模式：

##### 1. LT（Level-Triggered）水平触发

**特点：**
- **默认模式**，Linux 中默认使用
- 只要条件满足就持续通知
- 收到通知后，如果不处理完，下次还会继续通知

**工作原理：**
```
接收缓冲区有数据 → 通知可读 → read 后仍有数据 → 再次通知可读
```

**优点：**
- ✅ 编程简单，不容易漏事件
- ✅ 不需要循环处理到 `EAGAIN`

**缺点：**
- ❌ 可能有重复通知
- ❌ 就绪 FD 多时，通知频繁

**使用方式：**
```c
ev.events = EPOLLIN;  // 不指定 EPOLLET，默认 LT
epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &ev);
```

##### 2. ET（Edge-Triggered）边缘触发

**特点：**
- 只在状态**变化时**通知一次
- 从不可读 → 可读（边缘变化），只通知一次
- 必须使用**非阻塞** FD
- 必须循环处理直到返回 `EAGAIN`

**工作原理：**
```
接收缓冲区从空 → 有数据（边缘变化）→ 通知一次 → 循环读取直到 EAGAIN
接收缓冲区有数据 → read 后仍有数据 → 不会再次通知（因为状态没变）
```

**代码示例：**
```c
// 1. 设置非阻塞
int flags = fcntl(fd, F_GETFL, 0);
fcntl(fd, F_SETFL, flags | O_NONBLOCK);

// 2. 注册 ET 模式
struct epoll_event ev;
ev.events = EPOLLIN | EPOLLET;  // 指定 EPOLLET
ev.data.fd = fd;
epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &ev);

// 3. 处理事件（循环直到 EAGAIN）
while (1) {
    char buf[1024];
    int n = recv(fd, buf, sizeof(buf), 0);
    if (n > 0) {
        // 处理数据
    } else if (n == 0) {
        // 对端关闭
        break;
    } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
        // 没有更多数据了
        break;
    } else {
        // 错误
        break;
    }
}
```

**优点：**
- ✅ 事件通知更少，减少 CPU 消耗
- ✅ 更适合高并发场景
- ✅ 适合处理大量数据

**缺点：**
- ❌ 编程复杂，容易遗漏事件
- ❌ 必须使用非阻塞 IO
- ❌ 需要维护应用层缓冲区

**使用场景：**
- 大数据传输
- 需要最大化性能的场景
- 对编程复杂度不敏感

#### 完整代码示例（LT 模式）

```c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/epoll.h>
#include <fcntl.h>

#define PORT 8888
#define MAX_EVENTS 1024
#define BUFFER_SIZE 1024

int set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

int main() {
    int listenfd = socket(AF_INET, SOCK_STREAM, 0);
    set_nonblocking(listenfd);

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(PORT);

    bind(listenfd, (struct sockaddr*)&addr, sizeof(addr));
    listen(listenfd, 10);

    // 创建 epoll 实例
    int epfd = epoll_create1(0);
    if (epfd == -1) {
        perror("epoll_create1");
        exit(1);
    }

    // 添加监听 FD
    struct epoll_event ev;
    ev.events = EPOLLIN;
    ev.data.fd = listenfd;
    if (epoll_ctl(epfd, EPOLL_CTL_ADD, listenfd, &ev) == -1) {
        perror("epoll_ctl");
        exit(1);
    }

    // 监听事件
    struct epoll_event events[MAX_EVENTS];

    printf("Server listening on port %d\n", PORT);

    while (1) {
        // 等待事件
        int nfds = epoll_wait(epfd, events, MAX_EVENTS, -1);
        if (nfds == -1) {
            perror("epoll_wait");
            continue;
        }

        for (int i = 0; i < nfds; i++) {
            int fd = events[i].data.fd;

            if (fd == listenfd) {
                // 新连接到来
                struct sockaddr_in client_addr;
                socklen_t addr_len = sizeof(client_addr);
                int clientfd = accept(listenfd, (struct sockaddr*)&client_addr, &addr_len);

                if (clientfd == -1) {
                    perror("accept");
                    continue;
                }

                set_nonblocking(clientfd);

                // 添加到 epoll
                struct epoll_event client_ev;
                client_ev.events = EPOLLIN;
                client_ev.data.fd = clientfd;
                if (epoll_ctl(epfd, EPOLL_CTL_ADD, clientfd, &client_ev) == -1) {
                    perror("epoll_ctl");
                    close(clientfd);
                    continue;
                }

                printf("New client connected: %s:%d\n",
                       inet_ntoa(client_addr.sin_addr),
                       ntohs(client_addr.sin_port));
            }
            else {
                // 处理客户端数据
                char buffer[BUFFER_SIZE];
                int n = recv(fd, buffer, BUFFER_SIZE, 0);

                if (n <= 0) {
                    // 客户端关闭或错误
                    printf("Client %d disconnected\n", fd);
                    close(fd);
                    epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
                } else {
                    // 回显数据
                    send(fd, buffer, n, 0);
                }
            }
        }
    }

    close(epfd);
    close(listenfd);
    return 0;
}
```

#### 完整代码示例（ET 模式）

```c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <arpa/inet.h>
#include <sys/epoll.h>
#include <fcntl.h>

#define PORT 8888
#define MAX_EVENTS 1024
#define BUFFER_SIZE 4096

int set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

// 处理可读事件（ET 模式必须循环读取）
void handle_read(int epfd, int fd) {
    char buffer[BUFFER_SIZE];
    int n;

    while (1) {
        n = recv(fd, buffer, BUFFER_SIZE, 0);
        if (n > 0) {
            // 处理数据
            send(fd, buffer, n, 0);
        }
        else if (n == 0) {
            // 对端关闭
            printf("Client %d disconnected\n", fd);
            close(fd);
            epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
            break;
        }
        else if (errno == EAGAIN || errno == EWOULDBLOCK) {
            // 没有更多数据了
            break;
        }
        else {
            // 错误
            perror("recv");
            close(fd);
            epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
            break;
        }
    }
}

int main() {
    int listenfd = socket(AF_INET, SOCK_STREAM, 0);
    set_nonblocking(listenfd);

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(PORT);

    bind(listenfd, (struct sockaddr*)&addr, sizeof(addr));
    listen(listenfd, 10);

    int epfd = epoll_create1(0);
    struct epoll_event ev, events[MAX_EVENTS];

    ev.events = EPOLLIN | EPOLLET;  // ET 模式
    ev.data.fd = listenfd;
    epoll_ctl(epfd, EPOLL_CTL_ADD, listenfd, &ev);

    printf("Server listening on port %d (ET mode)\n", PORT);

    while (1) {
        int nfds = epoll_wait(epfd, events, MAX_EVENTS, -1);

        for (int i = 0; i < nfds; i++) {
            if (events[i].data.fd == listenfd) {
                struct sockaddr_in client_addr;
                socklen_t addr_len = sizeof(client_addr);

                while (1) {
                    int clientfd = accept(listenfd, (struct sockaddr*)&client_addr, &addr_len);
                    if (clientfd == -1) {
                        if (errno == EAGAIN || errno == EWOULDBLOCK) {
                            // 所有连接已处理完
                            break;
                        }
                        perror("accept");
                        break;
                    }

                    set_nonblocking(clientfd);
                    ev.events = EPOLLIN | EPOLLET;
                    ev.data.fd = clientfd;
                    epoll_ctl(epfd, EPOLL_CTL_ADD, clientfd, &ev);

                    printf("New client: %s:%d\n",
                           inet_ntoa(client_addr.sin_addr),
                           ntohs(client_addr.sin_port));
                }
            } else {
                handle_read(epfd, events[i].data.fd);
            }
        }
    }

    close(epfd);
    close(listenfd);
    return 0;
}
```

#### epoll 最佳实践

**1. FD 管理技巧：**

```c
// 添加 FD
if (epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &ev) == -1) {
    if (errno == EEXIST) {
        // FD 已存在，改用 EPOLL_CTL_MOD
        if (epoll_ctl(epfd, EPOLL_CTL_MOD, fd, &ev) == -1) {
            perror("epoll_ctl MOD");
            return -1;
        }
    } else {
        perror("epoll_ctl ADD");
        return -1;
    }
}

// 删除 FD
epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
```

**2. 监听可写事件（避免 CPU 空转）：**

```c
// 只有真正需要发送数据时才监听可写
if (send_buffer_size > 0) {
    ev.events = EPOLLIN | EPOLLOUT;  // 同时监听可读和可写
} else {
    ev.events = EPOLLIN;  // 只监听可读
}
```

**3. 处理异常情况：**

```c
struct epoll_event events[MAX_EVENTS];

while (1) {
    int nfds = epoll_wait(epfd, events, MAX_EVENTS, -1);

    for (int i = 0; i < nfds; i++) {
        int fd = events[i].data.fd;

        // 检查错误事件
        if (events[i].events & (EPOLLERR | EPOLLHUP)) {
            printf("Error or hangup on fd %d\n", fd);
            close(fd);
            epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
            continue;
        }

        // 正常处理
        if (events[i].events & EPOLLIN) {
            // 处理可读事件
        }
    }
}
```

**4. 设置合理的缓冲区大小：**

```c
#define MAX_EVENTS 1024  // 根据 CPU 核心和连接数调整

// 使用边缘队列避免内存不足
struct epoll_event events[MAX_EVENTS];
```

#### 性能测试对比

**测试场景：10万连接，1000个活跃**

- **select**：10万连接需要复制 10万个位图位 → 性能极差
- **poll**：每次需要复制 10万个 `pollfd` 结构 → 性能差
- **epoll**：只返回 1000个就绪 FD → 性能优异

**测试结果：**

| 方案 | 吞吐量 | 延迟 | CPU 占用 |
|------|--------|------|----------|
| select | ~5000 QPS | 200ms | 90% |
| poll | ~20000 QPS | 50ms | 60% |
| epoll(LT) | ~100000 QPS | 10ms | 20% |
| epoll(ET) | ~150000 QPS | 8ms | 15% |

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

---

## 相关笔记

- [[阻塞非阻塞IO与HTTP]] — ET 边缘触发模式下必须搭配非阻塞 I/O 循环读取
- [[二叉树概念]] — `epoll` 内核中使用红黑树组织和快速检索数十万 fd
- [[单链表C]] — `epoll` 内核就绪队列的双向就绪链表机制
- [[Linux IO]] — VFS 文件系统与文件描述符 fd 表的管理
- [[TCP、UDP与Socket编程]] — Reactor 高并发服务器设计模式
- [[八股文知识图谱]] — 嵌入式八股文知识脉络全景
