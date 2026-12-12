# 面试资料：STM32 健康手表端云系统

> 用途：简历项目描述、面试自我介绍、项目深挖问答、复盘记录。
>
> 原则：**只写真实做过并验证过的内容**。M3 固件目前只完成编译，硬件现象尚未验证；在实物验证前，不要对面试官说“已经跑通硬件”。

---

## 1. 30 秒项目介绍

> 我做了一个端云一体的健康监测手表项目。终端是 STM32F103ZET6 + FreeRTOS，负责 DHT11/MPU6050/ADC 采集、TFT 表盘显示和 ESP8266 上报；服务端是 Linux C++17，用 epoll 做非阻塞 TCP，自己实现 CRC16 文本协议、设备会话、心跳和断线重连，数据落 SQLite，支持远程下发 NORMAL/CARE/BOOST 三种模式。项目里还写了设备模拟器、单元测试和真实进程级集成测试，CI 里跑普通构建和 ASan/UBSan。

如果要更短：

> 一个以 Linux C++ 服务端为核心的 IoT 端云项目：STM32/FreeRTOS 采集 + epoll/SQLite 服务端 + 协议/模拟器/自动化测试。

---

## 2. 简历写法

### 2.1 中文版

**个人项目：基于 STM32 与 Linux C++ 的健康手表端云系统**

技术栈：Linux C++17、epoll、TCP、SQLite、CMake、GitHub Actions、STM32F103、FreeRTOS、ESP8266、DHT11、MPU6050、FSMC-TFTLCD

- 设计并实现非阻塞 epoll TCP 服务端，支持多设备长连接、心跳超时、优雅退出和 64KB 输出背压保护。
- 实现 CRC16 文本行协议与半包/粘包处理，支持 `HELLO/WELCOME/RPT/ACK/HBT/CMD`，服务端对非法帧返回结构化错误而不崩溃。
- 基于 SQLite WAL 实现设备、上报、命令三表持久化，使用 schema 版本迁移、预编译语句和 `(device, boot, seq)` 唯一索引去重。
- 实现命令 ID 与 `cmd_id` 回执，覆盖 `pending → sent → acked` 生命周期；设备离线时命令排队，重连后自动补发。
- 实现严格 INI 配置和 CLI 命令通道，CLI 线程通过 eventfd 把命令投递到 epoll 主循环，避免 SQLite 多线程访问。
- 终端基于 FreeRTOS 划分采集、按键、显示、网络、看门狗任务，完成 UART 环形缓冲、ADC/RTC、FSMC-TFT 表盘和任务心跳监控。
- 编写设备模拟器、单元测试和真实进程级 CLI/SQLite 集成测试，CI 覆盖普通构建与 ASan/UBSan。

### 2.2 英文版

**STM32 Health Watch with Linux C++ Cloud Backend**

- Built a non-blocking epoll TCP server for multi-device telemetry with heartbeat timeout, graceful shutdown and bounded output buffering.
- Implemented a CRC16 line protocol with robust handling of split/coalesced TCP frames and structured error responses.
- Persisted devices, reports and commands in SQLite WAL with schema versioning, prepared statements and `(device, boot, seq)` deduplication.
- Designed a command lifecycle (`pending → sent → acked`) with `cmd_id` acknowledgements and offline replay on reconnect.
- Added strict INI configuration and a CLI command channel using eventfd + condition variables, keeping SQLite access on the event-loop thread.
- Built FreeRTOS firmware tasks for sensing, keys, display, networking and watchdog supervision on STM32F103.

> 注意：英文版里如果写 “built firmware”，要在 M4/M5 实物验证后再强化；当前可以说 “implemented and compiled firmware bring-up”。

---

## 3. STAR 讲法

### Situation

我想做一个能体现 Linux C++ 网络编程能力、又不只是“CRUD demo”的项目。纯服务端缺少真实设备数据，纯嵌入式又偏离求职方向。

### Task

做一个端云闭环：

- 终端采集真实传感器数据并显示
- 通过 WiFi/TCP 上报
- 服务端解析、校验、存储、下发模式
- 有模拟器、测试和文档，能复现、能演示

### Action

1. 先冻结协议和范围，明确 V1 不做 LVGL/OTA/MQTT/TLS。
2. 先做服务端 + 模拟器，避免被硬件阻塞。
3. 服务端用 epoll 单 reactor，自己处理半包/粘包、CRC、心跳、离线。
4. SQLite WAL + 迁移 + 预编译语句 + 去重。
5. CLI 线程与事件循环通过 eventfd 通信，数据库只在事件循环线程访问。
6. 固件用 FreeRTOS 拆任务，做 UART 环形缓冲、ADC/RTC、FSMC-TFT、IWDG。
7. 用单元测试 + 真实进程级集成测试 + ASan + CI 保证质量。

### Result

- 服务端 1000 条上报全部 ACK 并入库
- 低电量/高活动/弱信号模式切换正常
- 双设备策略隔离
- 离线命令重连补发并收到 `acked`
- 固件通过 ARM GCC 构建，等待实物 bring-up
- 形成可继续迭代的 M0-M6 路线和文档

> 面试时不要把“Result”说成已经完成的硬件演示。可以明确说：“服务端和模拟器链路已完整验证，固件已完成编译，硬件 bring-up 正在进行。”

---

## 4. 架构白板

```text
STM32F103ZET6 + FreeRTOS
  ├─ SensorTask  DHT11 / MPU6050 / ADC / RTC
  ├─ KeyTask     PA0 / PC13
  ├─ DisplayTask FSMC-TFT
  ├─ LedTask
  └─ WatchdogTask + IWDG
        │ UART3 AT
        ▼
ESP8266 WiFi / TCP
        │ 文本行协议 + CRC16
        ▼
Linux C++ Server
  ├─ epoll reactor
  ├─ LineBuffer / Protocol
  ├─ Session + PolicyEngine
  ├─ SQLite WAL
  ├─ CLI queue (eventfd)
  └─ Logger
```

关键数据流：

```text
采集 → 本地表盘 → RPT → 校验 → ACK → SQLite
                         ↓
                    策略引擎 → CMD → 设备调整
```

---

## 5. 高频面试题与回答

### 5.1 为什么用 epoll，不用多线程阻塞 IO？

回答要点：

- 设备数量多、单连接数据量小，事件驱动更合适
- 单 reactor 避免 Session/DB 的并发锁
- 非阻塞 + 每连接缓冲区，能正确处理半包/粘包
- 通过 `timerfd`、`signalfd`、`eventfd` 把定时、信号、CLI 都汇入同一事件循环

追问：epoll 水平触发和边缘触发区别？

- LT：只要缓冲区有数据就持续通知，编程简单
- ET：只在状态变化时通知，必须一次读到 EAGAIN；更适合高吞吐
- 本项目用 LT，优先正确性和可维护性

### 5.2 怎么处理 TCP 粘包/半包？

回答：

- TCP 是字节流，不保证一次 `read` 对应一个业务帧
- 每连接维护 `LineBuffer`
- 按 `\n` 切帧，限制单帧 512 字节
- 一次 `recv` 可能产生 0/1/多个完整帧
- 超长帧丢弃并返回 `ERR FRAME_TOO_LONG`
- 用协议测试覆盖半包、粘包、超长帧、错误 CRC

### 5.3 CRC 怎么算？为什么不用 MD5？

回答：

- CRC16-CCITT，初值 `0xFFFF`，多项式 `0x1021`
- 目的是检测串口/WiFi 传输中的位错误，不是安全校验
- 计算量小，适合 MCU
- 安全场景需要 TLS/token，不在 V1 范围

### 5.4 SQLite 为什么用 WAL？怎么做迁移？

回答：

- WAL 允许读写并发，适合持续上报 + CLI 查询
- `synchronous=NORMAL` 在可靠性和性能之间折中
- `PRAGMA user_version` 管理 schema 版本
- 迁移放在 `BEGIN IMMEDIATE` 事务里，失败回滚
- 所有 SQL 预编译 + 绑定参数，避免注入和重复解析

追问：怎么去重？

- `reports(device_id, boot_id, seq)` 唯一索引
- `INSERT OR IGNORE`，用 `sqlite3_changes` 判断是否真的插入
- `boot_id` 解决设备重启后 `seq` 归零的问题

### 5.5 命令为什么要 ID？怎么保证不丢？

回答：

- `CMD` 带 `id`，设备在后续 `RPT/HBT` 中回传 `cmd_id`
- 服务端状态：`pending → sent → acked`
- 设备离线时命令留在 SQLite
- 重连 `HELLO` 后自动补发 `pending/sent` 命令
- 新命令会取消旧的 active 命令，避免旧指令覆盖新指令

追问：如果设备一直不回 `cmd_id`？

- 命令保持 `sent`
- 下次重连再次下发
- 后续可以加命令超时/最大重试次数（已知限制）

### 5.6 CLI 线程怎么和 epoll 线程通信？

回答：

- CLI 线程只读 stdin、解析命令、等待响应
- 命令放入 mutex 保护的队列，并写 eventfd 唤醒 epoll
- epoll 主循环取出命令，访问 SQLite/Session
- 执行结果通过 condition_variable 通知 CLI 线程
- 这样 SQLite 始终只在单线程访问，避免并发问题

追问：为什么不让 CLI 直接查数据库？

- SQLite 连接和事件循环绑定，减少锁和生命周期问题
- 命令执行顺序可控，便于审计和优雅退出

### 5.7 FreeRTOS 任务怎么划分？优先级怎么定？

回答：

- `watchdog` 最高：及时检查心跳
- `sensor`：1s 采集
- `key`：20ms 消抖
- `display`：200ms 局部刷新
- `led`：1s 心跳灯
- 任务间用 mutex 保护共享数据；心跳用 tick 时间戳

追问：栈怎么定？

- 先给保守值（192-512 words）
- 开 `configCHECK_FOR_STACK_OVERFLOW=2`
- 用 `uxTaskGetStackHighWaterMark` 观察余量
- 当前 RAM 约 28KB / 64KB，有调整空间

### 5.8 看门狗怎么设计？

回答：

- IWDG 5 秒
- 每个任务定期更新自己的心跳 tick
- WatchdogTask 每秒检查所有任务是否在 3 秒内更新
- 全部正常才喂狗
- 任一任务卡死，停止喂狗，5 秒后复位
- 用 `vApplicationStackOverflowHook` / `vApplicationMallocFailedHook` 记录异常

### 5.9 UART 为什么要环形缓冲？

回答：

- 中断里不能做复杂处理
- RX 中断只把字节放入环形缓冲，任务侧读取
- TX 用 TXE 中断逐字节发送，避免阻塞任务
- 缓冲满时丢弃并计数，保证系统不被慢串口拖死
- USART1 中断优先级 6，满足 FreeRTOS `configMAX_SYSCALL_INTERRUPT_PRIORITY` 约束

### 5.10 TFT/FSMC 怎么调？

回答：

- FSMC Bank1 NE4，16-bit SRAM 模式
- D0-D15、NOE/NWE/NE4/A23 按原理图配置
- RS 接 A23，命令/数据地址偏移 `1 << 23`
- ILI9341 初始化序列，240x320
- 先验证背光、清屏、单色填充，再验证字符
- 如果白屏，优先检查 RS 偏移、FSMC 时序、控制器型号
- 这部分目前是编译通过，实物验证待完成——面试时要如实说明

### 5.11 项目里怎么做测试？

回答：

- 协议/策略/配置/存储：C++ 单元测试
- CLI + SQLite + 模拟器：真实进程级 Python 集成测试
- 覆盖：1000 条上报、离线命令补发、`cmd_id` 回执、双设备隔离、断线重连、非法帧
- CI：普通构建 + ASan/UBSan + 固件 ARM GCC 构建
- 已知限制：固件还没有单元测试，硬件 bring-up 需要手工验证

### 5.12 这个项目最难的地方是什么？

可以选一个真实难点：

- 把 TCP 字节流、CRC、半包/粘包、ACK、去重、重连这些组合成稳定链路
- 让 CLI 线程和 epoll/DB 线程安全协作
- 让命令在离线/重连场景下不丢、不覆盖
- 固件的 UART 中断 + FreeRTOS 优先级约束
- 硬件 bring-up 的不确定性（LCD/RS/按键电平）

回答时讲“怎么定位、怎么验证”，不要只讲“用了什么”。

---

## 6. 面试官可能追问的坑

### “你这个服务端能支持多少连接？”

不要说大数字。可以回答：

- 当前是单 reactor，连接数受 `max_sessions` 和内存限制
- 每连接输入缓冲小、输出缓冲上限 64KB
- 没有做压测之前不承诺具体 QPS
- 下一步可以做 `--devices 100` 模拟压测并记录数据

### “为什么不用 muduo/Boost.Asio？”

- 项目目标是展示底层 socket/epoll/协议能力
- 依赖少，CI 简单
- 自己实现能讲清楚每个细节
- 生产环境会优先成熟网络库

### “为什么不用 MQTT？”

- V1 先做 TCP 直连，协议可控、调试简单
- MQTT 适合大规模设备，后续可作为 V2
- 当前重点是把 TCP 流处理、会话、存储、命令链路做扎实

### “数据是医疗数据吗？”

必须明确：

- 不是医疗器械
- 心率/血氧是模拟或演示数据
- 不用于诊断/治疗
- 项目定位是 IoT 端云系统，不是医疗算法

### “固件验证了吗？”

如实回答：

- 服务端 + 模拟器已完整验证
- 固件已通过 ARM GCC 编译和链接检查
- 实物 bring-up 正在进行，具体进度看 `docs/m3-report.md`
- 不要把“编译通过”说成“硬件跑通”

---

## 7. 面试前要补的数字

完成硬件后，把下面数据填进简历/面试资料：

- 服务端连续运行时长
- 模拟设备数量 / 上报条数 / 丢包率
- SQLite 写入条数 / 数据库大小
- 固件 Flash/RAM 占用
- 任务栈高水位
- 断线重连恢复时间
- 命令下发到 ACK 的延迟
- 看门狗复位测试结果
- TFT 刷新帧率/主观流畅度

---

## 8. 代码讲解路线

面试前按这个顺序熟悉代码：

1. `docs/protocol.md`：协议与命令生命周期
2. `server/src/net/epoll_server.cpp`：事件循环、Session、CLI、命令
3. `server/src/protocol/protocol.cpp`：LineBuffer、CRC、字段校验
4. `server/src/storage/sqlite_storage.cpp`：WAL、迁移、去重、命令状态
5. `server/src/cli.cpp`：CLI 线程与 eventfd
6. `server/tests/integration/test_cli.py`：端到端测试
7. `firmware/Core/FreeRTOSConfig.h`：任务/优先级/堆配置
8. `firmware/Tasks/*.c`：任务划分
9. `firmware/BSP/bsp_uart.c`：中断环形缓冲
10. `firmware/BSP/bsp_lcd.c`：FSMC/ILI9341

---

## 9. 反向提问

面试最后可以问：

- 团队目前 IoT 设备规模、协议是自研还是 MQTT？
- 服务端更关注吞吐、延迟还是稳定性？
- 新人前三个月主要交付什么？
- 代码 review / 测试 / 发布流程是怎样的？

这些问题能体现你在意工程化，而不是只会写 demo。
