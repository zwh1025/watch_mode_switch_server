# M3 硬件 Bring-up 清单

目标：确认 F103ZET6 板卡、串口、LED、按键、ADC、RTC、TFT、FreeRTOS、看门狗逐项工作。

## 1. 烧录前检查

- 板子型号：野火 STM32F103-V2 霸道 V2
- MCU：STM32F103ZET6
- 下载器：ST-Link，SWD
- 串口：USART1，PA9(TX)/PA10(RX)，115200 8N1
- 供电：USB 5V
- 检查 3.3V、GND 无短路

## 2. 烧录

### Keil

```text
打开 firmware/MDK-ARM/F103.uvprojx
Build
Download
复位
```

### GCC

```bash
bash scripts/build_firmware.sh
# 用 ST-Link Utility / STM32CubeProgrammer 烧录 firmware.hex
```

## 3. 串口启动日志

预期类似：

```text
[I] STM32 health watch fw=0.3.0
[I] device=watch001
[I] RTC init failed, time will be unavailable   # 只有 LSE/LSI 都失败才出现
[I] LCD init done
[I] tasks created, starting scheduler
[I] sensor adc=... hr=... bat=87 rtc=...
[I] key changed mask=0x01
```

排查：

- 无输出：检查 PA9/PA10 是否接反、波特率、USB-TTL 地线
- 乱码：晶振频率/系统时钟不对，确认 HSE 8MHz、72MHz
- 卡在 RTC：LSE 晶振/负载电容问题；代码会回退 LSI，最多等 2 秒

## 4. LED

- 绿色 LED 每秒闪一次
- 如果常亮/不亮：检查 PB5/PB0/PB1 与原理图，LED 为低电平点亮
- 红色只在看门狗检测到任务心跳异常时点亮

## 5. 按键

- PA0 按下，串口打印 `key changed mask=0x01`
- PC13 按下，打印 `key changed mask=0x02`
- 如果逻辑相反：按键可能为低电平有效，把 `bsp_key.c` 的 `GPIO_Mode_IPD` 改为
  `GPIO_Mode_IPU`，并把 `bsp_key_read_raw` 的判断从 `Bit_SET` 改为 `Bit_RESET`

## 6. ADC / 电位器

- 旋转 RA1，串口 `sensor adc=...` 变化
- 表盘 `ADC` 和 `HR` 同步变化
- 心率映射：ADC 0..4095 → 60..120 bpm

## 7. RTC

- 首次上电：备份域被初始化，计数器设为 2026-01-01 00:00:00 UTC
- 串口 `rtc=...` 每秒增加
- 表盘时间按 UTC+8 显示
- 断电后若 VBAT/CR1220 正常，时间应继续
- 如果时间不走：检查 LSE 晶振、CR1220、备份域

## 8. TFT / FSMC

这是 M3 最需要实物确认的部分。

### 8.1 白屏/黑屏

- 背光 PA1 是否为高
- FSMC 时钟、GPIO AF 配置
- `BSP_LCD_RS_OFFSET`：当前按 RS=FSMC_A23 使用 `(1UL << 23)`；
  如果屏幕不响应，尝试 `(1UL << 24)` 或参考野火例程的 LCD_BASE 宏
- 控制器是否为 ILI9341；如果是其他控制器，需要替换初始化序列
- FSMC 时序：当前 `AddressSetupTime=2`、`DataSetupTime=10`，可适当加大

### 8.2 花屏/方向错误

- 修改 `bsp_lcd.c` 中 `madctl` 的 `0x48`：
  - `0x48` / `0x28` / `0x88` / `0xE8` 对应不同旋转
- 确认分辨率 240x320

### 8.3 颜色错误

- 修改 `pixel_format` 的 `0x55`（RGB565）
- 检查 BGR/RGB 位（MADCTL bit 3）

## 9. FreeRTOS / 看门狗

- 串口应看到 5 个任务创建成功
- 用调试器暂停某个任务，观察看门狗是否在约 5 秒后复位
- 调试器可能冻结 IWDG，推荐按 `docs/reproduction-guide.md` 的 7.7 节做代码级卡死测试
- 正常运行不应复位
- 如果频繁复位：
  - 检查任务心跳是否按时更新
  - 检查 `APP_HEARTBEAT_STALE_MS` 与任务周期
  - 检查 `configTOTAL_HEAP_SIZE` 是否足够

## 10. 验收记录

建议在 `docs/m3-report.md` 中记录：

- 板卡/固件版本
- 串口日志截图
- TFT 表盘照片
- 按键/ADC 数据
- RTC 断电保持结果
- 看门狗复位测试结果
- 发现的问题与修正 commit
