# 学习路径：怎么把这个项目学透

这个项目不是“看一遍代码就懂了”的类型。建议按 **服务端 → 协议 → 固件 → 端到端 → 面试表达** 的顺序学，每一步都动手改一点、跑一遍、记一笔。

学习记录写在 [`progress-journal.md`](progress-journal.md)，每完成一个里程碑补一段。

---

## 1. 先建立全局图

先读：

1. `README.md`
2. `docs/architecture.md`
3. `docs/protocol.md`
4. `docs/database.md`
5. `docs/cli.md`

要能回答：

- 设备上报什么字段？服务端回什么？
- 为什么需要 `boot` 和 `seq`？
- 命令为什么需要 `id` 和 `cmd_id`？
- 数据流从传感器到 SQLite 经过哪些模块？

---

## 2. 服务端学习路线

### 2.1 跑起来

```bash
bash scripts/build_server.sh
bash scripts/run_demo.sh
bash scripts/test_scenarios.sh
bash scripts/test_multi_device.sh
bash scripts/test_smoke.sh
```

观察：

- 模拟器打印 `WELCOME`、`mode changed`、`CMD`
- 服务端打印连接、HELLO、关闭
- `build/demo.db` 或 `data/watch.db` 里的数据

### 2.2 按顺序读代码

```text
server/include/watch/protocol.h
server/src/protocol/protocol.cpp
server/src/net/session.cpp
server/src/net/epoll_server.cpp
server/src/storage/sqlite_storage.cpp
server/src/cli.cpp
server/src/infra/config.cpp
server/tests/test_main.cpp
server/tests/integration/test_cli.py
```

每个文件回答三个问题：

1. 它负责什么？
2. 它的输入/输出是什么？
3. 出错时怎么处理？

### 2.3 动手实验

- 给 `RPT` 加一个字段（例如 `spo2`），同步改协议文档、解析、存储、CLI 显示、测试。
- 把 `care_report` 改成 30 秒，观察 ACK 里的 interval。
- 用 `printf` 通过管道给服务端发命令，观察 CLI 输出。
- 故意发一个坏 CRC，确认返回 `ERR BAD_CRC`。
- 用 `sqlite3` 或 Python 查询 `commands` 表，观察 `pending/sent/acked`。

### 2.4 服务端必须理解的概念

- TCP 是字节流，不是消息流
- 非阻塞 IO + epoll 事件循环
- 半包/粘包
- 应用层帧格式 + CRC
- 会话状态
- 心跳/超时/重连
- 数据库事务、WAL、索引、去重
- CLI 线程与事件循环的线程边界
- 优雅退出

---

## 3. 协议学习路线

先手算一个帧：

```text
RPT|v=1|dev=watch001|boot=AB12CD34|seq=1|ts=1760000000|bat=87|temp=264|humi=512|hr=76|steps=1234|act=42|rssi=-58|flags=2|cmd_id=0
```

- 哪些字段是必填？
- `temp=264` 表示多少度？
- `crc` 覆盖哪一段？
- 如果 TCP 只收到前半段，`LineBuffer` 怎么处理？
- 如果一次收到两条，怎么拆？

练习：

- 用 Python 写一个最小客户端，发 HELLO + RPT，打印 WELCOME + ACK。
- 修改 `crc16` 多项式，观察双方校验失败。
- 故意重复 `bat` 字段，确认返回 `DUPLICATE_FIELD`。

---

## 4. 固件学习路线

### 4.1 先构建

```bash
bash scripts/build_firmware.sh
```

看输出：

```text
FLASH: ~48 KB / 512 KB
RAM:   ~28 KB / 64 KB
```

看产物：

```text
firmware/build/firmware.elf
firmware/build/firmware.hex
firmware/build/firmware.bin
firmware/build/firmware.map
```

### 4.2 按顺序读

```text
firmware/Core/main.c
firmware/App/app_main.c
firmware/Core/FreeRTOSConfig.h
firmware/Tasks/task_*.c
firmware/App/app_heartbeat.c
firmware/BSP/bsp_uart.c
firmware/BSP/bsp_adc.c
firmware/BSP/bsp_rtc.c
firmware/BSP/bsp_lcd.c
firmware/BSP/bsp_watchdog.c
```

### 4.3 固件必须理解的概念

- 启动流程：Reset → SystemInit → main → app_main → vTaskStartScheduler
- FreeRTOS 任务、优先级、栈、tick
- 中断优先级与 `configMAX_SYSCALL_INTERRUPT_PRIORITY`
- UART 中断 + 环形缓冲
- ADC 单次转换与校准
- RTC LSE/备份域
- FSMC 时序与 LCD 命令/数据地址
- IWDG 与任务心跳
- 看门狗不是“喂了就安全”，要检查任务是否真的活着

### 4.4 硬件 bring-up 顺序

严格按照 `firmware/docs/bringup.md`：

1. 串口日志
2. LED
3. 按键
4. ADC
5. RTC
6. TFT
7. FreeRTOS 任务
8. 看门狗

每完成一项，在 `progress-journal.md` 记录现象和问题。

### 4.5 固件练习

- 把 LED 心跳改成 2Hz。
- 给按键加长按检测（>1.5s）。
- 把 ADC 心率映射从 60-120 改成 50-130。
- 在表盘上加一行“DHT11: --”，为 M4 预留。
- 人为让 display 任务卡死，验证看门狗复位。
- 用调试器查看任务栈高水位。

---

## 5. 端到端学习路线

M5 完成后，按这个顺序联调：

1. 服务端启动，模拟器跑通
2. 设备连 WiFi，发 HELLO
3. 服务端收到真实 RPT，SQLite 入库
4. CLI `mode watch001 CARE`
5. 设备收到 CMD，TFT 显示模式变化
6. 设备回传 `cmd_id`，服务端命令变 `acked`
7. 拔掉 ESP8266，服务端判离线
8. 恢复网络，设备重连，补发缓存
9. 连续运行 2 小时

每一步都要有日志、截图或数据库记录。

---

## 6. 面试准备路线

1. 读完 `docs/interview-guide.md`
2. 用 30 秒讲项目
3. 用 3 分钟讲架构
4. 用 5 分钟讲一个深挖点（建议：TCP 半包/粘包 + 命令生命周期）
5. 准备 3 个“难点/失败/修复”故事
6. 准备 3 个“如果重做会怎么改”的反思
7. 对着白板画一次架构图
8. 录音回听，删掉“然后、就是、那个”

---

## 7. 建议时间安排

如果每天 2-4 小时：

| 周 | 目标 |
|---|---|
| 第 1 周 | 服务端构建/模拟器/协议/CLI/SQLite |
| 第 2 周 | 固件概念 + Keil/GCC 构建 + 串口/LED/按键/ADC/RTC |
| 第 3 周 | TFT bring-up + DHT11/MPU6050 + ESP8266 |
| 第 4 周 | 端到端联调 + 压测 + 文档 + 面试表达 |

不要追求“看完所有代码”。每学一块，必须能：

- 画出来
- 跑起来
- 改一点
- 讲清楚为什么

---

## 8. 每次学习后的记录模板

复制到 `progress-journal.md`：

```markdown
### YYYY-MM-DD / 里程碑

- 今天做了什么：
- 跑过的命令/结果：
- 遇到的问题：
- 怎么定位/修复：
- 还没解决：
- 下一步：
```

---

## 9. 不要做的事

- 不要只看视频/文章，不动手
- 不要把“编译通过”说成“硬件跑通”
- 不要背面试答案，要能对着代码讲
- 不要一开始就加 MQTT/TLS/Web，先把闭环做稳
- 不要把所有功能都写进简历，挑 3-4 个能深挖的点
