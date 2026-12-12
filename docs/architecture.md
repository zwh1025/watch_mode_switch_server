# 系统架构

## 1. 总体架构

```text
┌─────────────────────────────────────────────┐
│ STM32F103ZET6 + FreeRTOS                    │
│                                             │
│  SensorTask     KeyTask      DisplayTask    │
│  DHT11/MPU6050  PAGE/模式    TFT 表盘        │
│      │             │             ▲          │
│      └──────┬──────┴─────────────┘          │
│             ▼                               │
│        共享数据 / 队列 / 互斥锁               │
│             │                               │
│         NetTask                             │
│         ESP8266 AT 状态机                    │
└─────────────┬───────────────────────────────┘
              │ UART3 / AT
              ▼
       ┌──────────────┐
       │ ESP8266      │
       │ WiFi + TCP   │
       └──────┬───────┘
              │ TCP 文本协议
              ▼
┌─────────────────────────────────────────────┐
│ Linux C++ Server                            │
│                                             │
│  epoll Reactor                              │
│    ├─ listen fd                             │
│    ├─ session fds                           │
│    ├─ timerfd  (心跳超时)                    │
│    ├─ signalfd (优雅退出)                    │
│    └─ eventfd  (CLI/停止)                    │
│                                             │
│  Protocol Parser → Session Manager          │
│       → Policy Engine → SQLite              │
│       → Logger                              │
└─────────────────────────────────────────────┘
```

## 2. 服务端模块

```text
server/
├─ include/watch/
│  ├─ protocol.h      帧结构、编解码、解析
│  ├─ policy.h        模式决策
│  ├─ session.h       单连接状态
│  ├─ storage.h       SQLite 持久化接口
│  ├─ cli.h           CLI 命令队列与 shell
│  ├─ config.h        严格 INI 配置
│  ├─ logger.h        日志
│  └─ epoll_server.h  事件循环
├─ src/
│  ├─ protocol/       CRC16 + 协议实现
│  ├─ app/            策略引擎
│  ├─ net/            epoll + session
│  ├─ storage/        SQLite、事务、迁移
│  ├─ cli.cpp         CLI 解析与命令行线程
│  ├─ infra/          配置 + 日志
│  └─ main.cpp
└─ tests/             单元测试 + 进程级集成测试
```

### 2.1 事件循环

- 单线程 epoll reactor
- 监听 socket 非阻塞
- 每个连接独立输入/输出缓冲
- `timerfd` 每秒检查心跳超时
- `signalfd` 处理 SIGINT/SIGTERM
- `eventfd` 用于停止/唤醒；另一个 `eventfd` 用于 CLI 命令队列
- CLI 线程只负责读 stdin、解析命令、等待响应；所有数据库访问都在事件循环线程完成
- `MSG_NOSIGNAL` 避免 SIGPIPE
- 单连接输出缓冲上限 64KB，超过上限主动断开，防止慢客户端拖垮服务

### 2.2 协议处理

```text
recv bytes
  → LineBuffer（按 \n 切帧，限制 512 字节）
  → parse_frame（字段、重复字段、CRC）
  → typed parse（类型和范围校验）
  → dispatch（HELLO/RPT/HBT/EVT）
  → ACK/ERR
```

### 2.3 会话状态

```text
fd
peer ip/port
last_active_ms
input LineBuffer
output buffer
handshaked
device_id / boot_id
last_seq
mode / interval
last_report
error_count
```

### 2.4 错误策略

- 单帧解析失败：返回 `ERR`，不关闭连接
- 单连接连续错误超过 10 次：关闭连接
- 超过心跳超时：标记离线并关闭
- 发送失败：关闭连接
- 单帧 512 字节；单连接输入缓冲超限丢弃；输出缓冲超 64KB 主动断开
- SQLite 写入失败：返回 `ERR code=STORAGE_ERROR`，设备应重试/缓存

### 2.5 SQLite 存储

- WAL 模式，`synchronous=NORMAL`，`busy_timeout=5000`
- `PRAGMA user_version` 管理 schema 版本
- 迁移在 `BEGIN IMMEDIATE` 事务中执行，失败回滚
- 三张表：`devices`、`reports`、`commands`
- `(device_id, boot_id, seq)` 唯一索引，`INSERT OR IGNORE` 去重
- 全部使用预编译语句和绑定参数，不拼接 SQL
- 单线程事件循环独占数据库连接，CLI 不直接访问数据库

### 2.6 CLI 命令通道

```text
stdin
  → CliShell 线程解析
  → CliQueue（mutex + eventfd）
  → epoll 主循环 handle_cli
  → 执行命令（SQLite / Session）
  → complete_cli（condition_variable）
  → CLI 线程输出
```

命令：

- `list [limit]`
- `show <device_id> [limit]`
- `mode <device_id> <NORMAL|CARE|BOOST>`
- `auto <device_id>`
- `stats`
- `quit`

`mode`/`auto` 会创建带 ID 的命令记录；在线设备立即下发，离线设备排队到下一次 `HELLO`。

## 3. 固件模块（M3 起）

```text
firmware/
├─ Core/          启动、时钟、中断
├─ App/           配置、数据模型、协议、状态
├─ BSP/           LED/KEY/UART/I2C/ADC/RTC/LCD/DHT11/MPU6050/ESP8266
├─ Tasks/         Sensor/Key/Net/Display/Led/Watchdog
├─ Middlewares/   FreeRTOS
├─ Libraries/     StdPeriph
└─ MDK-ARM/       Keil 工程
```

### 3.1 任务

| 任务 | 优先级 | 周期 | 职责 |
|---|---:|---|---|
| NetTask | 4 | 100ms 状态机 | ESP8266、TCP、协议、重连 |
| SensorTask | 3 | 1s | DHT11、MPU6050、ADC |
| KeyTask | 2 | 50ms | 按键消抖、短按/长按 |
| DisplayTask | 1 | 200ms | TFT 局部刷新 |
| LedTask | 1 | 500ms | 状态灯 |
| WatchdogTask | 1 | 1s | 任务心跳、喂 IWDG |

### 3.2 网络状态机

```text
BOOT
 → WIFI_CONNECT
 → TCP_CONNECT
 → HELLO_SENT
 → ONLINE
 → (失败/超时) → RECONNECT
```

## 4. 关键设计取舍

| 取舍 | 决定 | 原因 |
|---|---|---|
| UI | 不用 LVGL | F103 + 时间成本；TFT 直接绘制足够 |
| 网络模型 | epoll 单 reactor | 连接数少但要求正确性和可解释性 |
| 协议 | 文本行 + CRC16 | 易调试，足够体现 TCP 流处理能力 |
| 存储 | SQLite WAL | 单机、零运维、支持 SQL 查询 |
| 服务端依赖 | 仅 SQLite3 + POSIX | 降低构建复杂度，突出基础能力 |
| 固件平台 | StdPeriph + Keil | 沿用野火模板，减少移植成本 |
| 医疗定位 | 健康监测演示 | 避免夸大医疗能力 |
