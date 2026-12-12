# 数据库设计

服务端使用 SQLite3，默认路径 `./data/watch.db`，由 `server/config/server.ini` 配置。

## 1. 连接参数

```text
PRAGMA foreign_keys = ON;
PRAGMA journal_mode = WAL;
PRAGMA synchronous = NORMAL;
PRAGMA busy_timeout = 5000;
```

- WAL 允许读写并发，适合设备持续上报 + CLI 查询
- 外键保证 `reports`/`commands` 不会指向不存在的设备
- 服务端是单线程事件循环，数据库连接只在该线程使用
- CLI 线程不直接访问 SQLite，所有命令通过事件循环执行
- 服务端启动时执行 `UPDATE devices SET online = 0`，避免上次崩溃留下陈旧在线状态

## 2. Schema 版本

使用 `PRAGMA user_version` 管理版本：

- 当前版本：`1`
- 新数据库：在 `BEGIN IMMEDIATE` 事务中建表并设置版本
- 已有数据库：读取版本；高于程序支持版本时拒绝启动
- 迁移失败自动回滚

## 3. 表结构

### devices

| 字段 | 说明 |
|---|---|
| `device_id` | 设备 ID，主键 |
| `first_seen` / `last_seen` | 首次/最后活跃时间，Unix 秒 |
| `last_boot` | 最近一次启动 ID |
| `last_seq` | 最近上报序号 |
| `last_mode` | 最近模式 |
| `firmware` | 固件版本 |
| `last_ip` | 最近连接 IP |
| `online` | 是否在线，0/1 |

### reports

| 字段 | 说明 |
|---|---|
| `id` | 自增主键 |
| `device_id` | 设备 ID |
| `boot_id` | 启动 ID |
| `seq` | 本次启动内序号 |
| `device_ts` / `server_ts` | 设备时间 / 服务端接收时间 |
| `battery` | 电量 |
| `temp_x10` / `humi_x10` | 温度/湿度 ×10 |
| `heart_rate` | 心率 |
| `steps` | 步数 |
| `activity` | 活动量 |
| `rssi` | WiFi RSSI |
| `flags` | 数据标志 |
| `mode` | 服务端当前模式 |
| `crc_ok` | CRC 校验结果，当前只写入合法帧 |

唯一索引：

```sql
CREATE UNIQUE INDEX ux_reports_device_boot_seq
    ON reports(device_id, boot_id, seq);
```

用途：设备重连补发时，重复帧不会重复入库。

### commands

| 字段 | 说明 |
|---|---|
| `id` | 命令 ID，下发给设备 |
| `device_id` | 目标设备 |
| `mode` / `interval` | 目标模式和上报间隔 |
| `reason` | `manual` / `auto` / `policy` |
| `state` | `pending` / `sent` / `acked` / `canceled` |
| `created_at` / `sent_at` / `acked_at` | 时间戳 |

命令生命周期：

```text
pending → sent → acked
   └────────────→ canceled
```

- `mode` 命令：创建 `pending`；同一设备之前的 `pending/sent` 命令会被标记为 `canceled`，避免旧命令干扰
- 设备在线立即发送并置 `sent`；离线保留到重连
- `auto` 命令：取消该设备所有 `pending/sent` 命令，再创建 `auto` 命令
- 设备在后续 RPT/HBT 中带回 `cmd_id`，服务端置 `acked`
- 重连时，`pending/sent` 命令会重新下发

## 4. 常用查询

```sql
-- 设备列表
SELECT device_id, online, last_seen, last_mode FROM devices ORDER BY last_seen DESC;

-- 最近上报
SELECT seq, server_ts, battery, temp_x10, heart_rate, mode
FROM reports WHERE device_id = 'watch001' ORDER BY id DESC LIMIT 20;

-- 未确认命令
SELECT id, device_id, mode, state FROM commands
WHERE state IN ('pending', 'sent') ORDER BY id;
```

## 5. 运维建议

- 数据库文件和 `-wal`/`-shm` 文件一起备份
- 长期运行后可用 `PRAGMA wal_checkpoint(TRUNCATE);` 或定期归档
- 生产环境建议增加保留策略（按天/按月清理 `reports`）
- 不要把 SQLite 文件放在网络文件系统上
