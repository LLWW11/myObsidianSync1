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
    if (result < 0)               \
    {                             \
        perror(cmd);              \
        return -1;                \
    }

void *read_from_server(void *arg)
{
    char *read_buff = NULL;
    int client_fd = *(int *)arg;
    read_buff = malloc(sizeof(char) * 1024);
    ssize_t cnt = 0;
    if (!read_buff)
    {
        perror("malloc server read_buff");
        return NULL;
    }
    // 开始接受数据,有数据接受就一直挂起
    while ((cnt = recv(client_fd, read_buff, 1024, 0)))
        fputs(read_buff, stdout);
    printf("客户端n请求关闭\n");
    free(read_buff);
    return NULL;
}
void *write_to_server(void *arg)
{ // 控制台的信息发送
    char *write_buff = NULL;
    int client_fd = *(int *)arg;
    write_buff = malloc(sizeof(char) * 1024);
    ssize_t cnt = 0;
    if (!write_buff)
    {
        perror("malloc server write_buff");
        return NULL;
    }
    // 开始接受数据,有数据接受就一直挂起
    while (fgets(write_buff, 1024, stdin) != NULL)
    {
        send(client_fd, write_buff, 1024, 0);
    }
    printf("接受到控制台关闭请求，关闭链接\n");
    free(write_buff);
    shutdown(client_fd, SHUT_WR);
    return NULL;
}

int main(int argc, char *argv[])
{
    int sockfd = 0, clientfd = 0, tmp_res = 0;
    struct sockaddr_in server_addr, client_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    memset(&client_addr, 0, sizeof(client_addr));

    // 客户端地址
    client_addr.sin_family = AF_INET;
    // ip地址
    inet_pton(AF_INET, "192.168.18.100", &client_addr.sin_addr);
    // client_addr.sin_addr.s_addr = htonl(INADDR_LOCAL);
    client_addr.sin_port = htons(8888);

    // 服务端
    server_addr.sin_family = AF_INET;
    inet_pton(AF_INET, "127.0.0.1", &server_addr.sin_addr);
    // server_addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    server_addr.sin_port = htons(6666);

    // 客户端流程
    // 创建套接字
    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    handle_error("socket", sockfd);
    // 绑定
    tmp_res = bind(sockfd, (struct sockaddr *)&client_addr, sizeof(client_addr));
    // 链接
    tmp_res = connect(sockfd, (struct sockaddr *)&server_addr, sizeof(server_addr));
    printf("链接服务端%s %d建立连接\n", inet_ntoa(server_addr.sin_addr), ntohs(server_addr.sin_port));

    // 收消息子线程与发消息子线程
    pthread_t pid_read, pid_write;
    pthread_create(&pid_read, NULL, read_from_server, (void *)&sockfd);
    pthread_create(&pid_write, NULL, write_to_server, (void *)&sockfd);

    pthread_join(pid_read, NULL);
    pthread_join(pid_write, NULL);

    // close(clientfd);
    close(sockfd);
    return 0;
}