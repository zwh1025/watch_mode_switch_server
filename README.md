# STM32 Health Watch

基于 **STM32F103ZET6 + FreeRTOS** 的健康监测手表终端，以及 **Linux C++ epoll/TCP** 设备云服务端。

> 当前进度：**M0 仓库整理 + M1 服务端核心/模拟器**。
>
> 固件部分将在 M3 开始接入真实硬件。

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
   ACK / 模式下发 → 设备调整行为
```

V1 重点：

- 服务端：非阻塞 epoll、设备会话、心跳、重连、CRC16 文本协议、SQLite、策略引擎、CLI
- 终端：FreeRTOS 多任务、DHT11、MPU6050、ADC 模拟心率、TFT 表盘、ESP8266 TCP
- 工程化：设备模拟器、单元/集成测试、CMake、GitHub Actions、完整文档

## 当前已实现（M1）

- C++17 + CMake 工程
- 文本行协议编解码 + CRC16-CCITT
- 半包/粘包处理
- HELLO / WELCOME / RPT / ACK / HBT / EVT / ERR
- epoll 非阻塞 TCP 服务端
- 多设备会话、心跳超时、优雅退出
- 可配置策略引擎（NORMAL / CARE / BOOST）
- 设备模拟器，可发送 1000 条上报
- 协议/策略/缓冲单元测试

## 快速开始

环境：Ubuntu / WSL Ubuntu，CMake ≥ 3.16，GCC ≥ 9。

```bash
# 1. 构建并运行测试
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
ctest --test-dir build --output-on-failure

# 2. 启动服务端
./build/server/watch_server --port 8888

# 3. 另一个终端启动模拟器
./build/tools/simulator/watch_sim --host 127.0.0.1 --port 8888 --count 1000 --interval-ms 10
```

或者直接运行演示脚本：

```bash
bash scripts/run_demo.sh
```

服务端日志默认写入 `server.log`。

### M1 验证脚本

```bash
# 1000 条上报
bash scripts/run_demo.sh

# 低电量 / 高活动 / 弱信号 / 断线重连
bash scripts/test_scenarios.sh

# 两台设备独立模式，验证每设备策略隔离
bash scripts/test_multi_device.sh

# 非法帧 / 错误 CRC / 正常握手与上报
bash scripts/test_smoke.sh
```

## 目录结构

```text
.
├─ docs/
│  ├─ architecture.md
│  ├─ protocol.md
│  ├─ hardware.md
│  ├─ roadmap.md
│  └─ images/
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

## 通信协议

```text
HELLO|v=1|dev=watch001|fw=1.0.0|boot=AB12CD34|crc=1A2B

RPT|v=1|dev=watch001|boot=AB12CD34|seq=1024|ts=1760000000|bat=87|temp=264|humi=512|hr=76|steps=1234|act=42|rssi=-58|flags=2|crc=3C7D

ACK|seq=1024|mode=NORMAL|interval=10|sts=1760000001|crc=4D1A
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
| M2 | SQLite、策略、CLI、集成测试 | 待开始 |
| M3 | FreeRTOS + 外设 bring-up | 待开始 |
| M4 | DHT11 / MPU6050 / 表盘 | 待开始 |
| M5 | ESP8266 + 端到端 | 待开始 |
| M6 | 压测、文档、演示、发布 | 待开始 |

详见 [`docs/roadmap.md`](docs/roadmap.md)。

## 声明

本项目为学习与求职项目，**不是医疗器械**。心率、血氧等数据为模拟或演示数据，不用于诊断、治疗或任何健康决策。

## License

MIT，见 [`LICENSE`](LICENSE)。
