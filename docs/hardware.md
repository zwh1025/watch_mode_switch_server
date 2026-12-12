# 硬件基线

## 1. 板卡

| 项目 | 参数 |
|---|---|
| 开发板 | 野火 STM32F103-V2 霸道开发板 |
| MCU | STM32F103ZET6 |
| 内核 | Cortex-M3，72MHz |
| Flash | 512KB |
| SRAM | 64KB |
| 封装 | LQFP144 |
| 启动文件 | `startup_stm32f10x_hd.s` |
| 预处理宏 | `USE_STDPERIPH_DRIVER, STM32F10X_HD` |

> 注意：不是 STM32F103C8T6。C8T6 没有 FSMC，无法直接驱动本板的 FSMC-8080 TFT。

## 2. 外设与引脚

| 功能 | 引脚 | 说明 |
|---|---|---|
| 调试串口 TX | PA9 | USART1_TX，115200 |
| 调试串口 RX | PA10 | USART1_RX |
| ESP8266 TX | PB10 | USART3_TX → 模块 RX |
| ESP8266 RX | PB11 | USART3_RX ← 模块 TX |
| ESP8266 EN | PG13 | 高电平使能 |
| ESP8266 RST | PG14 | 低电平复位 |
| DHT11 DATA | PD6 | 单总线，需要上拉 |
| MPU6050 SCL | PB6 | I2C1_SCL，和 AT24C02/AP3216C 共用 |
| MPU6050 SDA | PB7 | I2C1_SDA |
| MPU6050 INT | PF7 | 可选，V1 轮询 |
| 可调电阻 RA1 | PC1 | ADC 输入，模拟心率 |
| TFT D0-D15 | PD14/PD15/PD0/PD1/PE7-PE15/PD8-PD10 | FSMC 数据总线 |
| TFT NOE | PD4 | FSMC_NOE |
| TFT NWE | PD5 | FSMC_NWE |
| TFT NE4 | PG12 | FSMC_NE4，片选 |
| TFT A23 | PE2 | FSMC_A23，命令/数据选择 |
| TFT 背光 | PA1 | LCD_BL，可 PWM |
| KEY1 | PA0 | 低电平按下，WK_UP |
| KEY2 | PC13 | 低电平按下，TAMPER |
| 触摸键 TPAD1 | PA1 | 与 LCD_BL 共用，V1 不启用 |
| RGB LED R | PB5 | TIM3_CH2，低电平点亮 |
| RGB LED G | PB0 | TIM3_CH3 |
| RGB LED B | PB1 | TIM3_CH4 |
| 蜂鸣器 | PC0 | 高电平驱动，可选 |
| 外部电池分压 | PA4/PA5 | 预留，真实电量采集 |

## 3. 重要说明

### 3.1 按键

原理图上的用户按键：

- `SW1` → PA0
- `SW3` → PC13
- `SW2` → NRST，复位键

另外有 1 个触摸按键 `TPAD1` 接 PA1，但 PA1 同时是 LCD 背光控制脚，需要跳线选择，不能同时使用。V1 只使用 PA0/PC13 两个机械按键。

### 3.2 可调电阻

板载 `RA1` 是 10K 可调电阻，滑动端接 `PC1`，两端接 3.3V/GND。V1 用它模拟心率：

```text
ADC 值 0-4095 → 心率 60-120 bpm
```

### 3.3 电池

原理图没有板载电池和电池分压电路。V1 的电量用软件模拟；如果要真实电量：

- 使用外部电池
- 通过分压电阻接到 PA4/PA5 等空闲 ADC
- 分压后电压不得超过 3.3V

### 3.4 I2C 总线

PB6/PB7 上挂了多个器件：

- MPU6050（0x68）
- AT24C02 EEPROM（0x50）
- AP3216C 环境光/接近传感器

固件必须用互斥锁保护 I2C 总线，初始化时先扫描地址。

## 4. 外设 bring-up 顺序

1. LED 闪烁 + USART1 打印
2. KEY1/KEY2 消抖
3. TFT 清屏/字符/颜色
4. PC1 ADC 采样
5. DHT11 温湿度
6. MPU6050 三轴 + 计步
7. ESP8266 AT + WiFi + TCP
8. FreeRTOS 任务化
9. 端云联调

## 5. 供电与调试

- 开发板通过 USB 供电
- ST-Link 下载/调试
- ESP8266 使用板载 3.3V，注意峰值电流
- 调试时先不接大功率外设，确认串口和屏幕正常
