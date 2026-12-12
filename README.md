# STM32 Health Watch

基于 **STM32F103ZET6 + FreeRTOS** 的健康监测手表终端，以及 **Linux C++ epoll/TCP + SQLite** 设备云服务端。

> 当前进度：**M0 仓库 + M1 服务端 + M2 持久化/CLI + M3 固件 bring-up**。
>
> M3 固件已通过 ARM GCC 编译，硬件实物验证清单见 `firmware/docs/bringup.md`。

## 项目目标

构建一条完整、可演示、可讲清楚的端云闭环：

```text
DHT11 / MPU6050 / RA1 电位器 / RTC
        ↓
   TFT 手表表盘
        ↓
ESP8266 → TCP → Linux C++ 服务端
        ↓
协议解析 → CRC 校验 → SQLite → 策略引擎
        ↓
   ACK / CMD → 设备调整行为
```

V1 重点：

- 服务端：非阻塞 epoll、设备会话、心跳、重连、CRC16 文本协议、SQLite、策略引擎、CLI
- 终端：FreeRTOS 多任务、DHT11、MPU6050、ADC 模拟心率、TFT 表盘、ESP8266 TCP
- 工程化：严格配置校验、SQLite 迁移、命令 ID/ACK、设备模拟器、单元/集成测试、CI、完整文档

## 当前已实现（M3）

- C++17 + CMake 工程，`-Wall -Wextra -Wpedantic -Werror`
- 文本行协议编解码 + CRC16-CCITT
- 半包/粘包处理
- `HELLO / WELCOME / RPT / ACK / HBT / EVT / CMD / ERR`
- `epoll` 非阻塞 TCP 服务端
- 多设备会话、每设备独立策略、心跳超时、优雅退出
- 严格 INI 配置：未知段/键、重复键、越界值、交叉阈值全部拒绝
- SQLite WAL 持久化：设备、上报、命令三表，唯一索引去重
- 命令 ID 与 `cmd_id` 回执：命令状态 `pending → sent → acked`
- 离线命令队列：设备重连后自动下发未确认命令
- CLI：`list` / `show` / `mode` / `auto` / `stats` / `quit`
- 设备模拟器，可发送 1000 条上报、断线重连、多设备
- 单元测试 + 真实进程级 CLI/SQLite 集成测试
- GitHub Actions：普通构建 + ASan/UBSan
- 固件：FreeRTOS + USART/LED/KEY/ADC/RTC/FSMC-TFT/IWDG 骨架
- 固件 GCC Makefile + Keil MDK 工程

## 快速开始

> 第一次接触项目，先看完整复现手册：**[`docs/reproduction-guide.md`](docs/reproduction-guide.md)**。
>
> 里面包含服务端构建、模拟器、Keil/GCC 固件构建、烧录、串口接线、开发板操作和排错。

环境：Ubuntu / WSL Ubuntu，CMake ≥ 3.21，GCC ≥ 9，SQLite3 开发库。

```bash
sudo apt-get update
sudo apt-get install -y libsqlite3-dev

# 1. 构建并运行测试（自动探测本地 SQLite 开发前缀）
bash scripts/build_server.sh

# 2. 启动服务端
./build/server/watch_server --config server/config/server.ini

# 3. 另一个终端启动模拟器
./build/tools/simulator/watch_sim --host 127.0.0.1 --port 8888 --count 1000 --interval-ms 10
```

如果系统已经有 SQLite 开发库，也可以直接：

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
ctest --test-dir build --output-on-failure
```

如果没有 sudo 权限，可将 `libsqlite3-dev` 解包到 `~/.local/sqlite3-dev`，`scripts/build_server.sh` 会自动探测该前缀。

也可以直接运行演示脚本（会自动构建）：

```bash
bash scripts/run_demo.sh
```

服务端默认使用：

- 配置：`server/config/server.ini`
- 数据库：`./data/watch.db`
- 日志：`./logs/server.log`

### CLI

服务端启动后，在 stdin 输入：

```text
help
list
show watch001 20
mode watch001 CARE
auto watch001
stats
quit
```

在线设备立即收到 `CMD`；离线设备会写入命令队列，重连后补发。命令通过设备回传的 `cmd_id` 标记为 `acked`。

### 验证脚本

```bash
# 1000 条上报
bash scripts/run_demo.sh

# 低电量 / 高活动 / 弱信号 / 断线重连
bash scripts/test_scenarios.sh

# 两台设备独立模式
bash scripts/test_multi_device.sh

# 非法帧 / 错误 CRC / 握手与上报
bash scripts/test_smoke.sh

# 单元测试 + CLI/SQLite 集成测试
ctest --test-dir build --output-on-failure
```

### 固件构建

```bash
# 需要 arm-none-eabi-gcc
bash scripts/build_firmware.sh
```

产物：

```text
firmware/build/firmware.elf
firmware/build/firmware.hex
firmware/build/firmware.bin
```

当前 GCC 资源占用约：

```text
FLASH: 48 KB / 512 KB
RAM:   28 KB / 64 KB
```

Keil 工程：`firmware/MDK-ARM/F103.uvprojx`。

实物验证步骤：`firmware/docs/bringup.md`。

## 目录结构

```text
.
├─ docs/                     # 架构、协议、硬件、数据库、CLI、路线图
├─ firmware/                 # M3 开始填充
├─ server/
│  ├─ include/watch/
│  ├─ src/
│  ├─ tests/
│  └─ config/
├─ tools/simulator/
├─ scripts/
└─ .github/workflows/
```

文档索引见 [`docs/README.md`](docs/README.md)。

## 通信协议

```text
HELLO|v=1|dev=watch001|fw=1.0.0|boot=AB12CD34|crc=1A2B

RPT|v=1|dev=watch001|boot=AB12CD34|seq=1024|ts=1760000000|bat=87|temp=264|humi=512|hr=76|steps=1234|act=42|rssi=-58|flags=2|cmd_id=7|crc=3C7D

ACK|seq=1024|mode=NORMAL|interval=10|sts=1760000001|crc=4D1A

CMD|id=7|mode=CARE|interval=60|reason=manual|crc=8A11
```

详细字段、校验规则和错误码见 [`docs/protocol.md`](docs/protocol.md)。

## 硬件基线

- MCU：STM32F103ZET6，512KB Flash / 64KB SRAM
- 开发板：野火 STM32F103-V2 霸道开发板
- 屏幕：2.4 寸 TFTLCD，FSMC-8080
- WiFi：ESP8266-01S，UART3
- 传感器：DHT11、MPU6050、RA1 可调电阻
- 按键：PA0、PC13；触摸键 PA1（可选）

完整引脚表见 [`docs/hardware.md`](docs/hardware.md)。

## 路线图

| 阶段 | 内容 | 状态 |
|---|---|---|
| M0 | 仓库整理、文档、工程骨架 | ✅ |
| M1 | 服务端核心、协议、模拟器 | ✅ |
| M2 | SQLite、策略、CLI、集成测试 | ✅ |
| M3 | FreeRTOS + 外设 bring-up | 🟡 代码/构建完成，硬件待验证 |
| M4 | DHT11 / MPU6050 / 表盘 | 待开始 |
| M5 | ESP8266 + 端到端 | 待开始 |
| M6 | 压测、文档、演示、发布 | 待开始 |

详见 [`docs/roadmap.md`](docs/roadmap.md)。

## 学习与面试资料

- [`docs/learning-guide.md`](docs/learning-guide.md)：按里程碑学习路线、实验和检查点
- [`docs/interview-guide.md`](docs/interview-guide.md)：简历 bullets、STAR、深挖问答
- [`docs/progress-journal.md`](docs/progress-journal.md)：每完成一步补充的进度日志
- [`docs/m3-report.md`](docs/m3-report.md)：M3 构建结果和实物验证清单


## 声明

本项目为学习与求职项目，**不是医疗器械**。心率、血氧等数据为模拟或演示数据，不用于诊断、治疗或任何健康决策。

## License

MIT，见 [`LICENSE`](LICENSE)。
