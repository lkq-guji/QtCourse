# ClassPilot · 智课中枢

Qt 应用程序开发课程设计，题库第 29 题。项目包含管理端、独立设备模拟器和共享协议库。

## 用 Qt Creator 打开

1. 选择“文件 → 打开文件或项目”，打开本目录的 `CMakeLists.txt`。
2. 选择 **Desktop Qt 6.11.1 MinGW 64-bit**，点击“配置项目”。
3. 用 `Ctrl+B` 构建。点击左下角 Kit 与运行目标选择器，切换到 `ClassPilot` 或 `DeviceSimulator`，然后用 `Ctrl+R` 启动。
4. 管理端可切换左侧导航。模拟器可查看初始连接状态。各窗口可独立启动与关闭。

## 用命令行构建

使用支持 C++17 的 Qt 6 Desktop Kit。以下 PowerShell 示例使用本机阶段 0 验证过的 Qt 6.11.1 MinGW。命令从包含本 README 的目录运行。

```powershell
$env:Path = 'E:/QT/6.11.1/mingw_64/bin;E:/QT/Tools/mingw1310_64/bin;' + $env:Path
$cmake = 'E:/QT/Tools/CMake_64/bin/cmake.exe'
& $cmake -S . -B build-mingw-release -G 'MinGW Makefiles' `
    '-DCMAKE_CXX_COMPILER=E:/QT/Tools/mingw1310_64/bin/g++.exe' `
    '-DCMAKE_PREFIX_PATH=E:/QT/6.11.1/mingw_64' '-DCMAKE_BUILD_TYPE=Release'
& $cmake --build build-mingw-release --target ClassPilot DeviceSimulator
.\build-mingw-release\ClassPilot.exe
.\build-mingw-release\DeviceSimulator.exe
```

## 工程入口

| 目录 | 用途 |
| --- | --- |
| `apps/monitor/` | 管理端窗口与导航 |
| `apps/simulator/` | 设备模拟器窗口与初始连接状态 |
| `shared/` | 日志初始化、领域模型和协议库 |
| `docs/` | 环境、架构决策和开发验收记录 |

两个目标的启动和退出日志使用相同格式，包含时间、进程名、级别、类别。Qt Creator 中可在“应用程序输出”查看。阶段 1 初始状态为“服务未启动”和“未连接”。管理端启动时显示数据库就绪状态，设备 TCP 连接将在后续阶段接入。


## 协议测试

管理端与模拟器共用协议库。报文字段和示例见 [协议说明](docs/protocol.md)。在同一 PowerShell 环境中完成 CMake 配置后，可以单独构建并运行协议测试：

```powershell
& $cmake --build build-mingw-release --target classpilot_protocol_tests
& 'E:/QT/Tools/CMake_64/bin/ctest.exe' --test-dir build-mingw-release -R '^classpilot_protocol$' --output-on-failure
```

## 数据库

管理端首次启动时自动创建 SQLite 文件并初始化教室、设备和预置场景。Windows 上实测路径为 `%APPDATA%\ClassPilot\ClassPilot\classpilot.sqlite`。以“应用程序输出”中的 `SQLite database ready` 路径为准。数据库结构与验收方式见 [SQLite 数据层](docs/database.md)。

单独运行数据库测试：

```powershell
& $cmake --build build-mingw-release --target classpilot_database_tests
& 'E:/QT/Tools/CMake_64/bin/ctest.exe' --test-dir build-mingw-release -R '^classpilot_database$' --output-on-failure
```
