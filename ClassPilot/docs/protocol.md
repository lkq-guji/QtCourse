# ClassPilot TCP JSON 协议 1.0

## 字节流

两端共用 `classpilot_protocol`。管理端默认监听 `127.0.0.1:9000`，后续每条 TCP 连接各有一个 `JsonLineFramer`。每条消息为 UTF-8 JSON 对象，以 LF（`0x0A`）结束。发送端输出紧凑 JSON 和 LF，接收端也接受 CRLF。消息正文最多 **65,536 字节**，分隔符单独计算。

`JsonLineFramer::push()` 接收任意字节块，按顺序返回完整正文，保留末尾半包。空行和纯空白行跳过。超长时返回已完成的前序帧和 `FrameTooLarge`，停止处理后续字节。调用方记录错误并关闭该连接，新连接使用新的分帧器或调用 `reset()`。普通解析错误只影响当前帧，调用方可继续处理批次中的后续帧。

`decode()` 接收剥离分隔符的单条正文，返回类型化 `Message` 或 `ProtocolError`。`encode()` 使用相同字段规则校验并输出包含 LF 的字节串。`ProtocolError` 包含可分支处理的错误码和诊断文本。

## 公共字段

| 字段 | 规则 |
| --- | --- |
| `schema_version` | 字符串 `1.0` |
| `msg_type` | 下表八种消息之一 |
| `device_id` | 非空字符串，如 `A101-AC-01` |
| `classroom_id` | 非空字符串，如 `A101` |
| `timestamp` | ISO 8601 到秒，允许 1–3 位毫秒，含 `Z` 或 `±HH:MM`，编码统一为 UTC |
| `seq` | 非负整数，最大 `9007199254740991`。发送端递增，接收会话后续负责序号状态 |

已有字段按规定检查类型和值。附加字段可输入，类型化消息往返时仅保留其显式字段及 `params` 或状态属性对象内的内容。设备 ID 是否属于教室、是否注册、消息方向、设备权限和会话顺序由后续会话及业务层结合实际连接判断。

## 消息体

| `msg_type` | 方向 | 必填消息体 |
| --- | --- | --- |
| `register` | 模拟器 → 管理端 | `payload.device_type`、非空 `device_name`、`capabilities` 字符串数组 |
| `register_ack` | 管理端 → 模拟器 | `payload.success`、`payload.error_code` 和 `payload.message` |
| `heartbeat` | 模拟器 → 管理端 | `payload` 对象，可为空 |
| `telemetry` | 模拟器 → 管理端 | `payload.temperature` 10–40 ℃、`humidity` 0–100%、`illuminance` 0–2000 lux，均为 JSON 数字 |
| `status` | 模拟器 → 管理端 | 非空 `payload` 状态属性对象 |
| `command` | 管理端 → 模拟器 | 顶层 `command_id`、`command`、`params` |
| `ack` | 模拟器 → 管理端 | 顶层 `command_id`、`success`、`error_code`、`message` 和 `payload` 状态属性对象，可为空 |
| `event` | 模拟器 → 管理端 | `payload.event_type`、`payload.message`，均为非空字符串 |

`device_type` 采用 `projector`、`light`、`air_conditioner`、`curtain`、`environment_sensor`。注册结果和命令 ACK 中，`success` 是布尔值，成功时 `error_code` 为 null，失败时为非空字符串，例如 `unknown_device`，`message` 为字符串。命令和 ACK 共用同一个非空 `command_id`。

`status` 和 ACK 可携带设备状态。若出现以下标准属性，解析器会检查类型与范围。设备类型所需的完整属性由注册后的业务层核对。

| 字段 | 取值 |
| --- | --- |
| `power` | 布尔值 |
| `status` | `off`、`starting`、`on`、`error` |
| `brightness`、`position` | 0–100 |
| `mode` | `cool`、`heat`、`auto`、`fan` |
| `target_temperature`、`current_temperature` | 分别为 16–30 ℃、−50–80 ℃ |
| `motion` | `stopped`、`opening`、`closing` |
| `lamp_hours` | 非负数，最大为序号上限 |
| `temperature`、`humidity`、`illuminance` | 与 telemetry 相同 |

命令名与参数如下。窗帘开度 0 为关闭，100 为完全打开。

| 命令 | params |
| --- | --- |
| `set_power` | `power` 布尔值 |
| `set_brightness` | `brightness` 数字，0–100 |
| `set_temperature` | `temperature` 数字，16–30 |
| `set_mode` | `mode` 与标准属性同一取值 |
| `set_position` | `position` 数字，0–100 |

## 命令与 ACK 示例

下面两行在传输时分别追加 LF。其余六类消息的完整输入示例见 `tests/protocol_test.cpp` 的 `roundTrip_data()`。

```jsonl
{"schema_version":"1.0","device_id":"A101-AC-01","classroom_id":"A101","msg_type":"command","timestamp":"2026-12-07T00:31:00.000Z","seq":102,"command_id":"cmd-unique-id","command":"set_temperature","params":{"temperature":25}}
{"schema_version":"1.0","device_id":"A101-AC-01","classroom_id":"A101","msg_type":"ack","timestamp":"2026-12-07T00:31:00.000Z","seq":103,"command_id":"cmd-unique-id","success":true,"error_code":null,"message":"命令执行成功","payload":{"power":true,"target_temperature":25}}
```

## 错误结果

| 错误码 | 含义 |
| --- | --- |
| `InvalidJson` | 非 UTF-8、JSON 语法错误或顶层不是对象 |
| `InvalidField` | 字段缺失、类型错误、值越界或不支持的命令 |
| `UnsupportedVersion` | 版本字符串不受支持 |
| `UnknownMessageType` | 消息类型不在协议表中 |
| `FrameTooLarge` | 正文超过 64 KiB，分帧器须在新会话开始时重置 |
