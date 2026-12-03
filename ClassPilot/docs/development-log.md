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

## 阶段 3 SQLite 数据持久化

2026 年 12 月 3 日，在用户确认后实施。沿用 Windows x64、Qt 6.11.1、MinGW 13.1.0、C++17 和 CMake 3.30.5。

### 代码和结构

- `core/database/database.h/.cpp` 管理 QSQLITE 命名连接、路径、事务、错误报告、版本和初始化数据。
- `core/database/schema.h` 定义八张表、主键、外键和查询索引。
- `core/database/repository.h/.cpp` 提供带参数绑定的写入和读取，将数据库行转换为领域对象。历史接口按时间范围查询且有返回量上限。
- `shared/domain/device_type.h` 统一协议和数据库对设备类型的字符串映射，沿用阶段 2 的报文格式。
- 管理端入口打开持久化文件，在状态栏反馈数据库就绪。初始化失败会显示错误和数据库位置。
- `tests/database_test.cpp` 使用 Qt Test 和 QProcess 验证数据访问及不同进程之间的持久化。

### 实际构建和验收

沿用阶段 2 的命令行环境和独立构建目录，分别对 Debug 和 Release 执行 `cmake -S . -B $build` 配置、`cmake --build $build --parallel 4` 构建、`ctest --test-dir $build --output-on-failure`。通过 `classpilot_database_tests.exe -o 数据库日志路径,txt` 和 `classpilot_protocol_tests.exe -o 协议日志路径,txt` 留存明细，日志在对应构建目录。管理端用 Release 版实际启动。

| 检查 | 实际结果 |
| --- | --- |
| CMake 两种配置 | Debug、Release 均生成两个应用，CTest 各 2/2 通过 |
| Qt Test 明细 | 数据库 9 项通过、协议 47 项通过，各含初始化与清理。无失败或跳过 |
| 实际应用数据库 | 管理端显示数据库就绪，日志指出 `%APPDATA%\ClassPilot\ClassPilot\classpilot.sqlite`，正常关闭返回 0 |
| 数据库内容 | 只读核对实际文件，版本为 1，3 间教室、15 台设备、4 个预置场景，遥测表为空。SQLite `quick_check` 返回 `ok` |
| 重开与数据保留 | 重开后种子数量不变，已编辑的教室名称和最近设备状态保留。另一读取进程在写入进程退出后读回已保存的遥测 |
| 错误与约束 | 拒绝无效路径、较新版本、跨教室错误关联、越界湿度、重复命令 ID 和重复结果。预设同名表触发初始化失败，回滚后仅保留原表 |
| 缺驱动提示 | 在独立临时目录运行同一管理端，仅提供 Windows 平台插件。观察到“数据库初始化失败”弹窗，指出 QSQLITE 驱动与数据库位置 |
| 环境提示 | Vulkan 头文件提示仍出现，构建和测试通过 |

数据库就绪状态证明管理端能打开持久化文件。遥测持久化证据来自隔离测试库。四个预置场景现在作为数据保存，场景下发、定时触发和设备联调分别在后续阶段验收。

### 阶段 4 前置条件

经用户确认后，实现独立模拟器的本机 TCP 连接。复用协议库和稳定设备编号，模拟 15 台设备的注册、心跳和遥测，验证可复现的断线、停发心跳和 ACK 异常流程。

## 阶段 4 独立模拟器

新增 apps/simulator/simulator.h/.cpp、共享教室与设备定义，以及模拟器测试。模拟器有 15 个异步 TCP 会话，每个独立注册、重连、报告心跳。环境传感器根据同教室空调目标温度、灯光亮度和窗帘开度更新读数。测试模式支持指定设备断开、暂停心跳和遥测、丢弃下一条 ACK、发送非法 JSON 或越界遥测，以及恢复。地址限定为本机回环。

使用既有 MinGW Release 构建目录执行 CMake 构建与 CTest，3/3 通过。独立 DeviceSimulator.exe 连接 Qt Test 中的临时服务，验证 15 个注册、心跳、遥测及投影仪命令 ACK。第二组用同一模拟器组件验证故障恢复和灯光影响照度。阶段 5 接入 ClassPilot 管理端。

## 阶段 5 管理端 TCP 接入

新增 DeviceServer。管理端绑定本机回环，按连接维护分帧、身份、双向序号及心跳期限。使用 SQLite 中的设备登记表校验注册，状态与遥测经校验后保存，连接断开和心跳超时使设备转为离线。管理端状态栏显示实际在线数。

Release 构建与 CTest 3/3 通过。运行 tests/process_smoke.py，独立启动两个 EXE，在临时 SQLite 中验证 15 台注册、3 台传感器写入遥测、15 台断开、分片注册、非法 JSON 和重新注册。首次测试业务断言已过，但 Windows 拒绝清理 SQLite 文件，追溯到 Python 连接上下文只处理事务而没有关闭连接。改用 contextlib.closing 后，双进程脚本以 0 退出。保留原始报文及日志。

## 阶段 6 主界面与设备 Model/View

新增 MonitorWindow、DeviceTable 与 DeviceFilter。总览展示教室、设备、在线、离线及实测环境摘要。教室卡片能进入已筛选的设备列表，设备中心有昵称、ID、类型、房间、状态和详情，使用同一个 QAbstractTableModel 接收信号并更新行。通信页显示实际收发。布局采用 QStackedWidget 和 Qt 布局。

第一次编译提示 setStyleSheet(style) 无法解析，因继承的 QWidget::style 与变量同名。样式表改名 MonitorStyleSheet 后重建通过。Release CTest 4/4，通过 Qt Widgets 实例、实时 TCP 设备模型、关键字筛选、断线更新及 910×590 布局的验收测试。

## 阶段 7 设备控制和场景应答

恢复阶段 7 草稿，完成单设备控制、场景编排与失败设备重试。命令先持久化待处理记录，再发送到在线设备，按设备 ID 和 command_id 匹配 ACK。每设备一次处理一条指令，跨设备并行。离线、拒绝和超时独立展示，成功时以 ACK 确认属性。管理端与模拟器统一采用墨蓝导航、靛紫主操作和低饱和底色，状态用文字及绿、琥珀、玫红区分。

Release 构建通过，CTest 4/4。Qt Widgets 测试通过真实回环 TCP 点击投影仪开启，并验证等待、成功、设备属性更新。用模拟器主动断开灯光、丢弃窗帘下一条 ACK，场景汇总显示 2 成功、1 失败、1 超时。窗帘单独重试成功，数据库中两次命令的 ID 不同，结果分别为超时和成功。

## 阶段 8 定时任务、历史、告警及通信日志

新增 Operations、一次性任务持久认领和结果记录，SQLite 由版本 1 事务迁移到版本 2。定时任务页面支持添加、启停、删除。历史曲线按传感器和时间从 SQLite 查询，使用 QPainter 分别绘制温、湿、照度。告警按设备和类别对未处理项去重，支持确认及备注。日志按时间、设备、方向、类型筛选，选中一行查看原始报文。

Release 构建与 CTest 4/4。界面测试验证定时任务完成后存有六条命令，重新打开数据库并启动调度不会产生第二批命令。指定设备暂停后心跳逾时离线，恢复后重新上线。连续发送两次越界遥测仅产生一个未处理越界告警，告警确认后状态变化。历史曲线读取实际样本，筛选 ACK 后列表可见同一命令的 command_id。

## 阶段 9 系统验收与边界修复

Release 与 Debug 各完成 CTest 4/4。双进程 tests/process_smoke.py 以 0 退出。视图测试另外运行 6 项检查（含初始化与清理），生成图 1–5。增加老版本数据库迁移、错误设备与错误编号 ACK、重复 ACK 的回归断言。将越界传感器标记为异常，后续有效遥测恢复在线，避免把异常计入离线指标。教室快捷入口会清除无关的设备筛选。

真实失败与修复见 docs/ai-usage-log.md。用例与证据索引见 docs/test-results.md。

## 阶段 10 Release 与交付

使用 Qt 6.11.1 的 windeployqt 部署两个 Release EXE，核对 qwindows、QSQLITE 与 MinGW 运行库。从仅含 Windows 系统目录的 PATH 启动打包产物，双进程脚本实际通过 15 台注册、3 路遥测入库、断线、分片注册、非法 JSON 处理及重连。验收发生在本机隔离运行环境，未使用第二台 Windows 设备。

以实际运行程序采集 5 张验收截图和 183.8 秒连续演示。视频保留真实界面、命令与独立模拟器交互及步骤字幕，课程要求的本人解说需学生配录。Word 报告按学校模板排版并引用运行证据。将 Release、证据材料、源码和报告在本地交付。
