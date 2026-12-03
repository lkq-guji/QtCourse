# ClassPilot AI 辅助开发记录

使用 Codex 桌面开发环境阅读规范、实现代码并执行构建与测试。用户确认阶段和界面配色方向。下列验证由 Codex 实际执行。课程报告中的个人理解和解说仍需学生结合代码核对。

| Prompt 摘要 | AI 辅助事项 | 核对与验证 |
| --- | --- | --- |
| 严格按规范执行阶段 0 | 交叉检查本地 Qt Kit、编译器及 QSQLITE | CMake 临时探针写盘并重新连接读回 |
| 继续阶段 2 | 分出共享领域、消息解析与收包缓冲 | Qt Test 覆盖 UTF-8 半包、粘包、长度及字段错误 |
| 继续阶段 4，完成阶段 6 后暂停 | 建立真实 TCP 模拟和 Model/View | 各阶段提交，双进程脚本独立验证；阶段 7 草稿暂存 |
| 恢复执行并适当调整页面配色 | 完成 ACK 闭环和 SQLite 一次性调度；调整导航、按钮与状态色 | 比较实际 GUI 截图，通过错误 ACK、部分成功、重开去重与旧版本迁移测试 |

## 可复核问题

### 双进程脚本结束时无法清理 SQLite

阶段 5 首轮业务断言通过后，Windows 仍返回 WinError 32，临时数据库被占用。定位到 tests/process_smoke.py 中 Python SQLite 的上下文管理只处理事务，离开 with 后连接尚未关闭。改用 contextlib.closing 后，同一批双进程断言通过，两个应用正常退出并成功清理。

### 样式表变量名与 Qt 成员冲突

阶段 6 首次编译在 MonitorWindow 构造函数报 setStyleSheet(style) 无法转换函数类型。检查发现 style 与继承的 QWidget::style 同名，名称查找选中了成员。将变量改为 MonitorStyleSheet 后重新编译，Qt Widgets 视图测试和运行截图确认样式成功加载。
