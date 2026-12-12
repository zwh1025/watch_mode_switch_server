# 完整复现手册

> 目标：从一台干净的电脑开始，完成 **服务端构建/运行 → 模拟器验证 → 固件构建 → 烧录 → 开发板观察 → 排错** 的完整流程。
>
> 重要：M3 固件已经通过 ARM GCC 编译，但**还没有在实物板卡上验证**。下面“预期现象”是代码设计目标，实际现象以你的板子为准；差异记录到 `docs/m3-report.md` 和 `docs/progress-journal.md`。

---

## 0. 你会复现出什么

分两条链路：

### A. 服务端 + 模拟器（不需要开发板）

```text
模拟器 → TCP → Linux C++ 服务端 → SQLite
                         ↑
                       CLI 命令
```

可以验证：

- 1000 条上报全部 ACK
- 数据写入 SQLite
- 低电量/高活动/弱信号切换模式
- 断线重连
- 离线命令补发
- 双设备策略隔离
- 非法帧/坏 CRC 不崩溃

### B. 开发板（M3）

```text
STM32F103ZET6 + FreeRTOS
  ├─ USART1 日志
  ├─ RGB LED
  ├─ 按键
  ├─ RA1 电位器 / ADC
  ├─ RTC
  ├─ FSMC TFT 表盘
  └─ IWDG 看门狗
```

M3 **还没有** DHT11、MPU6050、ESP8266。开发板暂时不会连服务端；服务端演示用模拟器。

---

## 1. 准备清单

### 1.1 硬件

| 物品 | 说明 |
|---|---|
| 野火 STM32F103-V2 霸道开发板 | MCU 为 STM32F103ZET6 |
| ST-Link | 下载/调试，SWD |
| USB 线 | 开发板供电 + ST-Link |
| USB-TTL 串口模块 | 3.3V 电平，CH340/CP2102 均可 |
| 杜邦线 | 串口 TX/RX/GND |
| CR1220 纽扣电池 | RTC 断电保持（可选） |
| 2.4 寸 TFT | 板载 CN6，FSMC-8080 |
| ESP8266-01S | M5 才会用到，M3 不需要 |

### 1.2 软件

Windows：

- Keil MDK 5（可选，推荐但非必须）
- ST-Link 驱动
- STM32CubeProgrammer（推荐，用于烧录 hex）
- 串口终端：PuTTY / Tera Term / VS Code Serial Monitor

WSL Ubuntu / Ubuntu：

- `git`
- `cmake` ≥ 3.21
- `g++` ≥ 9
- `sqlite3` 开发库
- `python3`
- `gcc-arm-none-eabi`（固件 GCC 构建）
- `make`

---

## 2. 获取代码

```bash
git clone https://github.com/zwh1025/watch_mode_switch_server.git
cd watch_mode_switch_server
git log --oneline -5
```

当前远端 `main` 应包含：

```text
b269b85 docs: record initial GitHub push
0938eb6 feat(firmware): add M3 FreeRTOS bring-up and career docs
0734c4e docs: clarify SQLite setup and build script usage
...
```

如果你在本地已有项目目录：

```bash
cd /mnt/d/code_study/embedded_learning/watch_project/stm32-health-watch
```

下文命令默认都在**项目根目录**执行。

---

## 3. 服务端：构建与运行

### 3.1 安装依赖（WSL Ubuntu）

```bash
sudo apt-get update
sudo apt-get install -y build-essential cmake libsqlite3-dev python3
```

检查：

```bash
cmake --version
g++ --version
python3 --version
```

#### 没有 sudo 权限时

把 `libsqlite3-dev` 解包到 `~/.local/sqlite3-dev`，`scripts/build_server.sh` 会自动探测：

```bash
cd /tmp
apt-get download libsqlite3-dev
mkdir -p ~/.local/sqlite3-dev
dpkg-deb -x /tmp/libsqlite3-dev*.deb ~/.local/sqlite3-dev
```

然后正常执行下面的构建命令。

### 3.2 构建 + 单元测试 + 集成测试

```bash
bash scripts/build_server.sh
```

预期最后看到：

```text
1/2 Test #1: watch_tests ........ Passed
2/2 Test #2: integration_cli .... Passed
100% tests passed
build ok: .../build
```

产物：

```text
build/server/watch_server
build/tools/simulator/watch_sim
build/server/watch_tests
```

### 3.3 一键演示（推荐先跑这个）

```bash
bash scripts/run_demo.sh
```

它会：

1. 重新构建服务端
2. 启动 `watch_server`（端口 8888）
3. 启动模拟器发送 1000 条上报
4. 关闭服务端

预期：

```text
WELCOME dev=watch001 mode=NORMAL interval=10s
done: sent=1000 acked=1000 failed=0
```

数据默认写入：

```text
build/demo.db
build/server-demo.log
build/server-demo.out
```

检查数据库：

```bash
python3 - <<'PY'
import sqlite3
c = sqlite3.connect('build/demo.db')
print('devices:', c.execute('select count(*) from devices').fetchone()[0])
print('reports:', c.execute('select count(*) from reports').fetchone()[0])
print('latest:', c.execute('select device_id,seq,battery,mode from reports order by id desc limit 1').fetchone())
PY
```

### 3.4 交互式服务端 + CLI

终端 A：

```bash
./build/server/watch_server --config server/config/server.ini
```

终端 B：

```bash
./build/tools/simulator/watch_sim \
  --host 127.0.0.1 \
  --port 8888 \
  --device watch001 \
  --count 1000 \
  --interval-ms 5
```

回到终端 A，在服务端进程的 stdin 输入：

```text
help
list
show watch001 10
mode watch001 CARE
auto watch001
stats
quit
```

预期：

- 模拟器打印 `WELCOME`、`CMD`、`mode changed`
- 服务端打印 `CLI mode`、`sent manual mode ...`
- `commands` 表从 `pending/sent` 变成 `acked`
- `quit` 后服务端打印 `watch_server stopped`

默认数据库：

```text
data/watch.db
```

默认日志：

```text
logs/server.log
```

### 3.5 其他验证脚本

```bash
# 低电量 / 高活动 / 弱信号 / 断线重连
bash scripts/test_scenarios.sh

# 两台设备独立模式
bash scripts/test_multi_device.sh

# 非法帧 / 错误 CRC / 握手与上报
bash scripts/test_smoke.sh

# 单元 + 集成测试
ctest --test-dir build --output-on-failure
```

如果端口冲突：

```bash
PORT=18888 bash scripts/run_demo.sh
PORT=18889 bash scripts/test_smoke.sh
PORT_BASE=18950 bash scripts/test_scenarios.sh
```

---

## 4. 固件：构建

固件有两套构建方式，任选其一。

### 4.1 方式 A：ARM GCC（推荐，可重复）

安装工具链：

```bash
sudo apt-get update
sudo apt-get install -y gcc-arm-none-eabi libnewlib-arm-none-eabi libnewlib-dev make
```

构建：

```bash
bash scripts/build_firmware.sh
```

预期：

```text
FLASH: 48788 B / 512 KB
RAM:   28512 B / 64 KB
text    data    bss     dec
47060   1724    26784   75568
```

产物：

```text
firmware/build/firmware.elf
firmware/build/firmware.hex   ← 烧录用这个
firmware/build/firmware.bin
firmware/build/firmware.map
```

清理重来：

```bash
make -C firmware clean
bash scripts/build_firmware.sh
```

### 4.2 方式 B：Keil MDK

1. 安装 Keil MDK 5
2. 安装 **STM32F1 Device Family Pack**
3. 打开：

```text
firmware/MDK-ARM/F103.uvprojx
```

4. 检查：
   - Device：`STM32F103ZE`
   - Target：`Target 1`
   - Compiler：工程按 **ARMCC 5.06** 配置
5. `Project → Build Target`（F7）
6. 产物默认：

```text
firmware/MDK-ARM/F103.hex
firmware/MDK-ARM/Listings/
```

> 如果 Keil 只安装了 ARMCLANG、没有 ARMCC 5：
> - 推荐直接用 4.1 的 GCC 构建 + STM32CubeProgrammer 烧录；
> - 或者把 FreeRTOS 端口从 `RVDS/ARM_CM3` 切换到 `GCC/ARM_CM3`，并调整 include path。
>
> 工程当前没有在真实 Keil 环境编译过，只做了 XML 和文件路径校验；GCC 构建已完整通过。

---

## 5. 烧录到开发板

### 5.1 接线：ST-Link SWD

| ST-Link | 开发板 |
|---|---|
| SWDIO | PA13 / SWDIO |
| SWCLK | PA14 / SWCLK |
| GND | GND |
| 3.3V | 3.3V（按板子说明，避免和 USB 供电冲突） |

开发板通过 USB 供电时，通常只需要 SWDIO/SWCLK/GND；是否接 3.3V 以你的板子/下载器说明为准。

### 5.2 Keil 烧录

1. `Options for Target`（魔术棒）
2. `Debug` 页 → 选择 **ST-Link Debugger**
3. `Settings`：
   - Port：SWD
   - Max Clock：4 MHz 或更低
4. `Flash Download`：
   - 勾选 `Reset and Run`
5. `Build`（F7）
6. `Download`（F8）
7. 按开发板复位键 `SW2`

### 5.3 STM32CubeProgrammer 烧录（GCC 产物）

GUI：

1. 连接 ST-Link，Port 选 SWD
2. `Open file` 选择：

```text
firmware/build/firmware.hex
```

3. Address 填 `0x08000000`
4. `Download`
5. `Verify`
6. 复位开发板

CLI 示例：

```bash
STM32_Programmer_CLI \
  -c port=SWD \
  -w firmware/build/firmware.hex 0x08000000 \
  -v -rst
```

> `STM32_Programmer_CLI` 的实际路径取决于安装位置；Windows 下通常在
> `C:\Program Files\STMicroelectronics\STM32Cube\STM32CubeProgrammer\bin`。

### 5.4 ST-Link Utility

1. `Target → Connect`
2. `File → Open` 选择 hex
3. `Target → Program & Verify`
4. 复位

### 5.5 烧录失败排查

- 找不到目标：检查 SWDIO/SWCLK/GND、开发板供电
- 连接不稳定：降低 SWD 时钟到 1-4 MHz
- 芯片被读保护：用 CubeProgrammer 解除保护
- BOOT0 不对：默认应为用户 Flash 启动（BOOT0=0）
- 复位后不运行：确认 `Reset and Run` 或手动按 SW2

---

## 6. 串口观察

### 6.1 接线

开发板 USART1：

| 开发板 | USB-TTL |
|---|---|
| PA9（USART1_TX） | RXD |
| PA10（USART1_RX） | TXD |
| GND | GND |

注意：

- 适配器 TX 接板子 RX，适配器 RX 接板子 TX
- 如果开发板已经 USB 供电，不要再把 USB-TTL 的 3.3V 接到板子 3.3V，避免倒灌
- 共地必须接

### 6.2 串口参数

```text
115200
8 data bits
1 stop bit
no parity
no flow control
```

### 6.3 打开串口

Windows：

- PuTTY：Serial，COMx，115200
- Tera Term：Setup → Serial port
- VS Code：Serial Monitor 扩展

WSL 下可以用 `screen` / `minicom`，但需要先做 USB 设备映射；初学建议直接用 Windows 串口工具。

---

## 7. 开发板操作与预期现象

### 7.1 上电/复位

按 `SW2` 复位。

预期串口：

```text
[I] STM32 health watch fw=0.3.0
[I] device=watch001
[I] LCD init done
[I] tasks created, starting scheduler
[I] sensor adc=... hr=... bat=87 rtc=...
```

可能出现：

```text
[W] RTC LSE failed, using LSI fallback
```

表示 LSE 没起振，已回退 LSI；时间仍会走，但精度较低。

或：

```text
[W] RTC init failed, time will be unavailable
```

表示 LSE/LSI 都失败，检查晶振/备份域。

### 7.2 LED

- 绿色 LED 每秒闪烁一次（亮约 100ms）
- 红色只在看门狗检测到任务心跳异常时亮
- 如果 LED 常亮/不亮，检查 PB5/PB0/PB1，LED 为低电平点亮

### 7.3 TFT 表盘

预期显示：

```text
STM32 HEALTH WATCH
M3 BRING-UP
TIME 08:00:00
DATE 2026-01-01
HR   76 bpm
ADC  2048
BAT  87%
KEY  -
FW   0.3.0
MODE NORMAL
UP   ... s
```

说明：

- 首次上电 RTC 默认是 2026-01-01 00:00:00 UTC，表盘按 UTC+8 显示为 08:00:00
- 如果 RTC 失败，TIME 显示 `--:--:--`
- 旋转 RA1，ADC/HR 变化
- 按按键，KEY 显示 `K1` / `K2` / `K1+K2`

### 7.4 按键

按住/松开：

| 操作 | 串口 | 表盘 |
|---|---|---|
| 按 PA0 | `key changed mask=0x01` | KEY K1 |
| 按 PC13 | `key changed mask=0x02` | KEY K2 |
| 同时按 | `key changed mask=0x03` | KEY K1+K2 |
| 松开 | `key changed mask=0x00` | KEY - |

如果按下/松开逻辑相反，见第 9 节“按键反了”。

### 7.5 ADC / 电位器

- 旋转 RA1
- 串口每 10 秒打印一次：

```text
[I] sensor adc=xxxx hr=xx bat=87 rtc=...
```

- 表盘 `ADC`、`HR` 应变化
- 映射：ADC 0..4095 → HR 60..120

### 7.6 RTC

- 串口 `rtc=` 每秒增加
- 表盘 TIME 每秒更新
- 断电再上电：
  - 有 CR1220 且 LSE 正常：时间继续
  - 没有 CR1220：备份域掉电，重新从 2026-01-01 开始
- 如果时间不走，检查 LSE 晶振、CR1220、`BKP` 备份域

### 7.7 看门狗测试

目的：确认任务卡死后 IWDG 能复位。

方法（临时改代码，测试后恢复）：

1. 打开 `firmware/Tasks/task_sensor.c`
2. 在 `app_heartbeat_mark(APP_HB_SENSOR);` 后面临时加：

```c
for (;;) {
    volatile uint32_t spin = 0U;
    (void)spin;
}
```

3. 重新构建、烧录
4. 观察串口：
   - 约 3 秒后：`[E] watchdog: task heartbeat stale`
   - 约 5 秒后：MCU 复位，重新打印启动日志
5. 删除临时循环，重新构建/烧录

> 用调试器直接暂停内核不一定可靠，因为调试器可能冻结 IWDG；用上面的代码方式更确定。

### 7.8 长稳测试

- 保持上电运行 2 小时
- 观察：
  - 不重启
  - 串口持续输出
  - TFT 时间/ADC 正常刷新
  - 绿色 LED 持续闪烁
- 记录到 `docs/m3-report.md`

---

## 8. M3 的边界：不要期待开发板连服务端

M3 固件还没有：

- DHT11
- MPU6050
- ESP8266 / WiFi / TCP
- 协议上报

所以：

- 服务端演示用 `watch_sim` 模拟器
- 开发板只做本地采集 + 表盘 + 看门狗
- 真正的端到端联调在 **M5**

---

## 9. 常见问题排查

### 9.1 服务端

| 现象 | 原因 | 处理 |
|---|---|---|
| `Could NOT find SQLite3` | 没装 libsqlite3-dev | `sudo apt install libsqlite3-dev`，或用本地解包前缀 |
| `cmake: command not found` | 没装 CMake | `sudo apt install cmake` |
| `integration_cli` 失败 | Python/SQLite/端口问题 | 看 CTest 输出；换端口；确认 `python3` |
| 端口被占用 | 8888 被占用 | `PORT=18888 bash scripts/run_demo.sh` |
| CLI 无响应 | 服务端没启动/已退出 | 看 `build/server-demo.out` 或 `logs/server.log` |
| 数据没入库 | DB 路径不对 | 确认从项目根目录启动，或看 `server.ini` 的 `db_path` |

### 9.2 固件构建

| 现象 | 原因 | 处理 |
|---|---|---|
| `arm-none-eabi-gcc: not found` | 没装工具链 | `sudo apt install gcc-arm-none-eabi` |
| `stdio.h: No such file` | 缺 newlib 头 | 安装 `libnewlib-dev`，或用脚本的本地前缀 |
| `undefined reference to _init` | 启动文件缺 `_init` | 当前工程已提供；确认使用仓库内启动文件 |
| Keil 打不开/缺 Device | 没装 STM32F1 Pack | Keil Pack Installer 安装 |
| Keil 编译失败 | 只有 ARMCLANG | 用 GCC 构建 + CubeProgrammer，或切换 FreeRTOS 端口 |

### 9.3 烧录 / 串口

| 现象 | 原因 | 处理 |
|---|---|---|
| ST-Link 找不到目标 | 接线/供电/驱动 | 检查 SWDIO/SWCLK/GND，降低时钟 |
| 烧录后无反应 | 没复位/BOOT0 | 按 SW2；确认 BOOT0=0 |
| 串口无输出 | TX/RX 反/波特率/地线 | 交换 TX/RX；115200；共地 |
| 串口乱码 | 时钟不对 | 确认 HSE 8MHz、72MHz |
| 串口只输出一次就停 | 看门狗/任务卡死 | 看红 LED；检查任务心跳 |

### 9.4 TFT

| 现象 | 处理 |
|---|---|
| 白屏/黑屏 | 先查背光 PA1；再查 `BSP_LCD_RS_OFFSET`（当前 `1<<23`），尝试 `1<<24`；确认 ILI9341；加大 FSMC 时序 |
| 花屏 | 降低 FSMC 时钟/加大 DataSetupTime；检查数据线 |
| 方向不对 | 修改 `bsp_lcd.c` 的 `madctl`（当前 `0x48`） |
| 颜色不对 | 检查 `pixel_format=0x55` 和 BGR 位 |

详细步骤见 `firmware/docs/bringup.md`。

### 9.5 按键反了

当前代码假设按下为高电平。如果实测相反：

1. `firmware/BSP/bsp_key.c`
2. `GPIO_Mode_IPD` → `GPIO_Mode_IPU`
3. `bsp_key_read_raw()` 中 `Bit_SET` → `Bit_RESET`
4. 重新构建/烧录

### 9.6 RTC 不走

- 检查 CR1220 是否安装/有电
- 检查 LSE 晶振和负载电容
- 串口是否出现 `RTC LSE failed, using LSI fallback`
- 备份域寄存器是否被复位

---

## 10. 修改后如何回归

### 服务端

```bash
bash scripts/build_server.sh
bash scripts/run_demo.sh
bash scripts/test_scenarios.sh
bash scripts/test_smoke.sh
```

### 固件

```bash
bash scripts/build_firmware.sh
# 烧录 firmware/build/firmware.hex
# 按第 7 节重新观察
```

### 记录

每次实物验证后更新：

- `docs/m3-report.md`：现象、问题、修正
- `docs/progress-journal.md`：当天做了什么、怎么定位

### 提交/推送

```bash
git add -A
git commit -m "fix(firmware): ..."
git push
```

如果 push 失败，检查本机代理；当前机器曾使用 `127.0.0.1:12450` 推送成功。

---

## 11. 验收清单

复制到 `docs/m3-report.md` 或 `docs/progress-journal.md` 填写：

| 项目 | 预期 | 实际 | 通过 |
|---|---|---|---|
| 服务端构建 | 2 个测试全通过 | | |
| 1000 条上报 | sent=1000 acked=1000 | | |
| SQLite | reports=1000 | | |
| CLI mode | 在线/离线命令都能 acked | | |
| 固件 GCC 构建 | 无警告，生成 hex | | |
| Keil 构建 | 0 errors，生成 F103.hex | | |
| 烧录 | CubeProgrammer/Keil 成功 | | |
| 串口 | 115200 启动日志 | | |
| LED | 绿色每秒闪 | | |
| TFT | 表盘正常 | | |
| 按键 | K1/K2/K1+K2 | | |
| ADC | 旋转 RA1 变化 | | |
| RTC | 时间递增/断电保持 | | |
| 看门狗 | 任务卡死约 5s 复位 | | |
| 长稳 | 2 小时不复位 | | |

---

## 12. 快速命令卡

```bash
# 服务端
bash scripts/build_server.sh
bash scripts/run_demo.sh
./build/server/watch_server --config server/config/server.ini
./build/tools/simulator/watch_sim --host 127.0.0.1 --port 8888 --count 1000 --interval-ms 5
ctest --test-dir build --output-on-failure

# 固件
bash scripts/build_firmware.sh
make -C firmware clean

# 烧录（CubeProgrammer CLI）
STM32_Programmer_CLI -c port=SWD -w firmware/build/firmware.hex 0x08000000 -v -rst

# 串口
# 115200 8N1，PA9=TX，PA10=RX，GND
```

---

## 13. 关键文件

```text
server/config/server.ini              服务端配置
server/src/net/epoll_server.cpp       事件循环/会话/CLI
server/src/storage/sqlite_storage.cpp SQLite
server/tests/integration/test_cli.py  端到端测试
firmware/Core/FreeRTOSConfig.h        FreeRTOS 配置
firmware/App/app_main.c               固件初始化
firmware/Tasks/*.c                    任务
firmware/BSP/bsp_lcd.c                TFT/FSMC
firmware/BSP/bsp_uart.c               USART1
firmware/BSP/bsp_key.c                按键
firmware/BSP/bsp_rtc.c                RTC
firmware/docs/bringup.md              硬件 bring-up 细节
```
