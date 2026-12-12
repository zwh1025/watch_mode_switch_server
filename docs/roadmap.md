# 路线图

## M0 仓库整理与方案冻结

状态：✅ 完成

- 干净目录结构
- README、协议、硬件、架构文档
- CMake 工程骨架
- `.gitignore`、License、CI 骨架
- GitHub 仓库改名（推送阶段执行）

验收：

- clone 后目录清晰
- 文档能说明项目目标、硬件和协议
- 没有二进制和大文件

## M1 服务端核心 + 模拟器

状态：✅ 完成

- C++17 / CMake
- 协议库 + CRC16
- LineBuffer 半包/粘包
- epoll TCP 服务端
- 会话、心跳超时、优雅退出
- 策略引擎基础版
- 模拟器
- 单元测试

验收：

- 模拟器发送 1000 条上报，服务端全部 ACK
- 协议测试通过
- 非法帧不会崩溃
- 半包/粘包测试通过

## M2 SQLite、策略、CLI、集成测试

状态：✅ 完成

- SQLite WAL、schema 版本、事务迁移
- `devices` / `reports` / `commands` 三表
- `(dev, boot, seq)` 去重
- 严格 INI 配置与交叉校验
- CLI：`list` / `show` / `mode` / `auto` / `stats` / `quit`
- 命令 ID 与 `cmd_id` 回执
- 离线命令队列、重连补发
- 单元测试 + 真实进程级 CLI/SQLite 集成测试
- ASan/UBSan、GitHub Actions

验收：

- 1000 条数据全部入库
- CLI 在线/离线命令都能下发并确认
- 断线重连后补发未确认命令
- 非法配置/非法帧不会崩溃
- `ctest` 全绿

## M3 固件基础

状态：🟡 代码与构建完成，实物 bring-up 待验证

- FreeRTOS + StdPeriph
- USART1/LED/KEY/ADC/RTC/FSMC-TFT
- GCC Makefile + Keil MDK 工程
- 5 个任务、任务心跳、IWDG
- ARM GCC 编译通过（FLASH ~48KB / RAM ~28KB）
- 实物验证项见 `firmware/docs/bringup.md`

验收：

- 板子上电，TFT 显示表盘框架
- 按键响应
- 串口日志正常
- 2 小时稳定

## M4 传感器与显示

状态：待开始

- DHT11
- MPU6050 + 计步
- PC1 电位器模拟心率
- 表盘数据刷新

验收：

- 温湿度真实变化
- 晃动板子步数增加
- 显示稳定

## M5 ESP8266 + 端到端

状态：待开始

- AT 状态机
- WiFi/TCP
- HELLO/RPT/ACK/CMD
- 心跳、重连、离线缓存

验收：

- 服务端收到真实数据
- CLI 切模式，设备 2 秒内更新
- 断网恢复后补发
- 2 小时稳定

## M6 收尾与发布

状态：待开始

- 压测、长稳
- README 完整版
- 架构图、接线表、截图/GIF/视频
- GitHub Release v1.0
- 简历描述

验收：

- 新环境按 README 能构建
- 模拟器一条命令跑通
- 硬件演示完整
- 仓库有描述、topics、release
