#include <iostream>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <cstring>
#include <string>
using namespace std;

int main()
{
    //1.创建socket
    int server_fd=socket(AF_INET,SOCK_STREAM,0);
    struct sockaddr_in addr;
    addr.sin_family=AF_INET;
    addr.sin_port=htons(8888);
    addr.sin_addr.s_addr=INADDR_ANY;
    bind(server_fd,(struct sockaddr*)&addr,sizeof(addr));

    //2.监听
    listen(server_fd,5);
    cout<<"服务端启动,端口8888"<<endl;
    
    //3.接受连接
    int client_fd=accept(server_fd,NULL,NULL);
    cout<<"客户端连接成功"<<endl;

    //4.接收指令
    char buffer[1024]={0};
    read(client_fd,buffer,1024);
    string cmd(buffer);
    cout<<"收到指令"<<cmd<<endl;

    //5.解析指令，切换模式
    string mode_name;   //存模式的中文名
    if(cmd=="SWITCH_MODE:CARE")
    {
        mode_name="关怀模式";
        cout<<"已切换到关怀模式"<<endl;
    }
    else if(cmd=="SWITCH_MODE:ENHANCE")
    {
        mode_name="增强传输模式";
        cout<<"已切换到增强传输模式"<<endl;
    }
    else if(cmd=="SWITCH_MODE:BEST")
    {
        mode_name="最佳体验模式";
        cout<<"已切换到最佳体验模式"<<endl;
    }
    else
    {
        mode_name="未知指令";
        cout<<"收到未知指令"<<endl;
    }

    //6.回复客户端
    string reply="模式切换成功，当前模式："+mode_name;
    send(client_fd,reply.c_str(),reply.length(),0);

    //7.关闭
    close(client_fd);

    return 0;
}