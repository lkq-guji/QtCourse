# ClassPilot · 智课中枢

Qt 应用程序开发课程设计，题库第 29 题。阶段 1 包含管理端与独立设备模拟器的启动骨架。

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
| `shared/` | 共用日志初始化，下阶段放入领域模型和协议 |
| `docs/` | 环境、架构决策和开发验收记录 |

两个目标的启动和退出日志使用相同格式，包含时间、进程名、级别、类别。Qt Creator 中可在“应用程序输出”查看。阶段 1 初始状态为“服务未启动”和“未连接”。协议按阶段 2 的计划接入。
