# DNote

DNote 是桌面便签应用 [DSticky](https://juejin.cn/post/7685559824034316339) 的跨平台复刻，支持 Linux X11（X11/DDE）和 Windows 10/11，使用 C++17、Qt 6 Widgets、系统 WebView 和 React 编写，数据全部保存在本机。

## 功能

- 一张便签一个无边框窗口，多窗口并存，四色（黄/薄荷绿/蓝/粉）。
- 新建便签的默认窗口为 520 × 420 逻辑像素，已保存的便签保留原来的尺寸。四种预设纸色在收纳条上使用更醒目的同系颜色，自定义纸色原样显示。
- 顶栏可以填写独立标题。留空时，便签库和提醒沿用正文首行。左侧点阵可拖动。右侧依次是新建、置顶、入库和更多（…）。更多面板提供提醒、收纳、暂时隐藏、外观设置、复制为 Markdown 和编辑模式切换。
- 圆角卡片、轻阴影、四边四角缩放、位置尺寸记忆。
- 新建便签：从托盘、顶栏“+”或全局快捷键新建时弹出位置选择窗，可输入或从已有 location 列表选择，支持 Tab 补全路径；留空或选择“未分类”归入未分类，不存在的路径二次确认后创建；新建便签记录 location，入库后显示在对应文件夹。
- 置顶切换；Linux 下支持跨虚拟桌面常驻、不进入任务栏和多任务视图；Windows 下隐藏任务栏入口，在当前虚拟桌面置顶（详见「平台说明」）。
- 富文本编辑器：正文/H1–H6、加粗、斜体、下划线、删除线、四色高亮、无序/有序/待办列表、行内代码、代码块、引用、链接、图片、分隔线、撤销/重做、清除格式。
- 默认字体：内置 JetBrains Mono（含 Regular/Bold/Italic/Bold Italic，SIL OFL 1.1），中文回退字体按平台选择：Linux 优先 WenQuanYi Micro Hei，再回退 Source Han Sans SC / Noto Sans CJK SC；Windows 使用 Microsoft YaHei UI / Microsoft YaHei / SimHei；可在偏好设置中更换默认正文字体，或在单张便签中覆盖字体，字号、加粗/斜体等格式保持不变。
- 选中文字后可直接用浮动工具栏修改格式。复制和剪切同时提供纯文本及富文本。普通段落间换一行，保留手动换行、空段和代码缩进，表格按行换行、按列用制表符分隔。单独的「复制为 Markdown」保留 Markdown 语法。
- 全部工具栏、顶栏和菜单图标使用 Lucide 0.545.0 线性 SVG（ISC 许可），按当前文字颜色渲染并适配高分屏。
- 斜杠命令：行首或空格后输入 `/` 唤起命令面板，`/1` `/2` `/3` 回车出标题，可过滤、方向键选择、Esc 取消。
- 常用 Markdown 输入与快捷键（Ctrl+F 查找当前便签并黄色高亮，Ctrl+E 切换行内代码，Ctrl+I 切换斜体）；工具栏随窗口宽度自动收起。
- 默认查看，点击正文进入编辑。悬停或编辑时显示格式栏，移开鼠标且失焦后淡出，正文位置保持不变。Esc 优先关闭浮层或查找框，再按可收纳到边缘条。
- 在顶栏的更多面板中可以更换纸张颜色、调节不透明度、选择字体和调整字号。选中图片后可拖动四角缩放，右键可替换或删除。按住 Ctrl 点击链接可用系统应用打开。
- 待办支持 Tab/Shift+Tab 缩进，Ctrl+Enter 切换勾选，Alt+左/右方向键折叠或展开子项。
- 自动保存（500ms 防抖，失焦/关闭前 flush），按 `Ctrl+S` 可立即保存，格式栏显示保存状态；收纳到边缘条只更新内存状态，不写磁盘。
- 提醒：15 分钟后、1 小时后、明天 9 点、自定义时间；到点重新显示便签并发送系统通知。
- 便签库可按文件夹浏览，用标题、正文或文件夹搜索，并按全部、使用中、已入库筛选。列表按最近更新时间排列。可点击或拖动分段控件切换范围，也能聚焦后用左右方向键切换。在搜索框中按上下方向键选择结果，按回车打开。向左拖动某行可显示删除按钮，右拖可收回。滑动本身不会删除便签。点击行查看时保持原入库状态。入库后有 4 秒可撤销。导入文件夹时保留源目录层级。
- 拖动顶栏左侧点阵，在屏幕左侧、右侧或顶部松手即可收纳。每块屏幕的三条边可独立放置便签。用「更多 → 收纳」或 Esc 时优先使用同屏已有的收纳条。偏好设置可关闭拖动收纳。
- 拖动顶栏时，屏幕底部中央会出现红色删除区。让便签下沿碰到底部中央，看到「松开以删除」后松手。拖离该区域可继续移动，按 Esc 可回到原位。有内容的便签会先询问是否永久删除，空白便签直接删除。关闭边缘收纳后仍可拖动删除。
- 悬停标签可查看两行摘要。含待办的标签显示进度，预览卡展示标题、已完成数量和下一项待办。标签较多时用滚轮浏览，点击标签展开便签，右键可入库或删除。拖动整条收纳栏可换边，收纳和移栏不会触发保存。
- 托盘菜单：Linux 使用 DDE SNI（`org.kde.StatusNotifierItem`），Windows 使用系统托盘图标；菜单均包含偏好设置、新建、显示/隐藏全部、便签库、导入 Markdown、导入文件夹到便签库、导出 Markdown、关于、退出。Windows 托盘左键/右键弹出菜单，双击新建便签。
- 单实例：再次启动通过本地 socket/命名管道发送命令，不重复开进程；支持 `--new`、`--show-all`、`--hide-all`、`--toggle`、`--library`（`--archive` 为兼容别名）、`--import-library <目录>`、`--preferences`、`--quit`。Windows 单实例 key 按当前用户 SID 隔离。
- 偏好设置：快捷键（Alt+1/2/3）、默认正文字体（默认显示“JetBrains Mono（内置）”，可恢复内置字体）、边缘收纳、数据目录与数量。通用和本地数据页可以点击返回、按 Esc 或从面板左缘向右拖动返回。内嵌页面尊重系统的减少动态效果偏好。
- 本地优先：无账号、无云同步、无广告/统计。

## 升级说明

首次启动时，应用会在本机 SQLite 数据库中为标题新增一列并将版本升级到 5。旧记录的标题默认为空。旧版应用无法打开升级后的数据库，如需回退，请先退出应用并备份整个数据目录。此更新迁移 Windows 分支的界面，不会自动读取或合并独立 Windows 客户端的数据库。

## 构建与运行

Windows 和 Linux 共用 `web/` 下的 React、TypeScript、Tiptap 和 Vite 源码。构建机需要 Node.js 22.12+ 和 npm。CMake 在各自的构建目录下安装平台依赖，Windows 与 Linux 共享源码目录时请分别指定不同的构建目录。首次构建和锁文件变更后运行 `npm ci`，需要访问 npm 仓库或已有完整缓存。`npm run build` 类型检查并构建页面，随后 Qt 将产物嵌入可执行文件。运行时不需要 Node.js、网络或开发服务器。

默认启用 `DNOTE_WEB_UI`。本地调试旧 Qt Widgets 版本可在配置时加 `-DDNOTE_WEB_UI=OFF`。打包脚本始终使用新界面。两种构建都使用同一数据库版本。Windows 使用 WebView2，Linux X11 使用 WebKitGTK。两端只加载应用内嵌的页面，使用窗口独立的消息通道。文件、保存和系统集成由 C++ 管理。Qt Widgets 继续承担原生窗口、托盘、系统对话框与历史富文本转换，SQLite 访问仍由 Qt SQL 提供。

### Linux

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
./build/DNote
```

依赖：Qt 6.4.2+（Widgets、Gui、Core、DBus、Network、Sql、Svg、Test）及 QSQLITE 驱动、CMake 3.21+、Ninja、X11 开发库。还需要 WebKitGTK 4.1（2.40+）、GTK 3 和 pkg-config。Qt Image Formats 提供 WebP 支持。

Ubuntu 24.04 的构建和打包依赖可用以下命令安装。另需准备 Linux 版 Node.js 22.12+ 与 npm。WSL 下建议在 Linux 文件系统中构建。

```bash
sudo apt install g++ cmake ninja-build libx11-dev qt6-base-dev libqt6opengl6-dev qt6-svg-dev \
    pkg-config libwebkit2gtk-4.1-dev xvfb xauth qt6-qpa-plugins qt6-image-formats-plugins \
    libqt6sql6-sqlite dpkg-dev desktop-file-utils
```

### Windows

运行前请确认系统已安装 [Microsoft Edge WebView2 Runtime](https://developer.microsoft.com/microsoft-edge/webview2/)。离线机器可预先安装 x64 Evergreen 独立运行时。构建时 CMake 从 NuGet 获取固定版本的 WebView2 SDK 并校验 SHA-256。也可传入 `-DDNOTE_WEBVIEW2_SDK=C:/path/to/extracted-sdk`，指向包含 `build/native` 的解压目录。应用静态链接 Loader，运行时无需 SDK。

依赖：MSVC 2022 64-bit、Qt 6.5+（Widgets、Gui、Core、Network、Sql、Svg、Test）、Qt Image Formats、QSQLITE 驱动、CMake 3.21+。Visual Studio 生成器或 Ninja 均可；Qt 路径需要显式传入，避免使用系统里残留的旧 `QTDIR`。

```powershell
cmake -S . -B build-win -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH "<Qt>/msvc2022_64"
cmake --build build-win --config Debug
.\build-win\Debug\DNote.exe
```

## 测试

### Linux

```bash
ctest --test-dir build --output-on-failure
xvfb-run -a env QT_QPA_PLATFORM=xcb ./build/DNote --smoke-test
```

### Windows

```powershell
$env:PATH = "<Qt>\msvc2022_64\bin;$env:PATH"
ctest --test-dir build-win -C Debug --output-on-failure
$env:QT_QPA_PLATFORM = "windows"
.\build-win\Debug\DNote.exe --smoke-test
```

`tst_tray` 仅在 Linux 构建和运行。`tst_webui` 在默认配置下复用正式应用的窗口和便签管理代码，测试编辑、复制、收纳与恢复、PNG 和 WebP 图片落盘及重新加载。`tst_notemanager` 继续覆盖原生控件和生命周期。系统浏览器控件需要原生窗口。Linux 可使用 Xvfb 或真实 X11 会话。Windows 使用桌面会话。设置 `DNOTE_CHECK_FRAMES=1` 运行 `tst_webui firstFrameUsesNotePaper` 可检测深色便签打开时的白色帧，请让测试窗口保持可见且无遮挡。冒烟测试使用临时数据，等待内嵌编辑器成功显示测试内容后才输出 `SMOKE OK`。

在构建目录下设置 `DNOTE_BENCH_WINDOWS` 为 1、5、10 或 20 后运行 `tst_webui`，可用样例便签测量多窗口启动。`startup-<数量>.txt` 记录从开始创建窗口到所有编辑器可用的毫秒数。进程内存统计需要包含应用所属的 WebView2 或 WebKitGTK 子进程。当窗口数为 1 时，额外设置 `DNOTE_PREVIEW=1` 可以用样例数据生成便签、更多面板、便签库与偏好设置的预览截图。

## 打包 deb

固定使用 `build-deb` 作为 Release 打包目录，复用增量编译，不再为每个版本新建构建目录。修改版本号后只需重新执行：

```bash
./scripts/package.sh
```

deb 包通过系统依赖提供 WebKitGTK、GTK 3、Qt QPA 和图片插件。安装前需要预先准备这些依赖或使用可访问的软件源。脚本需要 `cmake`、`ninja`、`ctest`、`dpkg-deb` 和 `desktop-file-utils`（`desktop-file-validate`）。

也可以手动执行最小打包流程：

```bash
cmake -S . -B build-deb -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-deb --parallel 6
ctest --test-dir build-deb --output-on-failure
xvfb-run -a env QT_QPA_PLATFORM=xcb ./build-deb/DNote --smoke-test
desktop-file-validate ./data/dnote.desktop
cmake --build build-deb --target package
sudo apt install ./build-deb/dnote_<版本>_<架构>.deb
```

生成的 deb 固定输出到 `build-deb/dnote_<版本>_<架构>.deb`（当前 amd64 为 `build-deb/dnote_0.6.52_amd64.deb`）。

安装后可从应用菜单启动 DNote，或直接执行 `DNote`。

## 打包 Windows 便携包

在 PowerShell 中执行（版本号自动从 `CMakeLists.txt` 读取）：

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\package-windows.ps1 -QtPrefix "<Qt>\msvc2022_64"
```

脚本会执行 Release 配置、构建、完整 `ctest` 和 smoke 检查，然后通过 `windeployqt` 收集运行依赖并复制 MSVC 运行库，输出：

- 便携目录：`dist/DNote-<版本>-windows-x64/`
- 压缩包：`dist/DNote-<版本>-windows-x64.zip`

目录中包含 `DNote.exe`、Qt DLL、`platforms/qwindows.dll`、`sqldrivers/qsqlite.dll`、`docs/README.md`、`README.md` 和 `docs/licenses/`。系统具备 WebView2 Runtime 时，解压后可直接运行 `DNote.exe`，无需安装 Qt。加 `-SkipTests` 可跳过 `ctest`（仍会执行 smoke 检查）。

### Windows 离线安装包

便携包和安装包共用同一份 Release 目录。脚本随应用提供 MSVC 2022 运行库 DLL，保留中文和英文 Qt 界面资源、QSQLITE 和图片插件。安装包不内置浏览器运行时，不会自动联网安装 WebView2。其他语言使用英文回退。发布包省去独立的 VC++ 安装程序及未使用的插件。构建时需要安装 MSVC 2022 x64 可再发行 DLL。

安装 NSIS 3 并将 `makensis.exe` 加入 PATH。用上一步的便携目录执行以下命令，若目录或版本改变请相应替换。也可在第一条脚本命令中用 `-MakeNsis` 指定编译器路径。

```powershell
$package = "dist\DNote-0.6.52-windows-x64"
powershell -NoProfile -File .\scripts\build-installer.ps1 -PackageDir $package
powershell -NoProfile -File .\scripts\test-installer.ps1 -PackageDir $package
```

输出文件为便携目录同级的 `DNote-<版本>-windows-x64-setup.exe`，采用 LZMA 整体压缩。默认安装到当前用户的 `%LOCALAPPDATA%\Programs\DNotePure`，添加开始菜单入口并支持在 Windows 设置中卸载。安装或卸载前请先退出正在运行的应用。卸载保留本地便签、附件与偏好设置。

验证脚本在临时目录执行静默安装，跳过开始菜单和卸载注册，逐个校验文件哈希，离线运行冒烟测试，再验证卸载仅删除安装文件。

## 数据位置

### Linux

- 便签数据库：`~/.local/share/DNote/dnote.db`；设置 `XDG_DATA_HOME` 时为 `$XDG_DATA_HOME/DNote/`
- 附件：`~/.local/share/DNote/attachments/<id>/`
- 旧版 JSON 迁移备份：`~/.local/share/DNote/backup/notes-<时间戳>/`
- 设置：`~/.config/DNote/DNote.conf`；设置 `XDG_CONFIG_HOME` 时为 `$XDG_CONFIG_HOME/DNote/DNote.conf`

### Windows

- 便签数据库：`%LOCALAPPDATA%\DNote\dnote.db`
- 附件：`%LOCALAPPDATA%\DNote\attachments\<id>\`
- 旧版 JSON 迁移备份：`%LOCALAPPDATA%\DNote\backup\notes-<时间戳>\`
- 设置：`%APPDATA%\DNote\DNote.conf`

## 平台说明

### Linux

- 当前只支持 X11；Wayland 下的跨虚拟桌面、全屏置顶需要合成器协议支持，未实现。
- 托盘使用 SNI（`org.kde.StatusNotifierItem`），依赖 DDE 的 `org.kde.StatusNotifierWatcher`。
- 全局快捷键使用 X11 `XGrabKey`；如与系统快捷键冲突，可在偏好设置中修改。
- “全屏应用之上可见”依赖 KWin 对 `_NET_WM_STATE_ABOVE` 的处理，真实全屏应用仍需实机回归。
- 第三方资源许可证随包安装到 `/usr/share/doc/dnote/licenses/`（JetBrains Mono OFL、Lucide ISC）。

### Windows

- 窗口使用 Win32 原生样式隐藏任务栏入口并支持当前虚拟桌面置顶；**不支持跨虚拟桌面常驻**，全屏应用之上可见未做保证（已确认的首期降级范围）。
- 托盘使用 `QSystemTrayIcon`，与通知共享同一个托盘图标；左键/右键弹出菜单，双击新建便签。
- 全局快捷键使用 `RegisterHotKey`（默认 `Alt+1/2/3`）；被系统或其他应用占用时该组合键注册失败并记录警告，其余功能不受影响，可在偏好设置中修改。
- 提醒通知通过 `QSystemTrayIcon::showMessage` 发送，可能受 Windows 专注助手/通知设置影响；通知发送失败不影响便签重新显示。
- 字体使用内置 JetBrains Mono + Windows 中文字体回退（Microsoft YaHei UI / Microsoft YaHei / SimHei）。
- 可执行文件为 Windows GUI 子系统程序，双击或从开始菜单启动不会弹出控制台窗口；从 PowerShell/终端启动时仍会连接父终端，正常显示 `--help`、`--version`、`--smoke-test` 输出和运行日志。
- 便携包中的第三方资源许可证位于 `docs/licenses/`（JetBrains Mono OFL、Lucide ISC）。
