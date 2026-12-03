# ClassPilot 阶段 0 决策记录

记录日期为 2026 年 12 月 3 日。以下决定用于阶段 1，实施以用户的阶段确认作为起点。

| 决策 | 选择 | 依据及验收 |
| --- | --- | --- |
| 工具链 | Qt 6.11.1 MinGW x64、GCC 13.1.0、C++17、CMake | 临时工程在 MinGW Makefiles 和 Ninja 下均通过真实构建与运行。MinGW Makefiles 匹配已有 Qt Creator Kit，作为主路线。MSVC Kit 同样通过探针，保留为备用。不同 Kit 分别使用独立构建目录 |
| 程序边界 | ClassPilot 和 DeviceSimulator 两个目标 | 管理端是桌面操作及数据入口。模拟器作为独立进程拥有设备状态，通过本机 TCP 与管理端通信 |
| 连接和消息 | 每设备一个连接，UTF-8 JSON 行协议，本机回环 | 15 台设备的规模可管理，支持指定设备独立断线和重连。command 的顶层字段按第 6.6 节示例处理，消息细则在阶段 2 用测试锁定 |
| 本地持久化 | Qt SQL 的 QSQLITE，文件放在 AppDataLocation | 两套 Kit 均实际写入磁盘并在另一条连接中读回数据。设备实时在线状态由当前会话确定 |
| UI 与趋势图 | Qt Widgets、Model/View、QPainter | Qt Widgets 已实际启动。现有 MinGW 模块目录未发现 Qt Charts，使用 Qt Gui 的绘制能力即可承载历史趋势 |
| 项目隔离 | 建议在既有 QtCourse 仓库使用 `codex/classpilot` 独立工作树 | 课程历史和各实验目录都已存在。计划将 ClassPilot 工程放在专用工作树的 `ClassPilot/`，在阶段 1 创建。GitHub 发布另以用户授权为准 |
| 分阶段验证 | 临时探针、骨架启动、协议单测、按阶段连通业务 | 阶段 0 仅有环境证据。阶段 1 的准入为用户明确确认，出口为两个目标可构建、可独立启动和正常退出 |

本阶段无项目代码提交。技术细节与复现命令见同目录的环境报告和架构说明。
