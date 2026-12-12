# Firmware (M3)

STM32F103ZET6 + StdPeriph + FreeRTOS 的手表固件。

> 当前状态：M3 代码与构建链已完成，**已通过 ARM GCC 编译，尚未在实物板卡上验证**。
> 硬件验证步骤见 [`docs/bringup.md`](docs/bringup.md)。

## 1. 已实现

- FreeRTOS 内核（V10.3.1，Cortex-M3 端口）
- USART1 调试串口，115200，TX/RX 环形缓冲 + 中断
- RGB LED（PB5/PB0/PB1，低电平点亮）
- 按键 PA0/PC13，软件消抖
- ADC1 PC1 / RA1 电位器，映射模拟心率
- RTC LSE，失败时回退 LSI，Unix 时间
- FSMC-8080 TFT + ILI9341 初始化
- 5x7 ASCII 字体，表盘绘制
- FreeRTOS 任务：
  - `watchdog`
  - `sensor`
  - `key`
  - `display`
  - `led`
- 任务心跳 + IWDG 看门狗
- 任务栈溢出/内存分配失败钩子
- 断言钩子
- GCC Makefile + Keil MDK 工程

## 2. 目录

```text
firmware/
├─ Core/            启动、中断、系统时钟、FreeRTOSConfig、syscalls
├─ App/             应用初始化、数据、日志、心跳、FreeRTOS hooks
├─ BSP/             UART/LED/KEY/ADC/RTC/LCD/延时/看门狗/字体
├─ Tasks/           5 个 FreeRTOS 任务
├─ Middlewares/     FreeRTOS V10.3.1
├─ Libraries/       CMSIS + StdPeriph
├─ MDK-ARM/         Keil 工程
├─ Makefile         ARM GCC 构建
├─ STM32F103ZE_FLASH.ld
├─ startup_stm32f10x_hd_gcc.s
└─ docs/bringup.md
```

## 3. GCC 构建

```bash
# 安装工具链（Ubuntu/WSL）
sudo apt-get install -y gcc-arm-none-eabi make

# 构建
bash scripts/build_firmware.sh

# 产物
firmware/build/firmware.elf
firmware/build/firmware.hex
firmware/build/firmware.bin
firmware/build/firmware.map
```

当前资源占用（GCC 14.2，`-O2`）：

```text
FLASH: ~48 KB / 512 KB
RAM:   ~28 KB / 64 KB
```

## 4. Keil 构建

1. 打开 `firmware/MDK-ARM/F103.uvprojx`
2. 确认 Device 为 `STM32F103ZE`
3. 确认 Debug 为 ST-Link
4. Build，然后下载
5. 串口 USART1：PA9/PA10，115200 8N1

工程当前按 **ARMCC 5.06（ARM Compiler 5）** 配置，FreeRTOS 使用 `RVDS/ARM_CM3` 端口。
如果本机 MDK 只安装了 ARMCLANG，可把 FreeRTOS 端口的 include 路径和 `port.c`
切换到 `Middlewares/FreeRTOS/Source/portable/GCC/ARM_CM3`。

## 5. 运行现象

上电后：

- 串口输出启动日志、任务创建日志
- TFT 显示表盘：时间、心率、ADC、电量、按键、固件版本、模式、运行时间
- 绿色 LED 每秒闪烁
- 按键状态变化时串口打印 `key changed mask=...`
- 传感器任务每 10 秒打印一次 ADC/心率/RTC
- 看门狗任务每秒检查任务心跳；任一任务卡死超过 3 秒，停止喂狗，5 秒后 MCU 复位

## 6. 硬件假设

| 项目 | 当前假设 |
|---|---|
| LCD 控制器 | ILI9341 |
| LCD RS | FSMC_A23 |
| LCD 数据宽度 | 16-bit |
| LCD 方向 | `MADCTL=0x48`，240x320 |
| 按键 | PA0/PC13 按下为高电平 |
| RTC | LSE 32.768 kHz，失败回退 LSI |
| 电量 | M3 固定模拟 87%，M4 再决定是否接真实分压 |

如果实物现象不符，优先检查 [`docs/bringup.md`](docs/bringup.md) 中的 LCD/按键排查项。

## 7. 第三方代码

- FreeRTOS Kernel V10.3.1：MIT，保留 `Middlewares/FreeRTOS/LICENSE`
- 5x7 字体：来自 Adafruit_GFX，BSD，保留文件头注释
- STM32 StdPeriph / CMSIS：ST 版权，保留原文件头
