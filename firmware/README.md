# Firmware

固件部分从 M3 开始实现，目标平台：

- STM32F103ZET6
- 野火 F103 霸道 V2 开发板
- Keil MDK + StdPeriph
- FreeRTOS

计划目录：

```text
firmware/
├─ MDK-ARM/       Keil 工程
├─ Core/          启动、时钟、中断
├─ App/           配置、数据模型、协议、状态机
├─ BSP/           LED/KEY/UART/I2C/ADC/RTC/LCD/DHT11/MPU6050/ESP8266
├─ Tasks/         Sensor/Key/Net/Display/Led/Watchdog
├─ Middlewares/   FreeRTOS
├─ Libraries/     StdPeriph
└─ README.md
```

当前 M1 阶段先完成服务端和模拟器，固件代码尚未加入。
