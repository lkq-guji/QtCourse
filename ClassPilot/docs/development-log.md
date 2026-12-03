# ClassPilot 开发记录

## 阶段 1 工程初始化与双程序最小骨架

2026 年 12 月 3 日，在用户确认后实施。环境为 Windows 11 x64、Qt Creator 20.0.0、Qt 6.11.1、MinGW 13.1.0、CMake 3.30.5。工程使用 C++17 和 MinGW Makefiles。

### 文件与设计

- `CMakeLists.txt` 定义 `ClassPilot` 和 `DeviceSimulator` 两个 GUI 目标，并配置 Qt Widgets、Network、Sql。两个入口各自创建 QApplication。
- `apps/monitor/main.cpp` 用 QListWidget 的行变更信号切换 QStackedWidget 的页面。状态栏显示软件模拟和服务初始状态。
- `apps/simulator/main.cpp` 用 QGroupBox 与 QFormLayout 展示连接状态和默认管理端地址。
- `shared/logging.cpp` 初始化两个程序的 Qt 日志格式。`shared/domain/` 与 `shared/protocol/` 用于阶段 2。
- `README.md` 记录 Qt Creator 和命令行启动方法，项目级 `.gitignore` 忽略构建、IDE 私有配置与运行产物。`docs/` 收录阶段 0 的环境、架构和决策记录。

### 实际构建

用本机 Qt 与 MinGW 的路径配置进程环境，再在工程目录运行：

```powershell
$env:Path = 'E:/QT/6.11.1/mingw_64/bin;E:/QT/Tools/mingw1310_64/bin;' + $env:Path
$cmake = 'E:/QT/Tools/CMake_64/bin/cmake.exe'
& $cmake -S . -B build-mingw-release -G 'MinGW Makefiles' `
    '-DCMAKE_CXX_COMPILER=E:/QT/Tools/mingw1310_64/bin/g++.exe' `
    '-DCMAKE_PREFIX_PATH=E:/QT/6.11.1/mingw_64' '-DCMAKE_BUILD_TYPE=Release'
& $cmake --build build-mingw-release --target ClassPilot DeviceSimulator --parallel 4
```

Qt Creator 打开同一 CMakeLists.txt，为该项目选择 Desktop Qt 6.11.1 MinGW 64-bit，配置 Debug，按 Ctrl+B 构建，逐个切换运行目标。

### 验收结果

| 检查 | 实际结果 |
| --- | --- |
| 命令行 Release | CMake 生成成功，两个目标构建成功，生成两份 EXE |
| Qt Creator Debug | 打开并配置项目成功，MinGW Kit 构建出两份 Debug EXE |
| 管理端窗口 | 在 Qt Creator 单独启动。初始为运行总览，点击设备中心后内容区标题随之切换。关闭窗口后 Qt Creator 报告正常退出 |
| 模拟器窗口 | 管理端关闭后单独启动模拟器，看到“未连接”和默认地址 127.0.0.1:9000。“应用程序输出”显示带进程名的启动日志。关闭窗口后 Qt Creator 报告正常退出 |
| 构建诊断 | CMake 报告没有 Vulkan 头文件，两个目标继续编译和链接成功 |

以上是环境及骨架验收。协议、数据库及设备业务用例将在其各自阶段运行。测试发生在开发环境，普通 Windows Release 部署验证留到阶段 10。

### AI 辅助与阶段交接

本阶段由 Codex 根据已确认的 CMake/MinGW 方案生成两个窗口和共享日志初始化，并通过命令行构建和 Qt Creator 实机操作检查结果。开发记录只引用实际执行的验证。

阶段 2 以本地 `codex/classpilot` 的阶段 1 提交为起点。经用户确认后，定义共享领域对象和协议版本 1.0，补齐 `docs/protocol.md`，用 Qt Test 验证正常帧、粘包与半包、超长帧及无效字段。


## 阶段 2 领域模型与协议库

2026 年 12 月 3 日，在用户确认后实施。沿用 Qt 6.11.1、MinGW 13.1.0、C++17 和 CMake 3.30.5。

### 文件与设计

- `shared/domain/models.h` 定义教室、设备、遥测、命令、命令结果、告警、场景、定时任务及枚举。
- `shared/protocol/message.h/.cpp` 定义协议 1.0 的八类载荷、公共字段、编码与解码。两个应用目标和测试链接同一个协议库。注册与事件补充字段规则，命令与 ACK 沿用课程规范给出的结构。
- `shared/protocol/json_line_framer.h/.cpp` 处理以 LF 或 CRLF 分隔的字节流。字节长度限制和 JSON 校验独立，连接层可以区分超长帧和单条报文错误。
- `tests/protocol_test.cpp` 通过 Qt Test 执行公开 API 验证。`docs/protocol.md` 记录字段、范围、错误码和实际实现对应的报文格式。

### 实际构建与验收

沿用阶段 1 的 PowerShell 环境，在两个独立构建目录分别运行同一组命令。`$build` 为 `build-mingw-release` 或 `build-mingw-debug`，`$mode` 为匹配的 `Release` 或 `Debug`。

```powershell
& $cmake -S . -B $build -G 'MinGW Makefiles' `
    '-DCMAKE_CXX_COMPILER=E:/QT/Tools/mingw1310_64/bin/g++.exe' `
    '-DCMAKE_PREFIX_PATH=E:/QT/6.11.1/mingw_64' "-DCMAKE_BUILD_TYPE=$mode"
& $cmake --build $build --parallel 4
& 'E:/QT/Tools/CMake_64/bin/ctest.exe' --test-dir $build --output-on-failure
& (Join-Path $build 'classpilot_protocol_tests.exe') -o "$build/protocol-qt-test.txt,txt"
```

| 检查 | 实际结果 |
| --- | --- |
| Release | 两个应用及协议测试目标构建成功，CTest 1/1，通过 |
| Debug | 两个应用及协议测试目标构建成功，CTest 1/1，通过 |
| Qt Test 明细 | 两种配置各 47 项通过、0 失败、0 跳过。计数含 14 个正常报文用例、26 个字段错误用例、5 个直接测试函数及初始化和清理 |
| 字节流边界 | 包含中文的消息逐字节输入，粘包和分片结果一致。恰好 64 KiB 的正文允许通过，超过上限时停止接收 |
| 报文校验 | 拒绝非法 JSON、无效 UTF-8、未知类型、字段缺失、类型错误与数据越界。坏 JSON 后的下一条有效帧仍能解码 |
| 已知环境提示 | CMake 仍提示没有 Vulkan 头文件。两种配置均成功完成 |

Qt Test 明细保存在各自构建目录的 `protocol-qt-test.txt`。本阶段以协议库和模拟读取的字节块验证为验收依据，双进程联调属于后续阶段。

### 阶段 3 前置条件

经用户确认后，按开发规范第 7 章与已定义的领域模型建立 SQLite 表结构、版本、索引及数据访问层。先做 3 个教室、15 台设备及四个场景的幂等初始化，再验证写入、查询、数据库错误提示及重新启动后的数据保留。
