# 项目进度日志

> 每完成一个里程碑，在下面补一段。面试前回看这里，比空想“我做过什么”更可靠。
>
> 记录原则：写事实、写命令、写结果、写问题、写下一步。不要把计划写成已完成。

---

## GitHub 发布记录

- 2026-12-12：本地 `main` 推送到 <https://github.com/zwh1025/watch_mode_switch_server>
- 远端 `main`：`0938eb6`（M3 完成）
- 旧 demo 历史保留为 tag `legacy-server-demo`（`3554a4d`）
- 仓库名暂未改名；改名后 GitHub 会重定向旧链接

---

## M0：仓库整理与方案冻结

**日期**：2026-12-12

**完成**

- 新建干净的 `stm32-health-watch/` 工程目录
- 根 README、协议、硬件、架构、路线图文档
- CMake 工程骨架、GitHub Actions 骨架
- MIT License、`.gitignore`、`.gitattributes`
- 本地 git 仓库

**验证**

- 目录结构清晰
- 文档能说明项目目标、协议、硬件和里程碑

**备注**

- 旧 `Watch_Project`、`OV-Watch-main` 未混入新仓库
- FreeRTOS/StdPeriph 在 M3 以可审计方式引入

---

## M1：服务端核心 + 模拟器

**完成**

- C++17/CMake
- CRC16 + 协议编解码
- LineBuffer 半包/粘包
- epoll 非阻塞服务端
- 多设备会话、心跳超时、优雅退出
- 模拟器
- 单元测试

**验证**

```text
1000 条上报：sent=1000 acked=1000 failed=0
低电量 → CARE
高活动 → BOOST
弱信号 → BOOST
断线重连 30 条全部 ACK
```

**问题/修复**

- 初始版本策略是全局的，多设备会互相污染；改为每个 Session 独立 `PolicyEngine`
- 测试暴露半包测试缺少换行符，修正测试输入

---

## M2：SQLite、配置、CLI、集成测试

**完成**

- SQLite WAL、schema 版本、事务迁移
- `devices` / `reports` / `commands`
- `(device, boot, seq)` 唯一索引去重
- 严格 INI 配置 + `--check-config`
- CLI：`list/show/mode/auto/stats/quit`
- 命令 ID + `cmd_id` 回执
- 离线命令补发
- 真实进程级 CLI/SQLite 集成测试
- ASan/UBSan、CI

**验证**

```text
watch_tests + integration_cli 全通过
1000 条上报全部入库
离线 mode → 重连补发 → acked
在线 mode BOOST → acked
双设备独立 CARE/BOOST
非法帧/错误 CRC 返回 ERR，服务端不崩
```

**问题/修复**

- CLI eventfd 只写不读导致 epoll 忙轮询；增加 `CliQueue::drain()`
- CLI 管道读到 `POLLHUP` 时可能丢最后一批命令；先处理 `POLLIN`
- 重连期间关闭旧连接可能误标记设备离线；检查其他活跃 Session
- 启动时数据库 online 状态可能陈旧；启动执行 `UPDATE devices SET online=0`
- 手动命令 TTL=0 的语义不明确；定义为不过期，直到 `auto`

---

## M3：FreeRTOS + 外设 bring-up

**完成**

- FreeRTOS V10.3.1 Cortex-M3 端口（GCC + RVDS）
- Keil MDK 工程 + GCC Makefile
- USART1 中断收发 + TX/RX 环形缓冲
- RGB LED、按键消抖、ADC/RTC
- FSMC-8080 + ILI9341 + 5x7 字体
- 5 个 FreeRTOS 任务
- 任务心跳 + IWDG
- FreeRTOS hooks、GCC syscalls、链接脚本、启动文件

**验证**

```text
ARM GCC clean build 成功
FLASH: 48788 B / 512 KB
RAM:   28512 B / 64 KB
无编译警告（-Werror）
Keil uvprojx XML 校验通过，所有源文件路径存在
```

**补充文档**

- `docs/reproduction-guide.md`：从零环境、服务端/模拟器、Keil/GCC 构建、烧录、串口接线、开发板操作、排错、验收清单
- `firmware/docs/bringup.md`：LCD/按键/RTC/看门狗等硬件细节

**尚未完成（必须实物验证）**

- USART1 启动日志
- TFT 背光/初始化/方向/颜色
- 按键电平
- RA1 ADC 变化
- RTC LSE 与断电保持
- 看门狗复位
- 2 小时长稳

**当前风险**

- LCD 控制器假设 ILI9341，RS=A23，`1<<23` 偏移
- 按键假设高电平有效
- RTC LSE 受晶振/负载电容影响
- Keil 工程按 ARMCC 5.06/RVDS 端口配置

**下一步**

- 按 `firmware/docs/bringup.md` 做实物验证
- 修正 LCD/按键/时间中的实际问题
- 验证后补日志、照片和 commit

---

## M4：DHT11 + MPU6050 + 表盘（待开始）

- [ ] DHT11 驱动
- [ ] MPU6050 I2C
- [ ] 计步算法
- [ ] 表盘真实数据
- [ ] 数据结构与协议字段对齐

---

## M5：ESP8266 + 端到端（待开始）

- [ ] AT 状态机
- [ ] WiFi/TCP
- [ ] HELLO/RPT/ACK/CMD
- [ ] 断线重连
- [ ] 离线缓存
- [ ] 与真实服务端联调

---

## M6：压测、文档、发布（待开始）

- [ ] 2 小时长稳
- [ ] 压测数据
- [ ] README 截图/GIF
- [ ] 演示视频
- [ ] v1.0 release
- [ ] 简历/面试数据补齐

---

## 更新模板

```markdown
## Mx：标题（进行中/完成）

**日期**：

**完成**

-

**验证**

```text
命令/结果
```

**问题/修复**

-

**还没解决**

-

**下一步**

-
```
