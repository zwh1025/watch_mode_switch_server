# 通信协议 V1

本协议用于 STM32 手表终端与 Linux C++ 服务端之间的 TCP 长连接通信。

## 1. 传输约定

- 传输层：TCP
- 编码：UTF-8 / ASCII 文本
- 分行：`\n`，兼容 `\r\n`
- 单帧最大：512 字节（含结尾换行前的全部内容）
- 字段分隔：`|`
- 字段格式：`key=value`
- 校验：CRC16-CCITT，放在最后一帧字段 `crc=XXXX`
- 服务端必须处理：半包、粘包、超长帧、重复字段、非法数字、CRC 错误

## 2. CRC16

- 算法：CRC16-CCITT
- 初始值：`0xFFFF`
- 多项式：`0x1021`
- 不反射，不异或输出
- 计算范围：从帧首到 `|crc=` 之前（不含 `|crc=`）
- 输出：4 位大写十六进制

C 参考实现：

```c
uint16_t crc16_ccitt(const uint8_t *data, size_t len)
{
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; ++i) {
        crc ^= (uint16_t)data[i] << 8;
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
        }
    }
    return crc;
}
```

校验值示例：字符串 `123456789` 的 CRC16-CCITT 为 `0x29B1`。

## 3. 设备 → 服务端

### 3.1 HELLO

TCP 建立后第一条业务帧。

```text
HELLO|v=1|dev=watch001|fw=1.0.0|boot=AB12CD34|crc=1A2B
```

| 字段 | 类型 | 必填 | 说明 |
|---|---|---|---|
| `v` | int | 是 | 协议版本，V1 固定 `1` |
| `dev` | string | 是 | 设备 ID，1-32 字符，允许字母数字 `_ - .` |
| `fw` | string | 是 | 固件版本，1-32 字符 |
| `boot` | string | 是 | 本次启动随机 ID，1-32 个十六进制字符 |

### 3.2 RPT

周期数据上报。

```text
RPT|v=1|dev=watch001|boot=AB12CD34|seq=1024|ts=1760000000|bat=87|temp=264|humi=512|hr=76|steps=1234|act=42|rssi=-58|flags=2|cmd_id=7|crc=3C7D
```

| 字段 | 类型 | 范围 | 说明 |
|---|---|---|---|
| `v` | int | `1` | 协议版本 |
| `dev` | string | 1-32 | 设备 ID |
| `boot` | string | 1-32 | 启动 ID |
| `seq` | uint32 | 0-4294967295 | 本次启动内递增序号 |
| `ts` | int64 | 0-4102444800 | 设备 Unix 时间戳，0 表示未校时 |
| `bat` | int | 0-100 | 电量百分比 |
| `temp` | int | -400-1250 | 温度 ×10，例如 264 = 26.4℃ |
| `humi` | int | 0-1000 | 湿度 ×10，例如 512 = 51.2% |
| `hr` | int | 0-300 | 心率 bpm；模拟值见 `flags` |
| `steps` | uint32 | 0-10000000 | 累计步数 |
| `act` | int | 0-100 | 活动量 |
| `rssi` | int | -120-0 | WiFi 信号强度 |
| `flags` | int | 0-255 | 位标志 |
| `cmd_id` | int64 | 0-9223372036854775807 | 最近一次已应用命令 ID，0 表示无 |

`flags` 定义：

| 位 | 含义 |
|---|---|
| bit0 | 该帧来自离线缓存补发 |
| bit1 | 心率为模拟值 |
| bit2-7 | 保留，必须为 0 |

### 3.3 HBT

心跳帧。低功耗模式下可以只发心跳、不发完整数据。

```text
HBT|dev=watch001|boot=AB12CD34|seq=1025|cmd_id=7|crc=5E1F
```

| 字段 | 类型 | 说明 |
|---|---|---|
| `dev` | string | 设备 ID |
| `boot` | string | 启动 ID |
| `seq` | uint32 | 序号 |
| `cmd_id` | int64 | 最近一次已应用命令 ID，0 表示无 |

### 3.4 EVT

本地事件，可选。

```text
EVT|dev=watch001|boot=AB12CD34|seq=1026|type=KEY|key=2|crc=7A02
```

| 字段 | 类型 | 说明 |
|---|---|---|
| `dev` | string | 设备 ID |
| `boot` | string | 启动 ID |
| `seq` | uint32 | 序号 |
| `type` | string | 事件类型，例如 `KEY` |
| `key` | int | 按键编号，0-255 |

## 4. 服务端 → 设备

### 4.1 WELCOME

HELLO 的成功回复。

```text
WELCOME|dev=watch001|mode=NORMAL|interval=10|sts=1760000001|crc=2B7E
```

| 字段 | 类型 | 说明 |
|---|---|---|
| `dev` | string | 设备 ID |
| `mode` | enum | `NORMAL` / `CARE` / `BOOST` |
| `interval` | int | 当前上报间隔，秒，1-3600 |
| `sts` | int64 | 服务端 Unix 时间戳，用于设备校时 |

### 4.2 ACK

对 RPT / HBT / EVT 的确认。

```text
ACK|seq=1024|mode=NORMAL|interval=10|sts=1760000001|crc=4D1A
```

| 字段 | 类型 | 说明 |
|---|---|---|
| `seq` | uint32 | 被确认帧的序号 |
| `mode` | enum | 当前模式 |
| `interval` | int | 上报间隔，秒 |
| `sts` | int64 | 服务端时间 |

### 4.3 CMD

服务端主动下发模式。

```text
CMD|id=7|mode=CARE|interval=60|reason=battery_low|crc=8A11
```

| 字段 | 类型 | 说明 |
|---|---|---|
| `id` | int64 | 命令 ID，服务端生成，设备在后续 RPT/HBT 中回传 |
| `mode` | enum | 目标模式 |
| `interval` | int | 目标上报间隔，秒 |
| `reason` | string | 原因，1-64 字符 |

### 4.4 ERR

错误回复。

```text
ERR|seq=1024|code=BAD_FIELD|msg=battery|crc=6C20
```

| 字段 | 类型 | 说明 |
|---|---|---|
| `seq` | uint32 | 相关序号，未知时为 0 |
| `code` | string | 错误码 |
| `msg` | string | 简短说明 |

错误码：

| 错误码 | 含义 |
|---|---|
| `EMPTY_FRAME` | 空帧 |
| `FRAME_TOO_LONG` | 超过 512 字节 |
| `MISSING_CRC` | 缺少 `crc` |
| `BAD_CRC` | CRC 校验失败 |
| `BAD_TYPE` | 帧类型不匹配 |
| `MISSING_FIELD` | 缺少必填字段 |
| `BAD_FIELD` | 字段格式或范围错误 |
| `DUPLICATE_FIELD` | 重复字段 |
| `UNKNOWN_TYPE` | 未知识别类型 |
| `NOT_HANDSHAKED` | 未发送 HELLO |
| `DEVICE_MISMATCH` | 设备 ID / boot ID 不匹配 |
| `STORAGE_ERROR` | 服务端持久化失败，设备应重试或缓存 |
| `TOO_MANY_ERRORS` | 单连接错误过多 |

## 5. 模式

| 模式 | 含义 | 上报间隔 | 心跳间隔 | 设备行为 |
|---|---|---|---|---|
| `NORMAL` | 正常 | 10s | 30s | 正常采样/显示 |
| `CARE` | 关怀/低电量 | 60s | 30s | 降低采样/上传，背光调暗 |
| `BOOST` | 增强传输/高活动 | 5s | 10s | 提高采样/上传频率 |

## 6. 连接流程

```text
设备                          服务端
 |                             |
 | ---------- TCP 连接 -------> |
 | ---------- HELLO ---------> |
 | <--------- WELCOME -------- |
 | ---------- RPT -----------> |
 | <--------- ACK ------------ |
 | ---------- HBT -----------> |
 | <--------- ACK ------------ |
 | <--------- CMD ------------ |  （模式变化时）
 | ---------- RPT -----------> |
 | <--------- ACK ------------ |
```

## 7. 命令回执

命令生命周期：

```text
服务端创建命令 → pending
        ↓ 上线/重连
服务端发送 CMD → sent
        ↓ 设备应用命令
设备在后续 RPT/HBT 中回传 cmd_id
        ↓
服务端标记 → acked
```

- 命令带 `id`，设备不需要解析 `reason` 的语义。
- 设备收到 `CMD` 后先应用，再把 `id` 写入下一次 `RPT` 或 `HBT` 的 `cmd_id`。
- 服务端收到 `cmd_id` 后把对应命令标记为 `acked`。
- 设备离线时，服务端将命令保留在 SQLite 中；重连后的 `HELLO` 阶段自动补发。
- 若设备一直不回报 `cmd_id`，命令保持 `sent`，下次重连会再次下发。

## 8. 可靠性

- 设备收到 ACK 才认为发送成功。
- 未收到 ACK 的数据留在环形缓存。
- 重连后先发 HELLO，收到 WELCOME 再补发缓存。
- 服务端按 `(dev, boot, seq)` 去重。
- 服务端超过心跳超时时间未收到有效帧，标记离线。
- 单连接连续错误超过 10 次，服务端主动断开。
