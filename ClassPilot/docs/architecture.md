# ClassPilot 阶段 0 架构说明

## 产品边界

ClassPilot 是课程设计第 29 题的 Windows 桌面管理端。DeviceSimulator 是独立的 Qt Widgets 进程，产生 A101、A102、A103 三间教室共 15 台虚拟设备的真实 TCP 消息。每间包含投影仪、灯光、空调、窗帘、环境传感器。第一版范围按规范 F01–F09，定时控制先做一次性任务。界面明确标记软件模拟。

## 技术基线

C++17、Qt 6.11.1 MinGW 64-bit、CMake 3.30.5。使用 Qt 自带的 MinGW Makefiles 工具链匹配现有 Qt Creator Kit。UI 用 Widgets 和布局管理器，设备中心用 QTableView、QAbstractTableModel 和 QSortFilterProxyModel。趋势图采用 QPainter，按查询得到的温度、湿度和光照样本绘制。

| 边界 | 责任 |
| --- | --- |
| `apps/monitor` | 管理端入口、主窗口、导航和页面、表格模型 |
| `apps/simulator` | 模拟器入口、连接状态、每台虚拟设备与环境模型 |
| `shared/domain` 与 `shared/protocol` | 共享领域结构、JSON 序列化、字段校验和按行分帧 |
| `core/network` 与 `core/services` | 套接字会话、注册、状态、命令与 ACK、场景和调度 |
| `core/database` 与 `core/repositories` | SQLite 连接、版本、参数化数据写入和查询 |
| `tests`、`configs`、`docs` | 可复现测试、默认配置、架构和开发记录 |

## 数据链路

```text
DeviceSimulator.exe → TCP → ClassPilot.exe
虚拟设备 → 注册、心跳、遥测、状态 → 会话与协议层 → 服务层 → 模型与页面
                                                └──→ SQLite
管理端控制 → TCP 命令 → 虚拟设备执行 → ACK → 命令记录及界面结果
```

以 `127.0.0.1:9000` 为可配置默认值。使用异步 QTcpServer、QTcpSocket 和 QTimer，各会话维护独立接收缓冲区。计划每台虚拟设备一个连接，使指定设备可独立断开或重连。两端共用协议版本 1.0，采用紧凑 UTF-8 JSON 与 LF 分帧，单条 JSON 正文上限 64 KiB。连接后先注册，重连后重新注册并同步完整状态。默认遥测 3 秒、心跳 5 秒，连续 15 秒无有效设备消息判离线。

命令发出进入 pending，ACK 以设备 ID 和 command_id 匹配。默认为 3 秒超时，手动重试使用新 ID。设备状态由有效 ACK 或实际状态上报更新，命令结果则独立记录。场景按设备统计成功、失败及超时。一次性定时任务持久化触发标记与结果，避免重复轮询或重启后再次下发已触发任务。

SQLite 文件由 QStandardPaths::AppDataLocation 定位，以规范第 7 章的八张表为基础。初始化幂等，历史数据有查询范围。数据库可保存最近确认状态，设备是否在线由当前会话和心跳决定。Socket I/O 依赖事件循环。短 SQL 查询在连接所属线程完成，确有耗时任务时再独立处理。

## 协议中需明确的字段

第 6.2 节将 `payload` 列为通用字段，第 6.6 节的 command 示例将 `command` 和 `params` 放在顶层且省略 `payload`。阶段 0 采用按消息类型校验的解释，command 沿用示例的顶层字段，ACK 沿用示例的结果字段及状态 payload。阶段 2 将为八种消息分别写明必填字段、类型和示例，再以共享校验与 Qt Test 固化。现阶段仅记录口径。

## 阶段 1 实施与验收

1. 重新核对 QtCourse 的 main 和目标目录。按确认方案用专用分支 `codex/classpilot` 及独立工作树，项目落在该工作树的 `ClassPilot/`。将三份阶段 0 记录复制到项目的 `docs/`。
2. 创建根 CMake 工程、`ClassPilot` 与 `DeviceSimulator` 两个可执行目标。统一 C++17 和 Qt 模块配置、日志初始化，建立 `shared/` 基础目录。
3. 管理端提供主窗口和导航框架，模拟器提供独立主窗口和初始连接状态区域。补充 README 和工程级 .gitignore。
4. 用 Qt Creator 打开项目的 CMakeLists.txt，手动选 Desktop Qt 6.11.1 MinGW 64-bit。分别构建、启动、关闭两个目标。用以下命令行方式复核同一 CMake 工程。
5. 记录文件、构建输出、启动状态和实际 Git 记录。阶段 1 只验收骨架，协议与设备通信从后续阶段展开。

在未来的 `ClassPilot/` 目录执行以下命令。这里的绝对路径只用于本机命令，工程不硬编码 Qt 路径。

```powershell
$env:Path = 'E:/QT/6.11.1/mingw_64/bin;E:/QT/Tools/mingw1310_64/bin;' + $env:Path
$cmake = 'E:/QT/Tools/CMake_64/bin/cmake.exe'
& $cmake -S . -B build-mingw-release -G 'MinGW Makefiles' `
  '-DCMAKE_CXX_COMPILER=E:/QT/Tools/mingw1310_64/bin/g++.exe' `
  '-DCMAKE_PREFIX_PATH=E:/QT/6.11.1/mingw_64' '-DCMAKE_BUILD_TYPE=Release'
& $cmake --build build-mingw-release --target ClassPilot DeviceSimulator
```
