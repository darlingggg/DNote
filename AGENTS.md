# DNote 开发指南

本指南适用于仓库根目录及其子目录。

## 项目定位

DNote 是轻量、离线可用的桌面便签应用。`note-pure` 用同一套源码维护 **Windows 10/11 和 Linux X11** 两个平台，两端同等优先，分别构建和分发。每张便签有独立窗口，用户可以同时打开多张便签，在桌面、屏幕边缘收纳条和便签库之间切换。

- 保留富文本编辑、图片与附件、自动保存、便签库、Markdown 导入导出、提醒、托盘、全局快捷键和单实例功能。
- 便签和设置保存在本机。不要引入 AI 助手、记忆提取、模型调用、云同步、账号依赖或遥测，不要上传便签内容。
- 关注启动速度、多窗口内存占用和输入响应。Linux 当前支持 X11，保留未来适配 Wayland 的空间。

## 当前代码从哪里看

当前版本使用 **C++17、Qt 6 Widgets、系统 WebView、React、SQLite 和 CMake**。日常修复沿用现有实现。先看 [用户文档](docs/README.md) 了解行为，再对照 [构建配置](CMakeLists.txt) 和相关测试确认实现。

| 任务 | 入口 |
| --- | --- |
| 启动、命令行、单实例、托盘 | `src/main.cpp`、`src/app/` |
| 便签生命周期、提醒调度、Markdown 传输 | `src/controller/NoteManager.cpp`、`ReminderScheduler.cpp`、`MarkdownTransfer.cpp` |
| 便签模型、SQLite 读写、设置、数据路径 | `src/model/`、`src/util/Paths.cpp` |
| 便签窗口、富文本、便签库、边缘收纳 | `src/ui/NoteWindow.cpp`、`NoteEditor.cpp`、`LibraryWindow.cpp`、`DockRail.cpp` |
| 系统集成 | `src/platform/` 定义接口，`windows/` 和 `linux/` 子目录分别实现 |
| 回归测试和打包 | `tests/tst_*.cpp`、`scripts/package-windows.ps1`、`scripts/package.sh` |

## 双平台开发规则

1. 共用业务逻辑只写一份。涉及窗口置顶、拖动、边缘吸附、全局快捷键、托盘或通知时，先检查两端的实现。新增系统能力时在 `src/platform/` 定义接口，由 CMake 按平台选择源文件和依赖。
2. 数据和配置路径统一通过 `Paths` 获取。保留既有 SQLite 数据库、旧版 JSON 迁移、附件关联、设置和历史富文本的读写兼容性。迁移测试使用临时目录和样例数据，避免操作用户的真实便签。
3. 区分隐藏、收纳、入库和删除。临时收纳保留内存中的编辑内容，不触发磁盘保存，也不改变入库状态。保留约 500 ms 的自动保存防抖和 `Ctrl+S` 立即保存。全局快捷键默认使用 `Alt+1/2/3`，`Ctrl+I` 用于编辑器斜体。
4. 功能改动同步补充回归测试。用户可见行为、依赖或构建方式变化时更新 [用户文档](docs/README.md) 和相关开发说明。平台差异要明确记录，避免把某个平台的能力当作两端都支持。

## 界面架构

当前默认构建 React 与系统 WebView。页面入口为 `web/src/main.tsx`，通信入口为 `web/src/bridge/host.ts` 和 `src/ui/WebSurface.cpp`。详见 [跨平台架构](docs/跨平台改造架构指导.md)。

- Windows 和 Linux 共用 **React + TypeScript + Vite** 前端。Windows 使用 WebView2，Linux X11 使用 WebKitGTK 4.1，分别通过 `src/platform/WebView.h` 在现有 Qt 窗口内加载同一份本地构建产物。C++ 继续负责便签管理、SQLite、附件和提醒，托盘、全局快捷键和窗口系统集成沿用 `src/platform/` 的分层。
- JavaScript 和 C++ 通过每个页面独立的 JSON 消息通道传递命令、结果、错误和事件。只向内嵌页面开放必要的命令，禁止加载外部页面。
- CMake 按平台选择系统 WebView 后端。Windows 包静态链接 WebView2 Loader，要求系统提供 WebView2 Runtime。Linux deb 声明 WebKitGTK 运行依赖。验证发布包能在未安装 Node.js、未启动开发服务器的环境中离线打开。
- 先在两端验证单张便签的打开、编辑、保存和重新加载，再迁移其他窗口。对照旧版验证中文输入法、历史 HTML、图片、待办列表和撤销重做，并测量打开 1、5、10、20 张便签时的启动耗时及应用与系统 WebView 子进程的总内存占用。

## 构建与验证

从仓库根目录执行。当前需要 CMake 3.21+、Node.js 22.12+、npm、Qt（Windows 6.5+，Linux 6.4.2+，含 Widgets、Gui、Core、Network、Sql、Svg、Test、Qt Image Formats）和 QSQLITE 驱动。两端分别使用独立的构建目录。

### Windows 10/11

使用 MSVC 2022 x64 和 WebView2 Runtime。在 PowerShell 中将 `$Qt` 替换为本机 Qt 安装目录。

```powershell
$Qt = "C:\Qt\6.8.3\msvc2022_64"
cmake -S . -B build-win -G "Visual Studio 17 2022" -A x64 "-DCMAKE_PREFIX_PATH=$Qt"
cmake --build build-win --config Debug --parallel
$env:PATH = "$Qt\bin;$env:PATH"
ctest --test-dir build-win -C Debug --output-on-failure
.\build-win\Debug\DNote.exe --smoke-test -platform windows
```

### Linux X11

另需 Ninja、Qt DBus、X11 开发库、pkg-config、libwebkit2gtk-4.1-dev 和 xvfb。

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
ctest --test-dir build --output-on-failure
xvfb-run -a env QT_QPA_PLATFORM=xcb ./build/DNote --smoke-test
```

### 交付前检查

- 在可用平台上运行相关测试、完整 CTest 和冒烟测试，确认输出 `SMOKE OK`。`tst_tray` 仅在 Linux 构建。若有平台无法验证，交付时列出未验证项。
- 修改桌面集成时，在对应的真实桌面会话中验证受影响的行为，如多窗口焦点、置顶、收纳、托盘、全局快捷键和提醒。离屏测试无法覆盖这些系统交互。
- 提交前检查 `git status` 和 `git diff --check`。只包含本次任务相关文件，保留用户已有改动，不提交本地构建产物、依赖目录或用户数据。
