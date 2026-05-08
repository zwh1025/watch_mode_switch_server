#include <iostream>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <cstring>
#include <string>
#include <cstdlib>
#include <thread>
#include <chrono>
using namespace std;

int main()
{
    int sock=socket(AF_INET,SOCK_STREAM,0);
    struct sockaddr_in addr;
    addr.sin_family=AF_INET;
    addr.sin_port=htons(8888);
    addr.sin_addr.s_addr=INADDR_ANY;
    connect(sock,(struct sockaddr*)&addr,sizeof(addr));
    cout<<"连接服务端成功"<<endl;

    //初始化状态变量
    int battery=100;
    int signal=100;
    int activity=100;
    int round=0;

    //模拟各种场景
    string scenes[]={"正常佩戴","开始运动","剧烈运动","信号变差","电量告急"};

    while(true)
    {
        round++;
        cout<<"\n====第"<<round<<"轮上报====="<<endl;
        //根据轮次模拟不同场景变化
        if (round<=5)
        {
            //场景1：正常佩戴
            battery-=2;
            activity=15+rand()%15;  //15-30,低活动量
            signal=85+rand()%10;    //85-95,信号好
            cout<<"场景：正常佩戴"<<endl;
        }
        else if (round<=8)
        {
            //场景2：开始运动
            battery-=5; 
            activity=40+rand()%25;  //40-65，中等活动量
            signal=75+rand()%15;    //75-90
            cout<<"场景：开始运动"<<endl;
        }
        else if (round<=12)
        {
            //场景3：剧烈运动
            battery-=8;
            activity=70+rand()%20;
            signal=65+rand()%15;
            cout<<"场景：剧烈运动"<<endl;
        }
        else if (round<=15)
        {
            //场景4：进入信号差区域
            battery-=4;
            activity=30+rand()%20;
            signal=20+rand()%20;
            cout<<"场景：进入信号差区域"<<endl;
        }
        else if (round<=20)
        {
            //场景5：电量告急
            battery-=3;
            battery=10+rand()%10;   //10-20,低电量
            signal=50+rand()%20;
            activity=10+rand()%15;
            cout<<"场景：电量告急"<<endl;
        }
        else
        {
            //循环结束，重新开始
            cout<<"场景循环结束，重新开始..."<<endl;
            battery=100;
            signal=90;
            activity=20;
            round=0;
            continue;
        }

        // 保证数值在 0~100 范围内
        if (battery < 0) battery = 0;
        if (signal < 0) signal = 0;
        if (activity < 0) activity = 0;
        if (activity > 100) activity = 100;
        
        //拼接成上报格式
        string report="REPORT:signal=" + to_string(signal) 
                      + ",battery=" + to_string(battery) 
                      + ",activity=" + to_string(activity);
        //发送
        send(sock,report.c_str(),report.length(),0);
        cout<<"已上报:"<<report<<endl;
        //接收回复
        char buffer[1024]={0};
    
        int n=read(sock,buffer,1024);
        if(n<=0)
        {
            cout<<"服务端断开连接"<<endl;
            break;
        }
        cout<<"服务端回复："<<buffer<<endl;
        
        // 模拟断联：第10轮时暂停30秒
        /*
        if (round == 10) 
        {
            cout << "模拟断联,暂停30秒..." << endl;
            this_thread::sleep_for(chrono::seconds(30));
        }
        */


        //每隔3秒上报一次，模拟真实设备的周期性上报
        this_thread::sleep_for(chrono::seconds(3));
    }
    close(sock);
    return 0;
}
