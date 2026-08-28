

## 一、学习目标

- 理解 TCP 与 UDP 的核心区别。
- 掌握 TCP 服务端的 `socket`、`bind`、`listen`、`accept` 流程。
- 掌握 TCP 客户端的 `socket`、`connect` 流程。
- 理解监听 Socket 与已连接 Socket 的区别。

## 二、TCP 与 UDP 对比

| 对比项 | TCP | UDP |
|---|---|---|
| 连接方式 | 面向连接，通信前需要建立连接 | 无连接，直接发送数据报 |
| 可靠性 | 可靠传输，支持确认、重传和排序 | 不保证到达、不保证顺序 |
| 数据形式 | 字节流，没有消息边界 | 数据报，保留消息边界 |
| 传输速度 | 相对较慢，协议开销较大 | 相对较快，协议开销较小 |
| 通信方式 | 通常是一对一 | 支持一对一、一对多和多对多 |
| 常见场景 | 文件传输、网页、登录、数据库 | 实时音视频、广播、DNS、实时游戏 |

### 1. TCP 的特点

TCP 类似于打电话：先建立连接，双方确认通信状态，数据按顺序传输，丢失时自动重传，结束时关闭连接。

TCP 是**字节流协议**，一次 `send()` 不一定对应一次 `recv()`。例如发送端一次发送 `abcdef`，接收端可能第一次收到 `abc`，第二次收到 `def`。因此应用层需要自行设计消息边界，例如：

- 固定长度消息；
- 消息头携带消息长度；
- 使用特殊结束符。

### 2. UDP 的特点

UDP 类似于寄明信片：不需要提前建立连接，直接把一个数据报发送给目标地址。它速度快、延迟低，但需要应用层自行处理丢包、乱序和重复问题。

## 三、Socket 基础

在 Linux 中，Socket 通常用文件描述符表示，可以使用 `read`、`write` 或专用的 `send`、`recv` 收发数据。

常用地址结构如下：

```c
struct sockaddr_in {
    sa_family_t    sin_family;  // 地址族，例如 AF_INET
    in_port_t      sin_port;    // 端口号，使用网络字节序
    struct in_addr sin_addr;    // IPv4 地址
};
```

### 字节序相关函数

```c
htons(端口号);       // 主机字节序转网络字节序，处理 16 位数据
htonl(IP 地址);      // 主机字节序转网络字节序，处理 32 位数据
inet_pton(...);      // 将字符串 IP 地址转换为二进制地址
```

端口号通常必须使用 `htons()`，否则在不同字节序的机器上可能出现端口错误。

## 四、TCP 服务端流程

```text
socket 创建 Socket
    ↓
bind 绑定本地 IP 和端口
    ↓
listen 进入监听状态
    ↓
accept 接收客户端连接
    ↓
recv / send 与客户端通信
    ↓
close 关闭连接
```

### 1. `socket()`

创建 Socket：

```c
int fd = socket(AF_INET, SOCK_STREAM, 0);
```

- `AF_INET`：使用 IPv4；
- `SOCK_STREAM`：使用 TCP 字节流；
- 返回值：成功时返回文件描述符，失败时返回 `-1`。

### 2. `bind()`

将 Socket 绑定到本地 IP 地址和端口：

```c
bind(fd, (struct sockaddr *)&addr, sizeof(addr));
```

服务端常绑定 `0.0.0.0`，表示监听本机所有网卡地址。

### 3. `listen()`

让 Socket 进入监听状态：

```c
listen(fd, 5);
```

第二个参数表示连接等待队列的长度。调用 `listen()` 后，Socket 主要负责等待新连接。

### 4. `accept()`

接收一个客户端连接：

```c
int client_fd = accept(server_fd, NULL, NULL);
```

`accept()` 会返回新的文件描述符：

```text
server_fd：监听 Socket，只负责接收新连接
client_fd：已连接 Socket，负责和具体客户端通信
```

不能使用监听 Socket 直接进行普通的客户端数据收发。

### 5. `recv()`、`send()` 与 `close()`

```c
recv(client_fd, buffer, sizeof(buffer), 0); // 接收数据
send(client_fd, data, length, 0);           // 发送数据
close(client_fd);                           // 关闭客户端连接
close(server_fd);                           // 关闭监听 Socket
```

`recv()` 返回值含义：

- 大于 `0`：实际收到的字节数；
- 等于 `0`：对端已经关闭连接；
- 小于 `0`：发生错误。

## 五、TCP 客户端流程

```text
socket 创建 Socket
    ↓
connect 连接服务端
    ↓
send / recv 收发数据
    ↓
close 关闭连接
```

### `connect()`

客户端使用服务端 IP 和端口发起连接：

```c
connect(client_fd,
        (struct sockaddr *)&server_addr,
        sizeof(server_addr));
```

连接成功后，TCP 三次握手完成，客户端就可以使用 `send()` 和 `recv()` 通信。

## 六、TCP 服务端代码骨架

```c
#include <arpa/inet.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>

/**
 * 创建 TCP 服务端，接收一条消息并回复客户端。
 *
 * 返回值：成功返回 0，失败返回 -1。
 */
int run_tcp_server(void)
{
    // 创建 IPv4、TCP 类型的 Socket。
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("socket");
        return -1;
    }

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));

    // 配置服务端地址：IPv4、所有网卡、8080 端口。
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    server_addr.sin_port = htons(8080);

    // 将 Socket 绑定到本地地址和端口。
    if (bind(server_fd,
             (struct sockaddr *)&server_addr,
             sizeof(server_addr)) < 0) {
        perror("bind");
        close(server_fd);
        return -1;
    }

    // 进入监听状态，等待客户端连接。
    if (listen(server_fd, 5) < 0) {
        perror("listen");
        close(server_fd);
        return -1;
    }

    // 接收客户端连接；返回值是新的已连接 Socket。
    int client_fd = accept(server_fd, NULL, NULL);
    if (client_fd < 0) {
        perror("accept");
        close(server_fd);
        return -1;
    }

    char buffer[128] = {0};

    // 从客户端读取数据。
    ssize_t received = recv(client_fd, buffer, sizeof(buffer) - 1, 0);
    if (received > 0) {
        printf("收到客户端数据：%s\n", buffer);

        // 向客户端发送响应。
        const char *response = "收到你的消息";
        send(client_fd, response, strlen(response), 0);
    }

    // 先关闭连接 Socket，再关闭监听 Socket。
    close(client_fd);
    close(server_fd);
    return 0;
}
```

## 七、TCP 客户端代码骨架

```c
#include <arpa/inet.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>

/**
 * 连接 TCP 服务端，发送一条消息并接收回复。
 *
 * 返回值：成功返回 0，失败返回 -1。
 */
int run_tcp_client(void)
{
    // 创建 IPv4、TCP 类型的 Socket。
    int client_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (client_fd < 0) {
        perror("socket");
        return -1;
    }

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));

    // 配置服务端 IP 地址和端口。
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(8080);

    // 将字符串 IP 转换为二进制地址。
    if (inet_pton(AF_INET, "127.0.0.1", &server_addr.sin_addr) <= 0) {
        perror("inet_pton");
        close(client_fd);
        return -1;
    }

    // 主动连接服务端。
    if (connect(client_fd,
                (struct sockaddr *)&server_addr,
                sizeof(server_addr)) < 0) {
        perror("connect");
        close(client_fd);
        return -1;
    }

    // 向服务端发送数据。
    const char *message = "你好，服务器";
    send(client_fd, message, strlen(message), 0);

    char buffer[128] = {0};

    // 接收服务端回复。
    ssize_t received = recv(client_fd, buffer, sizeof(buffer) - 1, 0);
    if (received > 0) {
        printf("收到服务器回复：%s\n", buffer);
    }

    // 关闭客户端 Socket。
    close(client_fd);
    return 0;
}
```

## 八、常见易错点

1. `accept()` 返回的是新的客户端 Socket，不是原来的监听 Socket。
2. TCP 是字节流，不能假设一次 `send()` 对应一次 `recv()`。
3. `send()` 也可能只发送部分数据，大数据传输时需要循环发送。
4. 端口号要使用 `htons()`。
5. 字符串 IP 要使用 `inet_pton()` 转换。
6. 服务端通常需要循环调用 `accept()`，持续处理多个客户端。
7. 多客户端场景可以使用进程、线程或 `select`、`poll`、`epoll`。
8. 调用 `recv()` 时必须判断返回值，特别是返回 `0` 的对端关闭情况。

## 九、面试式总结

```text
TCP 服务端：socket → bind → listen → accept → recv/send → close
TCP 客户端：socket → connect → send/recv → close
```

最重要的一句话是：

> `listen()` 后的 Socket 负责监听连接，`accept()` 返回的 Socket 才负责和具体客户端传输数据。

## 十、自测题

1. TCP 和 UDP 的核心区别是什么？
2. 为什么 TCP 是字节流协议？如何解决消息边界问题？
3. `socket()`、`bind()`、`listen()`、`accept()` 分别做什么？
4. 为什么 `accept()` 要返回一个新的文件描述符？
5. 监听 Socket 和已连接 Socket 有什么区别？
6. `connect()` 在客户端流程中起什么作用？
7. `recv()` 返回 `0` 表示什么？
8. 为什么端口号要使用 `htons()`？
9. TCP 服务端如何支持多个客户端？
10. UDP 为什么速度快，但可靠性较低？
