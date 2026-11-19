### 📚 Linux 网络编程核心笔记

#### 1. Socket 基础 API 详解

Socket 是网络通信的基石。为了方便记忆，我们可以将其分为 **服务器端**（被动）、**客户端**（主动）和 **通用操作**。

**核心函数速查表：**

| 函数          | 角色   | 核心动作                    | 形象比喻               |
| :------------ | :----- | :-------------------------- | :--------------------- |
| **socket**    | 通用   | 创建套接字，返回文件描述符  | 安装电话机             |
| **bind**      | 服务端 | 绑定 IP 和端口              | 申请固定电话号码       |
| **listen**    | 服务端 | 设为被动监听，设置排队长度  | 开启呼叫等待功能       |
| **accept**    | 服务端 | 提取连接，**生成新 Socket** | 秘书接通电话并转交专线 |
| **connect**   | 客户端 | 发起握手，建立连接          | 拨打对方号码           |
| **send/recv** | 双方   | 数据收发                    | 说话/听话              |
| **shutdown**  | 双方   | 禁用读/写 (可单向)          | 捂住话筒 (只留耳朵听)  |
| **close**     | 双方   | 释放描述符，减引用计数      | 挂断电话，扔掉听筒     |

#### 2. 字节序：网络与主机的“语言翻译”

不同 CPU 架构（如 x86）存储多字节整数的顺序不同，而网络传输标准强制规定使用**大端字节序**。

*   **大端 (Big-Endian)**：高位字节存低地址（符合人类阅读，网络标准）。
*   **小端 (Little-Endian)**：低位字节存低地址（x86/Intel 常用）。

**转换函数速查表：**
*(需包含头文件 `<arpa/inet.h>`)*

| 函数名      | 含义                         | 典型应用场景               |
| :---------- | :--------------------------- | :------------------------- |
| **htons()** | Host to Network Short (16位) | **设置端口号**时使用。     |
| **htonl()** | Host to Network Long (32位)  | **设置IP地址**时使用。     |
| **ntohs()** | Network to Host Short (16位) | **读取**对方发来的端口号。 |
| **ntohl()** | Network to Host Long (32位)  | **读取**对方发来的IP地址。 |

**代码示例：**
```c
uint16_t port = 8080;
// 发送前：主机序 -> 网络序
uint16_t net_port = htons(port); 
```

---

#### 3. 结构体设计：为什么 `struct in_addr` 多此一举？

你可能会看到这样的定义：
```c
typedef uint32_t in_addr_t;
struct in_addr {
    in_addr_t s_addr; // 仅仅包了一个 32位整数
};
```
**设计原因：**
1.  **类型安全**：防止将普通的 `int` 误传给需要 IP 地址的函数，编译器能进行强类型检查。
2.  **历史兼容性**：在旧系统中，`struct in_addr` 通常是一个 `union`，允许既按 32 位整数访问，也能按 4 个字节数组访问（如提取 IP 的每一段）。
3.  **模块化**：配合 `sockaddr_in` 使用，结构更清晰。

---

#### 4. 实战解析：全双工通信模型

你提供的代码实现了一个经典的**“读写分离”**模型。

**代码逻辑分析：**
*   **双线程设计**：
    *   **读线程**：死循环 `recv`，负责从网络收数据打印到屏幕。
    *   **写线程**：死循环 `fgets`，负责从键盘读数据发送到网络。
*   **优势**：解决了单线程中 `scanf/fgets` 阻塞导致无法接收消息的问题，实现了**全双工**（同时收发）。

**关键疑问解答：为什么客户端不能 connect `0.0.0.0`？**

*   **服务端 bind(`0.0.0.0`)**：意思是“我监听本机**所有**网卡（IP）”，谁来我都接待。
*   **客户端 connect(`0.0.0.0`)**：意思是“我要连接**我自己**”。
    *   因为 `0.0.0.0` 在路由表中通常指代本机。客户端去连自己，而自己并没有开启监听，所以报错 `Connection refused`。
    *   **正确做法**：客户端必须填写服务端真实的 IP（如 `127.0.0.1` 或 `192.168.x.x`）。

---

#### 5. 进阶避坑：多线程传参的“地址陷阱”

这是多线程编程中最容易犯的错误。

**❌ 错误写法（传地址）：**
```c
int clientfd = 5;
// 传递局部变量的地址
pthread_create(&pid, NULL, func, (void *)&clientfd); 
```
*   **风险**：如果主线程继续运行并修改了 `clientfd` 的值（例如在循环中 accept 新连接），子线程拿到的地址里的值也会随之改变，导致处理错乱。

**✅ 正确写法（传值拷贝）：**
对于 `int` 类型，直接传递值的副本最安全。

```c
// 1. 创建线程：将 int 强转为指针类型 (传值)
pthread_create(&pid, NULL, func, (void *)(long)clientfd);

// 2. 线程函数：将指针强转回 int
void *func(void *arg) {
    int client_fd = (long)arg; // 还原数值
    // 使用 client_fd ...
}
```

---

#### 6. 修正后的完整代码示例

以下是修复了线程传参隐患，并优化了部分逻辑的代码。

**服务端 (`server.c`)**
```c
#include <sys/socket.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <unistd.h>

#define handle_error(cmd, result) \
    if (result < 0) { perror(cmd); exit(EXIT_FAILURE); }

// 读线程：从网络读 -> 打印屏幕
void *read_from_client(void *arg) {
    int client_fd = (long)arg; // ✅ 修正：直接还原值
    char *read_buff = malloc(1024);
    ssize_t cnt;
    
    while ((cnt = recv(client_fd, read_buff, 1024, 0)) > 0) {
        read_buff[cnt] = '\0'; // 确保字符串结束
        printf("Client: %s", read_buff);
    }
    
    printf("客户端断开连接\n");
    free(read_buff);
    close(client_fd); // 关闭连接
    return NULL;
}

// 写线程：从键盘读 -> 发网络
void *write_to_client(void *arg) {
    int client_fd = (long)arg; // ✅ 修正：直接还原值
    char *write_buff = malloc(1024);
    
    while (fgets(write_buff, 1024, stdin) != NULL) {
        send(client_fd, write_buff, strlen(write_buff), 0);
    }
    
    printf("控制台关闭请求\n");
    free(write_buff);
    shutdown(client_fd, SHUT_WR); // 关闭写端
    return NULL;
}

int main() {
    int sockfd, clientfd;
    struct sockaddr_in server_addr, client_addr;
    socklen_t client_addr_len = sizeof(client_addr);

    // 1. 创建套接字
    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    handle_error("socket", sockfd);

    // 2. 绑定地址
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = htonl(INADDR_ANY); // 监听所有网卡
    server_addr.sin_port = htons(6666);

    handle_error("bind", bind(sockfd, (struct sockaddr *)&server_addr, sizeof(server_addr)));

    // 3. 监听
    handle_error("listen", listen(sockfd, 128));
    printf("服务器启动，等待连接...\n");

    // 4. 接受连接
    clientfd = accept(sockfd, (struct sockaddr *)&client_addr, &client_addr_len);
    handle_error("accept", clientfd);
    
    printf("与客户端 %s:%d 建立连接\n", 
           inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));

    // 5. 创建线程 (✅ 修正：传递值的拷贝)
    pthread_t pid_read, pid_write;
    pthread_create(&pid_read, NULL, read_from_client, (void *)(long)clientfd);
    pthread_create(&pid_write, NULL, write_to_client, (void *)(long)clientfd);

    // 6. 等待线程结束
    pthread_join(pid_read, NULL);
    pthread_join(pid_write, NULL);

    close(sockfd);
    return 0;
}
```

**客户端 (`client.c`)**
```c
#include <sys/socket.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <unistd.h>

#define handle_error(cmd, result) \
    if (result < 0) { perror(cmd); exit(EXIT_FAILURE); }

void *read_from_server(void *arg) {
    int sockfd = (long)arg;
    char *buff = malloc(1024);
    ssize_t cnt;
    while ((cnt = recv(sockfd, buff, 1024, 0)) > 0) {
        buff[cnt] = '\0';
        printf("Server: %s", buff);
    }
    printf("服务器断开\n");
    free(buff);
    return NULL;
}

void *write_to_server(void *arg) {
    int sockfd = (long)arg;
    char *buff = malloc(1024);
    while (fgets(buff, 1024, stdin) != NULL) {
        send(sockfd, buff, strlen(buff), 0);
    }
    free(buff);
    shutdown(sockfd, SHUT_WR);
    return NULL;
}

int main() {
    int sockfd;
    struct sockaddr_in server_addr;

    // 1. 创建套接字
    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    handle_error("socket", sockfd);

    // 2. 配置服务器地址
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(6666);
    
    // ✅ 注意：这里必须是服务器的真实IP，不能是 0.0.0.0
    inet_pton(AF_INET, "127.0.0.1", &server_addr.sin_addr); 

    // 3. 连接服务器
    printf("正在连接服务器...\n");
    handle_error("connect", connect(sockfd, (struct sockaddr *)&server_addr, sizeof(server_addr)));
    printf("连接成功！\n");

    // 4. 创建线程
    pthread_t pid_read, pid_write;
    pthread_create(&pid_read, NULL, read_from_server, (void *)(long)sockfd);
    pthread_create(&pid_write, NULL, write_to_server, (void *)(long)sockfd);

    pthread_join(pid_read, NULL);
    pthread_join(pid_write, NULL);

    close(sockfd);
    return 0;
}
```

---

## 相关链接与知识图谱贯通

### 1. 网络协议与传输机制
- [[TCP-1]]：TCP 报文段首部格式、三次握手与四次挥手生命周期详解
- [[TCP-2]]：TCP 可靠传输、滑动窗口流量控制与拥塞控制算法
- [[TCP协议详解]]：八股核心——三次握手时序、2MSL TIME_WAIT 状态及 SYN Flood 攻击
- [[UDP协议详解]]：面向数据报、无连接、无粘包与 Connected UDP 机制

### 2. Linux 系统编程与高并发
- [[TCP、UDP与Socket编程]]：深入 Socket 编程 API 细节、TCP/UDP 通信模型对照
- [[IO多路复用]]：高并发突破——从多线程/多进程阻塞模型演进到 `select`/`poll`/`epoll`
- [[阻塞非阻塞IO与HTTP]]：五大 I/O 模型与应用层 HTTP 长短连接
- [[Linux IO]]：Linux 虚拟文件系统（VFS）抽象与一切皆文件（套接字作为 fd）
- [[Linux线程]]：`pthread` 多线程编程、互斥锁与并发处理

### 3. 底层机制与项目实战
- [[大小端]]：网络字节序（大端序）与主机序转换函数（`htons`/`htonl`/`ntohs`/`ntohl`）底层原理
- [[GStreamer+RTSP]]：车载流媒体推流——RTSP (TCP 8554) 控制会话与 RTP (UDP/TCP) 数据通道实战
- [[八股文知识图谱]]：计算机网络与高并发 I/O 全景网络