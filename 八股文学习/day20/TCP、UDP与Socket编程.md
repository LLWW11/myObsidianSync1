
---
## TCP vs UDP

| 对比项 | TCP | UDP |
|---|---|---|
| 连接方式 | 面向连接，需三次握手 | 无连接，直接发送 |
| 可靠性 | 可靠：确认、重传、排序 | 不保证到达，不保证顺序 |
| 数据形式 | 字节流，无消息边界 | 数据报，保留消息边界 |
| 速度 | 较慢，协议开销大 | 较快，开销小 |
| 通信方式 | 一对一 | 支持一对一、一对多、多对多 |
| 典型场景 | 文件传输、HTTP、数据库 | 实时音视频、DNS、广播 |

**TCP 字节流注意**：一次 `send()` 不一定等于一次 `recv()`，应用层需自行处理消息边界（固定长度 / 消息头带长度 / 结束符）。

---

## Socket 基础
### socket / bind / listen / accept 作用分别是什么？
（以服务端典型启动流程为例）
- **`socket()`**：**创建套接字**。向内核申请一个文件描述符（fd），指定协议族（IPv4/IPv6）和传输类型（SOCK_STREAM / SOCK_DGRAM）。
- **`bind()`**：**绑定地址和端口**。将套接字与本地 IP + 端口号绑定，只有绑定了端口，客户端才知道该访问哪里。
- **`listen()`**：**开启监听模式**。将主动套接字转为被动套接字，并告诉内核该 socket 接受连接的等待队列大小（backlog）。
- **`accept()`**：**阻塞等待并摘取连接**。从已完成三次握手的连接队列中取出第一个连接，并为之**创建一个新的已连接套接字**。


```c
struct sockaddr_in {
    sa_family_t  sin_family;  // AF_INET
    in_port_t    sin_port;    // 端口，网络字节序
    struct in_addr sin_addr;  // IPv4
};
```

```c
htons(port);       // 主机→网络，16位
htonl(addr);       // 主机→网络，32位
inet_pton(AF_INET, ip_str, &addr.sin_addr);  // 字符串IP→二进制
```

---

## TCP 服务端流程

`socket → bind → listen → accept → recv/send → close`
### socket / bind / listen / accept 作用分别是什么？
- **`socket()`**：**创建套接字**。向内核申请一个文件描述符，指定协议族（IPv4/IPv6）和传输类型
- **`bind()`**：**绑定地址和端口**。将套接字与本地 IP + 端口号绑定，只有绑定了端口，客户端才知道该访问哪里。
- **`listen()`**：**开启监听模式**。将主动套接字转为被动套接字，并告诉内核该 socket 接受连接的等待队列大小（backlog）。
- **`accept()`**：**阻塞等待并摘取连接**。从已完成三次握手的连接队列中取出第一个连接，并为之**创建一个新的已连接套接字**。

```c
// 1. 创建
int fd = socket(AF_INET, SOCK_STREAM, 0);

// 2. 绑定
struct sockaddr_in addr = {0};
addr.sin_family = AF_INET;
addr.sin_addr.s_addr = htonl(INADDR_ANY);  // 0.0.0.0
addr.sin_port = htons(8080);
bind(fd, (struct sockaddr *)&addr, sizeof(addr));

// 3. 监听
listen(fd, 5);  // 连接等待队列长度

// 4. 接受连接（阻塞）
int client_fd = accept(fd, NULL, NULL);
// client_fd = 已连接 Socket（用于通信）
// fd         = 监听 Socket（继续监听新连接）

// 5. 通信
ssize_t n = recv(client_fd, buf, sizeof(buf), 0);
// n > 0: 返回字节数；n == 0: 对端关闭；n < 0: 错误

// 6. 关闭
close(client_fd);
close(fd);
```

---

## TCP 客户端流程

`socket → connect → send/recv → close`

```c
int fd = socket(AF_INET, SOCK_STREAM, 0);

struct sockaddr_in addr = {0};
addr.sin_family = AF_INET;
addr.sin_port = htons(8080);
inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

connect(fd, (struct sockaddr *)&addr, sizeof(addr));  // 完成三次握手

send(fd, msg, strlen(msg), 0);
ssize_t n = recv(fd, buf, sizeof(buf), 0);
close(fd);
```

---

## 易错点

1. `accept()` 返回新的 client_fd，不能用监听 fd 直接通信
2. TCP 字节流：send/recv 边界不一致
3. `send()` 也可能只发部分数据，大数据需循环发送
4. 端口必须用 `htons()`
5. 字符串 IP 必须用 `inet_pton()` 转换
6. 多客户端：服务端需循环 `accept()`，配合线程/进程/select/poll/epoll
7. `recv()` 返回 `0` 表示对端主动关闭

---

## 自测

1. TCP vs UDP 核心区别？
2. TCP 字节流如何处理消息边界？
3. `socket` / `bind` / `listen` / `accept` 作用分别是什么？
4. 为什么 `accept()` 返回新的 fd？
5. 监听 Socket 与已连接 Socket 区别？
6. `connect()` 在客户端的作用？
7. `recv()` 返回 `0` 表示什么？
8. 为什么端口要 `htons()`？
9. 服务端如何支持多客户端？
10. UDP 为何快但不可靠？

---

## 相关笔记

- [[TCP协议详解]] — 面向连接的流式传输与可靠性保障底层原理
- [[阻塞非阻塞IO与HTTP]] — Socket 的阻塞与非阻塞读写模式及 HTTP 请求交互
- [[IO多路复用]] — 单线程使用 `select`/`poll`/`epoll` 监听多个 Socket 描述符
- [[Linux IO]] — 文件描述符 `fd` 与一切皆文件思想下的 Socket 句柄
- [[八股文知识图谱]] — 嵌入式八股文知识脉络全景
