# Device simulator

模拟 STM32 手表终端，复用服务端的协议库。

```bash
./build/tools/simulator/watch_sim --host 127.0.0.1 --port 8888 --count 1000
```

支持场景：

- `normal`
- `low_battery` → 服务端进入 CARE
- `high_activity` → 服务端进入 BOOST
- `weak_signal` → 服务端进入 BOOST
- `mixed` → 每 20 条切换场景

`--reconnect-every N` 可以模拟每发送 N 条后断开重连。
