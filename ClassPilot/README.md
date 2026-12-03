# ClassPilot · 智课中枢

Qt 应用程序开发课程设计第 29 题。ClassPilot 管理 3 间教室的 15 台虚拟设备，DeviceSimulator 独立产生状态和遥测，通过本机 TCP 通信。管理端提供单设备控制、场景联动、一次性定时、历史曲线、告警和原始报文查询。

## 运行 Release

1. 在 Release 目录中运行 `ClassPilot.exe`，再运行 `DeviceSimulator.exe`。
2. 在模拟器保持 `127.0.0.1:9000`，点“连接／重连”。总览显示上线设备和环境读数。
3. 设备中心可按教室、类型和状态筛选。选中设备后发送控制命令，等待 ACK。场景联动支持对未成功设备单独重试。
4. 模拟器的测试模式可触发断线、暂停心跳、丢弃下一条 ACK、非法 JSON 和越界遥测。选择“恢复选中设备”恢复。

Qt 和 MinGW 运行库随 Release 目录提供。管理端监听本机回环地址。端口占用时可为两端指定相同的 `--port`，模拟器也可以直接在窗口内编辑端口。初始部署由 ClassPilot 创建应用数据目录和 SQLite 文件，实测路径为 `%APPDATA%\ClassPilot\ClassPilot\classpilot.sqlite`。启动日志显示当前具体路径。若启用 `--database`，会使用指定的文件。

## 在 Qt Creator 构建

打开本目录的 `CMakeLists.txt`，选择 **Desktop Qt 6.11.1 MinGW 64-bit**。用 `Ctrl+B` 构建，在左下角切换 `ClassPilot` 或 `DeviceSimulator` 运行目标，按 `Ctrl+R` 启动。同一项目可以先启动管理端，再运行模拟器。

在 PowerShell 中可使用以下等效命令。Qt 6.11.1、MinGW GCC 13.1.0、C++17 和 CMake 3.30.5 已验证。

```powershell
$env:Path = 'E:/QT/6.11.1/mingw_64/bin;E:/QT/Tools/mingw1310_64/bin;' + $env:Path
$cmake = 'E:/QT/Tools/CMake_64/bin/cmake.exe'
& $cmake -S . -B build-mingw-release -G 'MinGW Makefiles' `
    '-DCMAKE_CXX_COMPILER=E:/QT/Tools/mingw1310_64/bin/g++.exe' `
    '-DCMAKE_PREFIX_PATH=E:/QT/6.11.1/mingw_64' '-DCMAKE_BUILD_TYPE=Release'
& $cmake --build build-mingw-release --parallel 4
& 'E:/QT/Tools/CMake_64/bin/ctest.exe' --test-dir build-mingw-release --output-on-failure
python tests/process_smoke.py build-mingw-release build-mingw-release/process-evidence
```

`process_smoke.py` 需要 Python 3 标准库，启动两份真实 EXE 并使用临时 SQLite。Windows Release 可通过 Qt 的 `windeployqt --release --no-translations` 收集运行依赖。保留 `platforms/qwindows.dll` 和 `sqldrivers/qsqlite.dll`。

## 工程入口

| 目录 | 用途 |
| --- | --- |
| `apps/monitor/` | 总览、Model/View、历史绘制与告警、日志和任务操作 |
| `apps/simulator/` | 异步 TCP 模拟器、可控故障注入 |
| `shared/` | 领域对象、UTF-8 JSON 行协议和日志 |
| `core/network/`、`core/services/` | TCP 会话、ACK、场景、调度及告警 |
| `core/database/` | SQLite 结构迁移、参数化数据访问 |
| `tests/` | 协议、SQLite、模拟器与视图测试，以及双进程回归 |

- [架构与技术基线](docs/architecture.md)
- [协议和报文格式](docs/protocol.md)
- [SQLite 数据库](docs/database.md)
- [系统验收记录](docs/test-results.md)
- [AI 辅助开发记录](docs/ai-usage-log.md)
- [演示及答辩步骤](docs/demo.md)
