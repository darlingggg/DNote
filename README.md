# DNote

DNote 是桌面便签应用 DSticky 的跨平台复刻，支持 Linux X11（DDE/SNI）和 Windows 10/11，使用 C++17、Qt 6 Widgets、系统 WebView 和 React 编写，便签数据全部保存在本机。

## 快速开始

两端共用 React + TypeScript 界面。请安装 Node.js 22.12+、npm 和对应平台的系统 WebView。首次构建会按 `web/package-lock.json` 安装依赖。发布包内嵌页面，运行时无需 Node.js 或开发服务器。详见 [用户文档](docs/README.md)。

### Linux

使用 X11、WebKitGTK 4.1、Qt 6.4.2+ 和 Qt Image Formats。Ubuntu 24.04 的依赖安装命令见[构建说明](docs/README.md#linux)。在同一份源码上构建两端时，各自使用独立的构建目录。

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
./build/DNote
```

### Windows

依赖 WebView2 Runtime、MSVC 2022 64-bit、Qt 6.5+（含 Qt Image Formats 和 QSQLITE 驱动）和 CMake 3.21+。在 PowerShell 中执行：

```powershell
cmake -S . -B build-win -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH "<Qt>/msvc2022_64"
cmake --build build-win --config Debug
.\build-win\Debug\DNote.exe
```

功能说明、测试、Linux deb 打包、Windows 便携包与 NSIS 离线安装包、数据位置和平台差异见 [docs/README.md](docs/README.md)。

## 项目结构

`note-pure` 的 Windows 和 Linux 版本共用 [程序入口](src/main.cpp)、[前端页面](web/src/) 和 [便签业务逻辑](src/controller/)。系统适配代码分别在 [src/platform/windows/](src/platform/windows/) 和 [src/platform/linux/](src/platform/linux/)。

```text
.
├── src/                     C++ 桌面应用
│   ├── main.cpp             程序入口和命令行参数
│   ├── app/                 应用生命周期、单实例、托盘和启动冒烟测试
│   ├── controller/          便签管理、提醒调度、Markdown 导入导出
│   ├── model/               便签模型、SQLite、附件和偏好设置
│   ├── platform/            系统能力的公共接口
│   │   ├── windows/         Win32 和 WebView2
│   │   └── linux/           X11、D-Bus 和 WebKitGTK
│   ├── ui/                  Qt 窗口、原生控件、桌面交互和 WebView 消息处理
│   └── util/                本地数据、配置和缓存的路径解析
├── web/                     React + TypeScript 前端、npm 依赖清单和 Vite 配置
│   ├── index.html           本地页面入口
│   └── src/                 两端共用的前端模块
├── resources/               字体、图标和 Qt 资源清单 dnote.qrc
├── data/                    Linux 桌面入口 dnote.desktop 和应用图标
├── scripts/                 构建发布包、生成安装程序和验证安装
├── cmake/                   前端构建、系统 WebView 依赖和版本头文件模板
├── tests/                   Qt Test 回归测试
├── docs/                    使用说明、架构设计和第三方许可证
├── CMakeLists.txt           构建目标、平台选择和测试注册
└── AGENTS.md                仓库开发与验证约定
```

### 前端模块

[web/src/main.tsx](web/src/main.tsx) 接收宿主的初始化消息，选择便签、便签库或设置页面，并分发后续事件。页面组件和专用样式放在同一模块内。

| 目录 | 职责 | 主要文件 |
| --- | --- | --- |
| [note/](web/src/note/) | 单张便签、编辑状态、键盘操作和更多面板 | `StickyNote.tsx`、`NoteActions.tsx`、`note.css`、`note-actions.css` |
| [editor/](web/src/editor/) | Tiptap 扩展、文档转换、复制粘贴、Markdown、查找和格式栏 | `extensions.ts`、`document.ts`、`markdown.ts`、`find.ts`、`FormatBar.tsx`、`menus.tsx`、`editor.css`、`format.css` |
| [library/](web/src/library/) | 便签库目录树、搜索、筛选和列表操作 | `Library.tsx`、`library.css` |
| [settings/](web/src/settings/) | 偏好设置和本地数据页面 | `Settings.tsx`、`settings.css` |
| [shared/](web/src/shared/) | 通用控件、提示、手势、动效、面板状态和基础样式 | `ui.tsx`、`gestures.ts`、`motion.tsx`、`panel.ts`、`panel.css`、`base.css` |
| [bridge/](web/src/bridge/) | 向 C++ 发送命令，接收响应和窗口事件 | `host.ts` |

例如，编辑正文后，[StickyNote.tsx](web/src/note/StickyNote.tsx) 调用 [document.ts](web/src/editor/document.ts) 生成快照，通过 [host.ts](web/src/bridge/host.ts) 发送 `changed` 消息。[WebSurface.cpp](src/ui/WebSurface.cpp) 把消息交给 [NoteWindowWeb.cpp](src/ui/NoteWindowWeb.cpp)，再由桌面端安排自动保存。

### 桌面功能入口

| 功能 | 主要文件 |
| --- | --- |
| 启动、单实例和托盘命令 | [AppController.cpp](src/app/AppController.cpp)、[SingleInstance.cpp](src/app/SingleInstance.cpp)、[TrayController.cpp](src/app/TrayController.cpp) |
| 创建、隐藏、收纳、入库和删除 | [NoteManager.cpp](src/controller/NoteManager.cpp) |
| 窗口拖动、顶栏、默认尺寸和配色 | [NoteWindow.cpp](src/ui/NoteWindow.cpp)、[NoteTopBar.cpp](src/ui/NoteTopBar.cpp)、[Theme.h](src/ui/Theme.h)、[Theme.cpp](src/ui/Theme.cpp) |
| 边缘收纳、悬停预览和底部删除区 | [DockRail.cpp](src/ui/DockRail.cpp)、[DeleteZone.cpp](src/ui/DeleteZone.cpp) |
| 便签库和设置窗口 | [LibraryWindow.cpp](src/ui/LibraryWindow.cpp)、[PreferencesWindow.cpp](src/ui/PreferencesWindow.cpp) |
| 数据库、附件、设置和数据路径 | [NoteStore.cpp](src/model/NoteStore.cpp)、[Settings.cpp](src/model/Settings.cpp)、[Paths.cpp](src/util/Paths.cpp) |
| 提醒和 Markdown 文件传输 | [ReminderScheduler.cpp](src/controller/ReminderScheduler.cpp)、[MarkdownTransfer.cpp](src/controller/MarkdownTransfer.cpp) |

默认构建使用 Tiptap 编辑正文。原生 [NoteEditor.cpp](src/ui/NoteEditor.cpp) 仍用于 Markdown 转换、原生编辑器测试和关闭 `DNOTE_WEB_UI` 时的界面。

### Windows 与 Linux 系统适配

公共接口放在 [src/platform/](src/platform/)。[CMakeLists.txt](CMakeLists.txt) 和 [WebUI.cmake](cmake/WebUI.cmake) 按目标系统选择实现和依赖。

| 能力 | [Windows 10/11](src/platform/windows/) | [Linux X11](src/platform/linux/) |
| --- | --- | --- |
| 内嵌页面 | `WebView2.cpp` | `WebKitView.cpp` |
| 窗口置顶、任务栏和桌面集成 | `Win32WindowIntegration.cpp` | `X11WindowIntegration.cpp`、`X11Window.cpp` |
| 全局快捷键 | `Win32GlobalHotkey.cpp` | `X11GlobalHotkey.cpp` |
| 系统托盘和菜单 | `WindowsTrayBackend.cpp` | `SniTrayBackend.cpp`、`StatusNotifierItem.cpp`、`DBusMenu.cpp` |
| 系统通知 | `WindowsNotification.cpp` | `FreedesktopNotification.cpp` |
| 当前用户和控制台 | `WindowsUserIdentity.cpp`、`WindowsConsole.cpp` | `LinuxUserIdentity.cpp`、`LinuxConsole.cpp` |

### 构建目录与发布包

- CMake 在各平台的构建目录下创建 `dnote-frontend/` 安装前端依赖，将 `ui/` 中的 HTML、JS 和 CSS 嵌入应用。修改页面时直接编辑 [web/src/](web/src/)。
- Windows 用 [package-windows.ps1](scripts/package-windows.ps1) 生成便携目录和 ZIP，默认输出到 `dist/`。再用 [build-installer.ps1](scripts/build-installer.ps1) 和 [windows-installer.nsi](scripts/windows-installer.nsi) 生成安装包，通过 [test-installer.ps1](scripts/test-installer.ps1) 验证安装和卸载。
- Linux 用 [package.sh](scripts/package.sh) 执行构建、测试和打包，生成 `build-deb/dnote_<版本>_<架构>.deb`。
- `build*/`、`dist/` 和 `node_modules/` 是本地构建、发布或依赖目录。旧版 Tauri 留下的 `src-tauri/` 不参与当前分支构建。
