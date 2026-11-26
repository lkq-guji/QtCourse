# 实验三　Qt SQL 诊疗信息管理

刘楷钦 · 2024414290221 · 软件工程2班

## 在 Qt Creator 中运行

1. 用“文件 → 打开文件或项目”选择 `clinic/clinic.pro`。
2. 选择 Desktop Qt 6.11.1 MinGW 64-bit，点击“配置项目”，按 Ctrl+R。
3. 使用演示账户 `admin` 和密码 `123456` 登录，也可以在登录页注册。项目内的数据均为虚构教学样例。

首次运行会创建 SQLite 数据库并写入演示记录。Windows 默认数据库在 `%LOCALAPPDATA%\QtCourse\QtCourseClinic\clinic.sqlite`。以后启动继续使用这份数据。如需独立测试库，可在 Qt Creator 的运行环境中设置 `QTCOURSE_CLINIC_DB` 为新的文件路径。Navicat 可用“SQLite → 现有的数据库文件”打开同一文件。表结构保存在 `clinic/schema.sql`。

## 从一次修改看数据流

1. 患者管理页的 QTableView 显示 QSqlQueryModel 的查询结果。搜索框支持按姓名、身份证号和手机号查找，留空显示全部。
2. 双击一行，或选中再点“修改”。程序使用该行隐藏的 UUID 读取患者记录，编辑页中的控件显示对应字段。
3. 点“保存”，数据库层校验输入，以同一事务更新患者和操作日志。提交成功后，界面重新查询数据库。患者的 UUID 和创建时间保留。
4. 科室和医生各有增删改查页面。在医生表中双击“所属科室”，自定义代理显示科室下拉框，选中后按 Enter 将科室主键写回。日志页支持按用户名或事件文字过滤。

## 源码导航

| 文件 | 可以学习的内容 |
| --- | --- |
| clinic/database.cpp、schema.sql | 建表、外键、按出生日期计算年龄、带参数查询、事务和登录校验 |
| clinic/window.cpp | QStackedWidget 页面切换、代码化工具栏、患者查询与编辑 |
| clinic/directory.cpp | 医生和科室的维护、科室编辑代理、日志查询 |
| tests/tests.cpp | Qt Test 界面操作、独立数据库连接、异常测试和回归断言 |

## 运行测试

在 Qt Creator 打开 `tests/tests.pro`，选择相同的 Kit 并运行。测试使用临时数据库。覆盖正确和错误凭据、注册、空筛选、必填与唯一约束、修改后重开、确认或取消删除、操作日志事务回滚和医生科室下拉编辑。Windows 11、Qt 6.11.1、MinGW 13.1.0 的 Release 实测结果为 9 项通过，含初始化和清理。

录屏时请按本地提交目录中的《实验三录屏流程》连续演示。
