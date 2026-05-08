cmake_minimum_required(VERSION 3.10)
project(tcp_mode_switch_server)

# 设置C++标准
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 开启release模式
set(CMAKE_BUILD_TYPE Release)

# 查找线程库
find_package(Threads REQUIRED)

# 编译服务端
add_executable(server1 server1.cpp)
target_link_libraries(server1 PRIVATE Threads::Threads)

# 编译客户端
add_executable(client1 client1.cpp)