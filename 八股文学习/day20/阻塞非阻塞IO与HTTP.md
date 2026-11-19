
---

## 一、阻塞与非阻塞 I/O

### 阻塞 I/O

调用 `read()` 时，如果暂时没有数据，线程会一直等待。

- 优点：代码简单
- 缺点：线程被占用；高并发时需要大量线程

### 非阻塞 I/O

将 fd 设置为 `O_NONBLOCK` 后，没有数据时立即返回，通常通过 `errno == EAGAIN` 或 `EWOULDBLOCK` 表示暂时无数据。

- 优点：线程不会被 I/O 卡住
- 缺点：不断轮询可能造成 CPU 空转
- 实际使用：通常与 `select`、`poll`、`epoll` 配合

> 阻塞：数据没来，我等着。非阻塞：数据没来，先返回。

## 二、I/O 多路复用

一个线程同时监视多个文件描述符，哪个 fd 就绪就处理哪个。

| 项目 | select | poll | epoll |
|---|---|---|---|
| fd 保存方式 | 位图 | 数组 | 内核事件表 |
| fd 数量限制 | 有，通常约 1024 | 无固定上限 | 无固定上限 |
| 是否遍历全部 fd | 是 | 是 | 否，只返回就绪 fd |
| 每次是否重新传集合 | 是 | 是 | 通常不需要 |
| 跨平台性 | 好 | 较好 | Linux 专用 |
| 大量连接性能 | 较低 | 较低 | 较高 |

`select` 和 `poll` 每次都遍历全部 fd，通常为 O(n)；`epoll` 直接返回就绪事件，更适合大量连接、少量活跃连接的场景。

### epoll 触发方式

- **LT（水平触发）**：只要还有数据，就会持续通知，编程简单。
- **ET（边缘触发）**：只在状态变化时通知；必须将 fd 设为非阻塞，并循环读取直到返回 `EAGAIN`，否则可能漏读。

常用接口：

```c
epoll_create1(0);
epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &event);
epoll_wait(epfd, events, maxevents, timeout);
```

## 三、HTTP 请求与响应

### 请求格式

```http
GET /index.html HTTP/1.1
Host: example.com
Connection: keep-alive
```

组成：请求行、请求头、空行、请求体（可选）。常见方法：`GET` 获取、`POST` 提交、`PUT` 整体更新、`DELETE` 删除、`PATCH` 部分更新。

### 响应格式

```http
HTTP/1.1 200 OK
Content-Type: text/html
Content-Length: 12

Hello World!
```

组成：状态行、响应头、空行、响应体。

## 四、HTTP 状态码

- **1xx**：信息，如 `100 Continue`
- **2xx**：成功：`200 OK`、`201 Created`、`204 No Content`
- **3xx**：重定向：`301` 永久、`302` 临时、`304` 使用缓存
- **4xx**：客户端错误：`400` 请求错误、`401` 未认证、`403` 无权限、`404` 不存在、`405` 方法不允许
- **5xx**：服务器错误：`500` 内部错误、`502` 网关错误、`503` 服务不可用

## 五、HTTP 长连接

### 短连接

每次请求都经历：建立 TCP → 请求/响应 → 关闭连接。重复握手，延迟和开销较大。

### 长连接

一条 TCP 连接上发送多个请求和响应：

```text
建立 TCP → 请求1/响应1 → 请求2/响应2 → ... → 关闭
```

HTTP/1.1 默认支持长连接，常见请求头为：

```http
Connection: keep-alive
```

主动关闭使用 `Connection: close`。长连接不代表永不关闭，服务器仍可设置超时时间和最大请求数。

## 六、典型服务器流程

```text
socket → bind → listen → epoll_create
→ 监听 listen fd → epoll_wait
→ accept 客户端 → 监听客户端 fd
→ 读取并解析 HTTP 请求 → 生成响应 → send
→ 长连接下继续等待后续请求
```

---

## 相关笔记

- [[TCP、UDP与Socket编程]] — 阻塞/非阻塞模式在套接字通信中的实现
- [[IO多路复用]] — 从同步非阻塞轮询到 I/O 多路复用 epoll 的架构演进
- [[TCP协议详解]] — HTTP 1.1 的 Keep-Alive 与 TCP 长连接交互
- [[Linux IO]] — 系统调用 `read`/`write` 与非阻塞 `EAGAIN`/`EWOULDBLOCK` 标志
- [[八股文知识图谱]] — 嵌入式八股文知识脉络全景
