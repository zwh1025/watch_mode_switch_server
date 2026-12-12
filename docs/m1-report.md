# M1 验证记录

> 历史记录。M1 的“SQLite/CLI/配置”限制已经在 M2 补齐，见 [m2-report.md](m2-report.md)。

日期：2026-12-12

环境：WSL Ubuntu，GCC 15.2.0，CMake 4.2.3

## 构建与单元测试

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
ctest --test-dir build --output-on-failure
```

结果：`100% tests passed`。

Sanitizer 构建：

```bash
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DWATCH_ENABLE_SANITIZERS=ON
cmake --build build-asan -j
ctest --test-dir build-asan --output-on-failure
```

结果：`100% tests passed`。

## 1000 条上报

```bash
PORT=18888 COUNT=1000 INTERVAL_MS=5 bash scripts/run_demo.sh
```

结果：

```text
WELCOME dev=watch001 mode=NORMAL interval=10s
done: sent=1000 acked=1000 failed=0
```

## 策略场景

```bash
bash scripts/test_scenarios.sh
```

结果：

- `low_battery`：`mode changed -> CARE interval=60s`
- `high_activity`：`mode changed -> BOOST interval=5s`
- `weak_signal`：`mode changed -> BOOST interval=5s`
- `reconnect`：发送 30 条，重连 3 次，`acked=30 failed=0`

## 多设备隔离

```bash
bash scripts/test_multi_device.sh
```

结果：

- `watch-a`（低电量）：`CARE`
- `watch-b`（高活动）：`BOOST`

说明策略状态已按设备 Session 隔离。

## 异常帧

```bash
bash scripts/test_smoke.sh
```

结果：

- 未知类型 → `ERR code=UNKNOWN_TYPE`
- 错误 CRC → `ERR code=BAD_CRC`
- 正常 HELLO → `WELCOME`
- 正常 RPT → `ACK`
- 服务端未崩溃，后续请求正常

## M1 已知限制

- 还没有 SQLite 持久化
- 还没有 CLI 远程下发模式
- 还没有 `server.ini` 配置解析
- 还没有固件代码
- 服务端日志目前逐条打印 RPT，M2 可增加日志级别/采样
