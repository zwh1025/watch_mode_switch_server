#include <iostream>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <cstring>
using namespace std;

int main() {
    // 创建客户端
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(8888);
    addr.sin_addr.s_addr = INADDR_ANY;
    connect(sock, (struct sockaddr*)&addr, sizeof(addr));

    // 发送消息
    send(sock, "SWITCH_MODE:CARE", strlen("SWITCH_MODE:CARE"), 0);
    cout << "已发送：关怀模式指令" << endl;

    // 接收回复
    char buffer[1024] = {0};
    read(sock, buffer, 1024);
    cout << "服务端回复：" << buffer << endl;

    close(sock);
    return 0;
}