#include <iostream>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h> 
#include <cstring>
#include <string>
#include <thread>//多线程
#include <arpa/inet.h>
#include <ctime>//时间
#include <fstream>//文件操作
#include <cerrno>   //errno变量
#include <csignal> //信号处理函数
using namespace std;

//全局变量，标记是否要退出
volatile bool running=true;

//信号处理函数
void handle_signal(int sig)
{
    cout<<"\n收到关闭信号,正在关闭服务端..."<<endl;
    running=false;
}
//配置结构体
struct Config
{
    int port=8888;
    int battery_low=20;
    int signal_weak=30;
    int activity_high=70;
};
//读取配置文件的函数
Config load_config(const string&filename)
{
    Config cfg;
    ifstream file(filename);
    if(!file.is_open())
    {
        cout<<"未找到配置文件，使用默认配置"<<endl;
        return cfg;
    }

    string line;
    while(getline(file,line))
    {
        //跳过注释和空行
        if(line.empty()||line[0]=='#')  continue;
        size_t pos=line.find('=');
        if(pos==string::npos)   continue;
        string key=line.substr(0,pos);
        int value=stoi(line.substr(pos+1));

        if(key=="PORT") cfg.port=value;
        else if (key == "BATTERY_LOW") cfg.battery_low = value;
        else if (key == "SIGNAL_WEAK") cfg.signal_weak = value;
        else if (key == "ACTIVITY_HIGH") cfg.activity_high = value;
    }
    file.close();
    cout<<"已加载配置文件："<<filename<<endl;
    return cfg;
}
// 全局日志文件
ofstream log_file("server.log", ios::app);

//加日志函数
void log(const char* ip,int port,const string& msg)
{
        time_t now=time(0);
        char* time_str=ctime(&now);
        time_str[strlen(time_str)-1]='\0';
        
        // 拼成完整日志行
        string log_line = "[" + string(time_str) + "]" 
                        + "[" + string(ip) + ":" + to_string(port) + "]" 
                        + msg;
        
        // 打印到终端
        cout << log_line << endl;
        
        // 写入日志文件
        if (log_file.is_open()) {
            log_file << log_line << endl;
            log_file.flush();  // 立即写入，防止丢失
        }
}
//处理客户端
void handle_client(int client_fd,struct sockaddr_in client_addr,Config cfg)
{
    char buffer[1024]={0};
    //设置接收超时：10秒
    struct timeval timeout;
    timeout.tv_sec=10;
    timeout.tv_usec=0;
    setsockopt(client_fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout));
    
    // 循环接收数据，直到客户端断开连接
    while (true)
    {
        memset(buffer, 0, sizeof(buffer));
        int len = read(client_fd, buffer, sizeof(buffer) - 1);
        
        // 客户端断开连接，退出循环
        if (len <= 0)
    {
        if (errno == EAGAIN || errno == EWOULDBLOCK) 
        {
            log(inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port), 
                "心跳超时(10秒无数据),客户端可能已离线");
        } else 
        {
            log(inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port), "客户端已断开连接");
        }
        break;
    }
        
        string cmd(buffer);
        log(inet_ntoa(client_addr.sin_addr),ntohs(client_addr.sin_port),"收到上报数据："+cmd);
        
        //解析上报数据
        string mode_name;
        string mode_reason;
        
        //判断是不是数据上报格式
        if(cmd.find("REPORT:") == 0)
        {
            //解析电量、信号、活动量
            int battery=0,signal=0,activity=0;
            //解析battery
            size_t pos=cmd.find("battery=");
            if(pos!=string::npos)
            {
                battery=stoi(cmd.substr(pos+8));
            }
            //解析signal
            pos=cmd.find("signal=");
            if(pos!=string::npos)
            {
                signal=stoi(cmd.substr(pos+7));
            }
            //解析activity
            pos=cmd.find("activity=");
            if(pos!=string::npos)
            {
                activity=stoi(cmd.substr(pos+9));
            }
            
            //根据数据自动判断模式
            if(battery<cfg.battery_low)
            {
                mode_name="关怀模式";
                mode_reason="电量不足("+to_string(battery)+"%)";
            }
            else if (signal < cfg.signal_weak) 
            {
                mode_name = "增强传输模式";
                mode_reason = "信号弱(" + to_string(signal) + ")";
            }
            else if (activity > cfg.activity_high)
            {
                mode_name = "增强传输模式";
                mode_reason = "活动量大(" + to_string(activity) + ")";
            } 
            else
            {
                mode_name = "最佳体验模式";
                mode_reason = "状态正常";
            }

            log(inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port), 
            "决策结果：切换到" + mode_name + "，原因：" + mode_reason);

            // 回复客户端
            string reply = "当前模式：" + mode_name + "（" + mode_reason + "）";
            send(client_fd, reply.c_str(), reply.length(), 0);
        }
        else
        {
            string reply = "格式错误，请使用 REPORT: 格式上报数据";
            send(client_fd, reply.c_str(), reply.length(), 0);
        }
    }

    close(client_fd);
}

int main()
{
    
    Config cfg = load_config("config.txt");
    //注册信号处理
    signal(SIGINT,handle_signal);   //ctrl+c
    signal(SIGTERM,handle_signal);  //kill 命令
    //1.创建socket
    int server_fd=socket(AF_INET,SOCK_STREAM,0);
    struct sockaddr_in addr;
    addr.sin_family=AF_INET;
    addr.sin_port=htons(cfg.port);
    addr.sin_addr.s_addr=INADDR_ANY;
    bind(server_fd,(struct sockaddr*)&addr,sizeof(addr));
    //2.监听
    listen(server_fd,5);
    
    //设置accept超时，1秒检查一次running状态
    struct timeval accept_timeout;
    accept_timeout.tv_sec=1;
    accept_timeout.tv_usec=0;
    setsockopt(server_fd,SOL_SOCKET,SO_RCVTIMEO,&accept_timeout,sizeof(accept_timeout));
    cout<<"服务端启动,端口:"<<cfg.port<<endl;
    //改成循环，不断接受新客户端
    while (running)
    {
        struct sockaddr_in client_addr;
        socklen_t addr_len=sizeof(client_addr);
        int client_fd=accept(server_fd,(struct sockaddr*)&client_addr,&addr_len);
        if(client_fd<0)
        {
            //超时或者被信号打断，继续检查running
            continue;
        }
        cout<<"新客户端连接成功"<<endl;
        //每次来一个客户端，就开一个新的线程去处理它
        thread t(handle_client,client_fd,client_addr,cfg);
        t.detach(); //让线程在后台独立运行
    }
    
    //清理工作
    cout<<"正在关闭日志文件..."<<endl;
    log_file.close();
    cout<<"服务端已安全关闭"<<endl;
    close(server_fd);
    return 0;
}