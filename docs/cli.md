# CLI 使用说明

服务端支持交互式 CLI，也支持通过管道输入（CI 集成测试就使用这种方式）。

## 1. 启动

```bash
./build/server/watch_server --config server/config/server.ini
```

如果 stdin 是终端，会显示 `watch>` 提示符；如果是管道，不打印提示符，便于脚本使用。

## 2. 命令

### help

```text
watch> help
```

打印命令列表。

### list

```text
watch> list
watch> list 50
```

列出设备，按最后活跃时间倒序。`limit` 范围 `1-1000`，默认 `20`。

字段：

```text
DEVICE           ONLINE  LAST SEEN              MODE     BAT   HR    STEPS
watch001         yes     2026-12-12 21:39:06    NORMAL   87    76    1234
```

### show

```text
watch> show watch001
watch> show watch001 50
```

显示指定设备的最近上报记录。

### mode

```text
watch> mode watch001 CARE
watch> mode watch001 BOOST
watch> mode watch001 NORMAL
```

设置手动模式：

- 设备在线：立即发送 `CMD`，并写入 SQLite 命令记录
- 设备离线：写入 `pending` 命令，下一次 `HELLO` 自动补发
- 手动模式默认 TTL 600 秒（`manual_mode_ttl_sec`），过期后自动策略恢复
- `manual_mode_ttl_sec=0` 表示手动模式不自动过期，必须执行 `auto` 才恢复自动策略

### auto

```text
watch> auto watch001
```

取消手动模式，恢复自动策略：

- 取消该设备所有 `pending/sent` 命令
- 设备在线时根据最后一条上报重新计算模式，并下发 `CMD`
- 设备离线时，下一次连接使用 `WELCOME` 中的默认模式

### stats

```text
watch> stats
```

输出服务端与数据库统计：

```text
uptime_sec=120 sessions=1 total_connections=3 total_reports=1000 total_commands=2 total_errors=0
db_devices=1 db_online=1 db_reports=1000 db_commands=2 db_active_commands=0 last_report=...
```

### quit

```text
watch> quit
```

优雅关闭：停止接收新连接，关闭会话，刷新数据库/日志，退出进程。

## 3. 管道用法

```bash
printf 'list\nstats\nquit\n' | ./build/server/watch_server --port 18888
```

## 4. 错误处理

- 未知命令、参数数量错误、非法模式、非法设备 ID：返回明确错误
- 数据库错误：返回 `storage error: ...`，服务端不崩溃
- CLI 等待服务端响应超过 5 秒：返回超时错误
- 服务端关闭时，未完成的 CLI 请求会收到 `server is shutting down`
