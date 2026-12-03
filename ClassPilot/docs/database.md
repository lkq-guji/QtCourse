# ClassPilot SQLite 数据层

## 文件位置

管理端调用 `QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)`，在返回目录下打开或创建 `classpilot.sqlite`。当前 Windows 机器实测为 `%APPDATA%\ClassPilot\ClassPilot\classpilot.sqlite`。管理端启动日志会显示完整路径。数据库由管理端持有，模拟器与数据库之间的业务链路以后通过 TCP 接入。

## 初始化与版本

`Database::open()` 检查 QSQLITE 驱动与目标路径。连接启用外键，等待数据库锁的上限为 3 秒。初始化使用 `BEGIN IMMEDIATE`，在读取版本之前取得写锁。

- 新文件从 `PRAGMA user_version=0` 初始化为 1。建表、索引、种子数据及版本更新在同一事务内提交。
- 版本 1 检查八张表是否存在，保留表内数据。测试修改了已有教室名称，重新打开后名称和记录数保持一致。
- 版本 2 增加任务状态、结果与未处理告警索引。原有版本 1 文件经过事务迁移，保留教室、遥测和历史记录。
- 遇到未知版本、建表冲突或损坏数据文件时，管理端报告错误。初始化失败时回滚已经执行的 DDL 和写入。
- 跨进程测试使用临时磁盘文件，写入进程退出后再启动独立读取进程。应用数据库不包含测试遥测。

## 表与数据访问

| 表 | 阶段 3 用途 |
| --- | --- |
| `classrooms` | 保存 A101、A102、A103 三间教室 |
| `devices` | 每间五台设备，记录最近确认的设备状态和最后活跃时间 |
| `telemetry_records` | 保存时间、温度、湿度、光照及 JSON |
| `command_records` | 命令 ID 唯一，先记录待处理，再写入一次最终结果 |
| `scenes` | 保存上课、下课、多媒体、自习四个预置场景的动作，动作名与协议一致 |
| `schedules` | 保存一次性任务配置、启用状态、原子认领时间和执行结果 |
| `alarms` | 保存告警信息及已确认的时间和备注 |
| `communication_logs` | 保存通信方向、类别、原始内容与结果，可记录未登记来源 |

设备记录使用教室外键。遥测、命令及告警使用设备与教室的组合外键，避免把设备数据保存到错误的教室下。通信日志保留未登记设备的原文，设备与教室编号可空。

建表与索引见 `core/database/schema.h`。数据访问在 `core/database/repository.cpp`，绑定输入值执行 SQL。历史查询需要起止时间，支持按教室和设备筛选，每次最多返回 1000 条。时间统一保存为带毫秒的 UTC 文本，历史按时间倒序，同一时间以内按主键倒序。数据库记录的最近状态与程序运行时在线状态各有含义，重开后读出的设备从离线状态开始。

## 验证入口

在 README 所述的 Qt MinGW 环境中运行：

```powershell
& $cmake --build build-mingw-release --target classpilot_database_tests
& 'E:/QT/Tools/CMake_64/bin/ctest.exe' --test-dir build-mingw-release -R '^classpilot_database$' --output-on-failure
```

`tests/database_test.cpp` 使用隔离的临时目录，验证种子数据、过滤查询、约束、事务回滚及跨进程持久化。测试文件由 Qt 的临时目录管理。
