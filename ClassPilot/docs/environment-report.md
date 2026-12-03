# ClassPilot 阶段 0 环境检查报告

检查日期为 2026 年 12 月 3 日，时区为 Asia/Shanghai。

## 范围与结论

完整阅读《ClassPilot_智课中枢_Codex分阶段开发规范.md》全部 14 章。第 10 章的阶段 0 是本次执行范围，第 1 至 9 章及其后的实施、验证与交付要求作为设计输入。冻结 Windows x64、Qt 6.11.1、MinGW 13.1.0、C++17、CMake 与 MinGW Makefiles。Ninja 也通过探针，可用于命令行构建。进入阶段 1 须由用户确认。

## 仓库与目录

- Codex 当前目录为 `C:/Users/LKQ/.codex/worktrees/experiment02-texteditor/QT`，分支为 `codex/experiment02-texteditor`，HEAD 为 `523302d`，状态清洁。
- 规范在 `C:/Users/LKQ/Desktop/major/dasan/QT`，该目录已是 QtCourse 仓库的主工作树，分支为 `main`，HEAD 为 `da8fcc8`。本地跟踪引用和 `git ls-remote` 返回的远端 `main` 均指向 `da8fcc8`。
- `main` 无已跟踪改动，有未跟踪的规范、2026 秋季课程设计材料、实验 2 提交目录和实验 3 提交目录。原有实验还在各自的工作树中。
- 桌面 Qt 目录下未发现 ClassPilot 工程目录。检查时本地与 origin 均无 ClassPilot 分支。
- 只新增本报告、架构说明和决策记录。现有仓库规则忽略根目录的 `docs/`，这三份记录目前作为本地交付。阶段 1 将在专用工作树中把它们纳入 ClassPilot 工程。阶段 0 无 Git 提交和推送。

## 工具链

| 项目 | 实测或查验结果 |
| --- | --- |
| Windows | Windows 11 家庭中文版 x64，Build 26100 |
| Qt Creator | 20.0.0。安装目录 `E:/QT/Tools/QtCreator/bin`。用独立临时设置目录启动后，进程加载了 Windows 平台、Core、ProjectExplorer、QtSupport 和 CMakeProjectManager 插件。已读取现有 Kit 配置，阶段 1 再在界面中打开实际工程并构建 |
| 已配置的 Kit | Desktop Qt 6.11.1 MinGW 64-bit 和 Desktop Qt 6.11.1 MSVC2022 64bit。MinGW Kit 的 CMake 生成器为 MinGW Makefiles，Qt Creator 默认选中的 Kit 当前为 MSVC |
| Qt / MinGW | `E:/QT/6.11.1/mingw_64`，qmake 报告 Qt 6.11.1。CMake 检测 GNU C++ 13.1.0，目标为 x86_64 |
| Qt / MSVC | `E:/QT/6.11.1/msvc2022_64`，VS 2022 17.14.7，CMake 检测编译器 19.44.35211.0。使用 `D:/VS/VC/Auxiliary/Build/vcvars64.bat` 在探针子进程初始化 |
| CMake / 构建工具 | CMake 3.30.5、Ninja 1.12.1、GNU Make 4.2.1，均可执行 |
| Qt 运行模块 | Widgets、Network、Sql、Test 的 CMake 目标已成功链接并运行。Windows 平台插件已加载 |
| SQLite | 两套 Qt 均能加载各自的 `plugins/sqldrivers/qsqlite.dll`。`QSQLITE` 运行时自报 SQLite 3.53.0 |
| Git | 2.54.0.windows.1。QtCourse 可通过 SSH 读取远端引用，当前仓库已能读取 Git 提交身份配置 |
| 部署与图表 | MinGW Qt 自带 `windeployqt.exe`。MinGW Qt 的 CMake 模块目录中未发现 Qt6Charts，历史图表选用 QPainter |
| 默认服务端口 | 检查时未发现 TCP 9000 的监听记录。探针使用系统分配的本机回环端口，避免影响已有服务 |

## 实际构建与测试

探针源码和各 Kit 的构建目录位于 `C:/Users/LKQ/AppData/Local/Temp/ClassPilot-phase0-1796267890116`。Qt 运行库和编译器只加入探针进程的 PATH。

| 配置 | 结果 |
| --- | --- |
| MinGW + MinGW Makefiles，Release | CMake 配置、构建通过，CTest 1/1 通过 |
| MinGW + Ninja，Release | CMake 配置、构建通过，CTest 1/1 通过，独立 Qt Test 日志 5 项通过，含初始化和清理 |
| MSVC + Ninja，Release | CMake 配置、构建通过，CTest 1/1 通过，独立 Qt Test 日志 5 项通过，含初始化和清理 |

三个实际检查项为：

1. **Widgets。** 用 Windows 平台插件实际显示并关闭一个 QLabel 窗口。编译期校验 C++17。
2. **Network。** QTcpServer 监听本机回环的临时端口，QTcpSocket 发送 UTF-8 JSON 行，服务端核对收到的字节并返回一行，客户端核对回复。
3. **Sql。** 用 QSQLITE 打开临时磁盘文件，在事务中执行参数化 INSERT。关闭写连接后重新打开该文件，读回对应值。系统其余数据库未参与测试。

执行的核心命令如下。变量角色为 `$probe` 指向上述临时源码，`$build` 指向独立构建目录。

```powershell
$cmake = 'E:/QT/Tools/CMake_64/bin/cmake.exe'
$ctest = 'E:/QT/Tools/CMake_64/bin/ctest.exe'
$env:Path = 'E:/QT/6.11.1/mingw_64/bin;E:/QT/Tools/mingw1310_64/bin;' + $env:Path
& $cmake -S $probe -B $build -G 'MinGW Makefiles' `
  '-DCMAKE_MAKE_PROGRAM=E:/QT/Tools/mingw1310_64/bin/mingw32-make.exe' `
  '-DCMAKE_CXX_COMPILER=E:/QT/Tools/mingw1310_64/bin/g++.exe' `
  '-DCMAKE_PREFIX_PATH=E:/QT/6.11.1/mingw_64' '-DCMAKE_BUILD_TYPE=Release'
& $cmake --build $build
& $ctest --test-dir $build -V
```

Ninja 配置使用 `-G Ninja` 和 Qt 自带的 `ninja.exe`。MSVC 配置在已初始化的 x64 子进程中使用 `cl.exe` 和 MSVC 版 Qt。独立运行时用 `qt_environment_probe.exe -o 日志路径,txt` 记录各项结果。仓库检查使用 `git status --short --branch`、`git worktree list`、`git ls-tree --name-only HEAD`、`git log -1`、`git remote -v` 和 `git ls-remote`。

## 遗留验证

- 两套 CMake 配置均报告 Vulkan 头文件缺失。探针构建和运行完成，已选的 Widgets、QPainter 方案不依赖 Vulkan。
- Qt Creator 已验证安装、Kit 配置和主要插件加载。用日常设置打开实际项目、构建和运行两个目标属于阶段 1 的验收，届时在项目中显式选择 MinGW Kit。
- 两进程业务联调、设备协议、调度、真机或无 Qt 环境部署以及规范第 11 章功能测试均未执行。探针通过仅证明本机工具链及 Qt 模块可用。
