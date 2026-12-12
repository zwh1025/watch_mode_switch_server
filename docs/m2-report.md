# M2 验证记录

日期：2026-12-12

环境：

- WSL Ubuntu
- GCC 15.2.0
- CMake 4.2.3
- SQLite 3.46.1

## 1. 构建与测试

```bash
bash scripts/build_server.sh
```

结果：

```text
1/2 Test #1: watch_tests ........ Passed
2/2 Test #2: integration_cli .... Passed
100% tests passed
```

`watch_tests` 覆盖：

- CRC16 已知向量
- HELLO / RPT / HBT / ACK / CMD 编解码
- 错误 CRC、缺字段、重复字段、范围校验
- 半包、粘包、超长帧
- 策略阈值、滞回、BOOST/CARE/NORMAL
- INI 配置解析、未知键、重复键、交叉阈值
- CLI 命令解析
- SQLite 建库、迁移、插入、去重、命令状态、重开数据库

`integration_cli` 覆盖：

- 启动真实 `watch_server`
- 设备离线时 `mode watch001 CARE` 写入 `pending` 命令
- 模拟器上线后自动收到补发 `CMD`
- 模拟器在 RPT 中回传 `cmd_id`
- 服务端把命令标记为 `acked`
- 在线设备 `mode watch001 BOOST` 立即收到 `CMD`
- `stats` 输出数据库统计
- `quit` 优雅退出

## 2. 1000 条上报

```bash
PORT=18888 COUNT=1000 INTERVAL_MS=5 bash scripts/run_demo.sh
```

结果：

```text
WELCOME dev=watch001 mode=NORMAL interval=10s
done: sent=1000 acked=1000 failed=0
```

SQLite 检查：

```text
devices 1
reports 1000
latest ('watch001', 1000, 90, 'NORMAL')
```

## 3. 策略场景

```bash
bash scripts/test_scenarios.sh
```

结果：

- 低电量 → `CARE`，下发 `CMD id=... mode=CARE`
- 高活动 → `BOOST`，下发 `CMD id=... mode=BOOST`
- 弱信号 → `BOOST`
- 断线重连 → 30 条全部 ACK

## 4. 多设备隔离

```bash
bash scripts/test_multi_device.sh
```

结果：

- `watch-a`（低电量）：`CARE`
- `watch-b`（高活动）：`BOOST`

每台设备的 `PolicyEngine` 独立存在于 `Session` 中，不会互相污染。

## 5. Sanitizer

```bash
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DWATCH_ENABLE_SANITIZERS=ON
cmake --build build-asan -j
ctest --test-dir build-asan --output-on-failure
```

结果：

```text
100% tests passed
```

## 6. 配置检查

```bash
./build/server/watch_server --config server/config/server.ini --check-config
```

结果：正常打印全部有效配置。

非法配置会被拒绝：

- 未知段/键
- 重复键
- 端口越界
- `battery_low_exit < battery_low_enter`
- `activity_high_exit > activity_high_enter`
- `rssi_weak_exit < rssi_weak_enter`

## 7. 其他工程化措施

- 每个 Session 独立 `PolicyEngine`，不会出现多设备模式互相污染
- 单连接输出缓冲上限 64KB，慢客户端不会拖垮服务端
- 同一设备重连期间不会误标记离线（检查其他活跃 Session）
- 服务启动时把所有设备重置为 `online=0`，避免崩溃后在线状态陈旧
- `manual_mode_ttl_sec=0` 表示手动模式不自动过期
- CLI 输出与日志共用 console mutex，避免行交错
- 所有编译目标启用 `-Wall -Wextra -Wpedantic -Werror`

## 8. M2 已知限制

- 还没有固件代码，M3 开始
- 命令没有超时自动取消策略（当前保持 `sent`，重连重发）
- 日志没有按天轮转
- 数据库没有保留/归档策略
- 没有 HTTP 查询接口

这些属于 M6/后续增强，不阻塞 M3。
