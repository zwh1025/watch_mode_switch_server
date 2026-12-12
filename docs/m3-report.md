# M3 验证记录

日期：2026-12-12

## 1. 已完成

- FreeRTOS V10.3.1 Cortex-M3 端口集成
- StdPeriph + CMSIS 工程
- GCC Makefile 构建
- Keil MDK 工程（ARMCC 5.06 / RVDS CM3 端口）
- USART1 中断收发 + 环形缓冲
- RGB LED
- 按键消抖
- ADC PC1 / RA1
- RTC LSE + LSI 回退
- FSMC-8080 + ILI9341
- 5x7 字体
- 5 个 FreeRTOS 任务
- 任务心跳 + IWDG
- FreeRTOS hooks
- 启动文件 / 链接脚本 / syscalls

## 2. GCC 构建结果

```bash
bash scripts/build_firmware.sh
```

```text
FLASH: 48788 B / 512 KB  (9.31%)
RAM:   28512 B / 64 KB   (43.51%)

text    data    bss     dec
47060   1724    26784   75568
```

产物：

```text
firmware/build/firmware.elf
firmware/build/firmware.hex
firmware/build/firmware.bin
firmware/build/firmware.map
```

检查：

- `.isr_vector` 位于 `0x08000000`
- 初始 MSP = `0x20010000`
- `Reset_Handler`、`SVC_Handler`、`PendSV_Handler`、`SysTick_Handler` 均存在
- `USART1_IRQHandler` 存在
- `SystemInit` / `SystemCoreClock` 已链接
- 无编译警告（`-Werror`）

## 3. Keil 工程

- `firmware/MDK-ARM/F103.uvprojx`
- Device：STM32F103ZE
- 源文件分组：CORE / APP / BSP / TASKS / FREERTOS / FWLIB / CMSIS / STARTUP
- 所有 FilePath 已做存在性检查，无缺失
- XML 结构校验通过
- 未在真实 Keil 环境中编译（本机未安装 Keil）

## 4. 待实物验证

以下项目必须在你手头的板子上确认，不能只靠编译：

| 项目 | 预期 | 状态 |
|---|---|---|
| USART1 启动日志 | 115200 正常输出 | 待验证 |
| TFT 背光/初始化 | 显示表盘 | 待验证 |
| TFT RS 地址 | FSMC_A23 / `1<<23` | 待验证 |
| TFT 方向 | 240x320，MADCTL=0x48 | 待验证 |
| 按键 PA0/PC13 | 高电平按下 | 待验证 |
| RA1 电位器 | ADC 0-4095 变化 | 待验证 |
| RTC LSE | 时间递增，断电保持 | 待验证 |
| 看门狗 | 暂停任务约 5 秒复位 | 待验证 |
| 任务长稳 | 2 小时不复位 | 待验证 |

详细步骤见 `firmware/docs/bringup.md`。

## 5. 已知限制

- 还没有 DHT11 / MPU6050（M4）
- 还没有 ESP8266 / TCP / 协议（M5）
- LCD 控制器和 RS 地址是按 ILI9341 + FSMC_A23 假设，需要实物确认
- 电量仍为模拟 87%
- 没有真正的 STOP 低功耗模式
- Keil 工程使用 ARMCC 5.06；ARMCLANG 环境需要切换 FreeRTOS 端口

## 6. 下一步 M4

- DHT11 温湿度
- MPU6050 I2C + 计步
- 表盘展示真实温湿度/步数
- 传感器数据结构与上传字段对齐
