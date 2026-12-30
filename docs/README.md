# DNote

DNote 是桌面便签应用 [DSticky](https://juejin.cn/post/7685559824034316339) 的跨平台复刻，支持 Linux X11（X11/DDE）和 Windows 10/11，使用 Qt 6 Widgets + C++17 编写，数据默认保存在本机，并可选通过自建 NoteServer 用账号密码备份/恢复到云端。

## 功能

- 一张便签一个无边框窗口，多窗口并存，四色（黄/薄荷绿/蓝/粉）。
- 顶栏：拖动、换色、外观（透明度/字号/编辑切换）、新建、置顶、提醒、入库、收纳到边缘条。
- 圆角卡片、轻阴影、四边四角缩放、位置尺寸记忆。
- 新建便签：从托盘、顶栏“+”或全局快捷键新建时弹出位置选择窗，可输入或从已有 location 列表选择，支持 Tab 补全路径；留空或选择“未分类”归入未分类，不存在的路径二次确认后创建；新建便签记录 location，入库后显示在对应文件夹。
- 置顶切换；Linux 下支持跨虚拟桌面常驻、不进入任务栏和多任务视图；Windows 下隐藏任务栏入口，在当前虚拟桌面置顶（详见「平台说明」）。
- 富文本编辑器：正文/H1–H3、加粗、斜体、下划线、删除线、四色高亮、无序/有序/待办列表、行内代码、代码块、引用、链接、图片、分隔线、撤销/重做、清除格式。
- 默认字体：内置 JetBrains Mono（含 Regular/Bold/Italic/Bold Italic，SIL OFL 1.1），中文回退字体按平台选择：Linux 优先 WenQuanYi Micro Hei，再回退 Source Han Sans SC / Noto Sans CJK SC；Windows 使用 Microsoft YaHei UI / Microsoft YaHei / SimHei；可在“功能中心 → 通用”中更换默认正文字体，或在单张便签中覆盖字体，字号、加粗/斜体等格式保持不变。
- 排版与语雀笔记对齐：正文 11pt（15px）/行高 26.1px，H1–H3 为 28/24/20px（行高 38/34/30px），段后 7.83px、列表项 3.915px；引用 2px 竖条、16px 圆角待办框、圆角代码块卡片与行号、表格网格线和 1px 全宽分隔线；旧便签加载时自动迁移，保存/加载往返保持。
- 全部工具栏、顶栏和菜单图标使用 Lucide 0.545.0 线性 SVG（ISC 许可），按当前文字颜色渲染并适配高分屏。
- 斜杠命令：行首或空格后输入 `/` 唤起命令面板，`/1` `/2` `/3` 回车出标题，可过滤、方向键选择、Esc 取消。
- 常用 Markdown 输入与快捷键（Ctrl+F 查找当前便签并黄色高亮，Ctrl+E 切换行内代码；斜体通过工具栏切换，Ctrl+I 为回忆便签）；工具栏随窗口宽度自动收起。
- 编辑/查看双模式：默认查看，点击正文进入编辑，Esc 或失焦退出；失焦后保留顶栏，只隐藏底部编辑工具栏、滚动条和提醒标签。
- 顶部“更多”菜单可调每张便签的背景透明度和正文字号；右键图片可调整宽度、替换或删除。
- AI 助手：便签中左键划词后按 `Alt+4` 翻译（中英互译）、`Alt+5` 翻译讲解（英文句型结构、一词多义、固定搭配与易错点，中文给出英文表达），翻译结果可复制或替换选区，讲解结果可复制/关闭；仅当前激活便签响应，可在“功能中心 → AI 与记忆”修改快捷键和选择 OpenCode provider/model。结果在小浮层中预览，替换后单步可撤销；结果窗口可拖动、可拖拽边缘或右下角调整大小；API Key 实时只读自 OpenCode 配置（Linux 默认 `~/.config/opencode/opencode.json`；Windows 默认 `%USERPROFILE%\.config\opencode\opencode.json`，均支持 `XDG_CONFIG_HOME`、`OPENCODE_CONFIG` 与 `OPENCODE_CONFIG_DIR`），不由 DNote 保存。
- AI 记忆：在本地 SQLite 中保存从便签提炼的记忆（摘要、事实、偏好、实体与事件时间）；应用启动后、或按 `Ctrl+S` 保存当前便签后静默批量抽取有变化的便签（无数量上限、无进度弹窗，抽取在独立后台线程执行，不阻塞编辑），只对 `plainText` 哈希或抽取器版本变化的便签重新请求模型，抽取时会把待整理便签纯文本、标题与便签库文件夹（location）发送到 OpenCode 所选 provider；待整理便签达到 10 篇时自动启用最多 10 个整理 Agent 并发协同、动态分批并合并分块结果，出现可重试错误且仍有未整理便签时按 2s/4s/8s/16s/32s 间隔最多自动重试 5 轮（期间有便签成功整理会重置连续无进展计数），失败或取消后保留待整理状态。退出应用不再等待记忆整理完成。抽取提示词按 location/标题/正文优先识别英语学习等便签用途与分类，关键词包含分类词并区分短文/范文观点与个人经历；抽取器版本升级后旧便签会在下次整理时自动重抽。可在“功能中心 → AI 与记忆”关闭自动整理、查看已整理/待整理数量、手动“立即整理”；整理及自动重试期间状态显示“正在整理...”，不保留旧错误说明，结束后恢复计数并仅在仍有失败时显示最新错误。
- 回忆便签：独立“回忆”小窗，可通过“功能中心 → 便签与操作”中的“回忆便签”、全局快捷键 `Ctrl+I`（可在功能中心修改）或 `DNote --recall` 打开。本地解析日期与关键词并优先用 SQLite FTS5 检索记忆，本地检索无结果时再调用模型解析查询；问题与命中的便签片段发送到 OpenCode 所选模型，回答下方展示来源便签卡片，点击可打开原便签，打开后回忆窗口保持打开状态（不自动关闭或隐藏）。单轮问答，不保存问答历史。
- 待办支持 Tab/Shift+Tab 缩进；拖拽靠近屏幕边缘自动吸附。
- 自动保存（500ms 防抖，失焦/关闭前 flush），底部显示保存状态；收起便签只更新内存状态，不写磁盘。
- 提醒：15 分钟后、1 小时后、明天 9 点、自定义时间；到点重新显示便签并发送系统通知。
- 生命周期：收起临时挂入胶囊、入库（4 秒撤销）、永久删除；便签库已整合进功能中心独立页面，按文件夹层级展示全部便签（含桌面使用中、胶囊中与已入库便签），支持在页面内查看/删除；收起不会把便签移出便签库，支持“导入文件夹到便签库…”保留源目录层级并同步笔记位置。
- 边缘条：点击顶栏收纳按钮或把便签拖到屏幕边缘都会收纳；边缘条本身可拖动，松手吸附最近屏幕边缘；悬停收纳标签会显示与 Win 分支一致的预览卡片（纸色竖条 + 两行正文摘要），随标签位置展开并限制在屏幕工作区内，离开、拖动或点击时隐藏。
- 托盘菜单：Linux 使用 DDE SNI（`org.kde.StatusNotifierItem`），Windows 使用系统托盘图标；右键菜单包含“功能中心”“关于 DNote”“退出”。新建便签、显示/隐藏全部、便签库、回忆便签、导入 Markdown、导入文件夹到便签库、导出 Markdown 与退出均集中在功能中心内。Windows 托盘左键/右键弹出菜单，双击新建便签。
- 单实例：再次启动通过本地 socket/命名管道发送命令，不重复开进程；支持 `--new`、`--show-all`、`--hide-all`、`--toggle`、`--library`（`--archive` 为兼容别名）、`--import-library <目录>`、`--preferences`、`--recall`、`--quit`。Windows 单实例 key 按当前用户 SID 隔离。
- 功能中心：深色侧边栏 + 内容卡片布局，侧边栏底部显示版本号与退出按钮。包含“便签与操作”（新建便签、显示/隐藏全部、便签库、回忆便签）、“便签库”（内嵌文件夹树与便签列表，可在功能中心内查看/删除便签）、“导入与导出”（Markdown 导入、文件夹导入便签库、Markdown 导出）、“通用”（默认正文字体、边缘收纳）、“快捷键”（Alt+1/2/3、Ctrl+I 回忆、Alt+6 功能中心）、“数据”（数据目录与数量）、“AI 与记忆”（OpenCode provider/model、划词翻译/翻译讲解快捷键、便签记忆开关与整理状态）、“云同步”（账号登录/注册/退出，手动上传与从云端恢复）、“软件更新”（当前版本、检查更新、自动检查开关、版本说明、下载进度、安装并重启、跳过此版本）。
- 联网更新：默认从自建 NoteServer 的 `/api/v1/update/latest` 获取更新清单，安装包由 NoteServer 的 `/downloads/` 托管。应用启动 5 秒后后台静默检查（可在“功能中心 → 软件更新”关闭，24 小时冷却，自动检查失败只记日志）；用户点击“检查更新”可随时手动检查。下载采用空闲超时（收到数据即重置），下载到系统临时目录并校验大小与 SHA-256；Windows 在清单提供匹配当前版本的 `delta` 增量包时只下载变更文件（否则回退完整包），退出后运行 PowerShell 脚本按相对路径覆盖安装目录并重启；Linux deb 通过 `pkexec apt-get install -y` 安装后重启；点击“跳过此版本”只抑制该版本的自动提示，安装或更新清单问题会在页面提示。更新接口与实现细节见 `docs/更新功能架构指导.md`。
- 云同步：可选使用账号 + 密码连接自建 NoteServer，把便签、抽取状态、已整理记忆与图片附件作为带版本校验的快照上传；恢复时先下载并校验全部数据，备份本地 `dnote.db` 与附件后再原子替换，并可重建本地记忆检索索引。密码不落盘，登录令牌存于独立 `cloud.json`；不做后台自动上传。协议与使用细节见 `docs/云同步方案.md`。
- 本地优先：无需账号即可离线使用；云端同步仅在用户于“功能中心 → 云同步”手动点击登录/上传/恢复时触发；无广告/统计。

## 构建与运行

### Linux

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
./build/DNote
```

依赖：Qt 6.5+（Widgets、Gui、Core、DBus、Network、Sql、Svg、Test）及 QSQLITE 驱动、CMake 3.21+、Ninja、X11 开发库。

### Windows

依赖：MSVC 2022 64-bit、Qt 6.5+（Widgets、Gui、Core、Network、Sql、Svg、Test）及 QSQLITE 驱动、CMake 3.21+。Visual Studio 生成器或 Ninja 均可；Qt 路径需要显式传入，避免使用系统里残留的旧 `QTDIR`。

```powershell
cmake -S . -B build-win -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH "<Qt>/msvc2022_64"
cmake --build build-win --config Debug
.\build-win\Debug\DNote.exe
```

## 测试

### Linux

```bash
ctest --test-dir build --output-on-failure
QT_QPA_PLATFORM=offscreen ./build/DNote --smoke-test
```

### Windows

```powershell
$env:PATH = "<Qt>\msvc2022_64\bin;$env:PATH"
ctest --test-dir build-win -C Debug --output-on-failure
$env:QT_QPA_PLATFORM = "offscreen"
.\build-win\Debug\DNote.exe --smoke-test
```

`tst_tray` 仅在 Linux 构建和运行；其余通用测试在两个平台运行。

## 打包 deb

固定使用 `build-deb` 作为 Release 打包目录，复用增量编译，不再为每个版本新建构建目录。修改版本号后只需重新执行：

```bash
./scripts/package.sh
```

脚本需要 `cmake`、`ninja`、`ctest`、`dpkg-deb` 和 `desktop-file-utils`（`desktop-file-validate`）。

也可以手动执行最小打包流程：

```bash
cmake -S . -B build-deb -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-deb --parallel 6
ctest --test-dir build-deb --output-on-failure
QT_QPA_PLATFORM=offscreen ./build-deb/DNote --smoke-test
desktop-file-validate ./data/dnote.desktop
cmake --build build-deb --target package
sudo apt install ./build-deb/dnote_<版本>_<架构>.deb
```

生成的 deb 固定输出到 `build-deb/dnote_<版本>_<架构>.deb`（当前 amd64 为 `build-deb/dnote_0.6.64_amd64.deb`）。

安装后可从应用菜单启动 DNote，或直接执行 `DNote`。

## 打包 Windows 便携包

在 PowerShell 中执行（版本号自动从 `CMakeLists.txt` 读取）：

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\package-windows.ps1 -QtPrefix "<Qt>\msvc2022_64"
```

脚本会执行 Release 配置、构建、完整 `ctest` 和 smoke 检查，然后通过 `windeployqt` 收集运行依赖并复制 MSVC 运行库，输出：

- 便携目录：`dist/DNote-<版本>-windows-x64/`
- 压缩包：`dist/DNote-<版本>-windows-x64.zip`
- 更新清单：`dist/DNote-<版本>-windows-x64-update.json`
- 增量包（存在上一版本目录时）：`dist/DNote-<版本>-windows-x64-from-<上一版本>.zip`
- Windows 安装向导（本机存在 Inno Setup 6 的 `ISCC.exe` 时）：`dist/DNote-<版本>-windows-x64-setup.exe`，安装脚本位于 `scripts/dnote-installer.iss`

目录中包含 `DNote.exe`、Qt DLL、`platforms/qwindows.dll`、`sqldrivers/qsqlite.dll`、`docs/README.md`、`README.md` 和 `docs/licenses/`。解压后可直接运行 `DNote.exe`，无需安装 Qt。加 `-SkipTests` 可跳过 `ctest`（仍会执行 smoke 检查）；加 `-SkipInstaller` 可跳过安装向导；安装向导默认安装到当前用户 `%LOCALAPPDATA%\Programs\DNote`，无需管理员权限且安装目录可写，便于应用内自动更新。

## 数据位置

### Linux

- 便签数据库：`~/.local/share/DNote/dnote.db`（含便签、`note_processing` 抽取状态、`memories` 记忆表与 `memories_fts` 检索索引）；设置 `XDG_DATA_HOME` 时为 `$XDG_DATA_HOME/DNote/`
- 附件：`~/.local/share/DNote/attachments/<id>/`
- 旧版 JSON 迁移备份：`~/.local/share/DNote/backup/notes-<时间戳>/`
- 设置：`~/.config/DNote/DNote.conf`；设置 `XDG_CONFIG_HOME` 时为 `$XDG_CONFIG_HOME/DNote/DNote.conf`
- 日志：`~/.local/share/DNote/logs/dnote.log`（超过 5 MiB 时轮转为 `dnote.1.log`～`dnote.3.log`）
- AI 选择：`~/.config/DNote/ai.json`（仅保存所选 OpenCode provider/model，不含 Key）
- 云同步：`~/.config/DNote/cloud.json`（保存服务器地址、账号、登录令牌与上次同步版本，不含密码；恢复备份在 `~/.local/share/DNote/backup/cloud-restore-<时间戳>/`）

### Windows

- 便签数据库：`%LOCALAPPDATA%\DNote\dnote.db`
- 附件：`%LOCALAPPDATA%\DNote\attachments\<id>\`
- 旧版 JSON 迁移备份：`%LOCALAPPDATA%\DNote\backup\notes-<时间戳>\`
- 设置：`%APPDATA%\DNote\DNote.conf`
- 日志：`%LOCALAPPDATA%\DNote\logs\dnote.log`（超过 5 MiB 时轮转为 `dnote.1.log`～`dnote.3.log`）
- AI 选择：`%APPDATA%\DNote\ai.json`（仅保存所选 OpenCode provider/model，不含 Key）
- 云同步：`%APPDATA%\DNote\cloud.json`（保存服务器地址、账号、登录令牌与上次同步版本，不含密码；恢复备份在 `%LOCALAPPDATA%\DNote\backup\cloud-restore-<时间戳>/`）
- OpenCode 配置：默认 `%USERPROFILE%\.config\opencode\opencode.json`，也支持 `%APPDATA%\opencode\`、`%LOCALAPPDATA%\opencode\`、`XDG_CONFIG_HOME`、`OPENCODE_CONFIG`（配置文件路径）和 `OPENCODE_CONFIG_DIR`（配置目录）。找不到配置时功能中心 AI 页会显示缺失路径和配置提示。

## 平台说明

### Linux

- 当前只支持 X11；Wayland 下的跨虚拟桌面、全屏置顶需要合成器协议支持，未实现。
- 托盘使用 SNI（`org.kde.StatusNotifierItem`），依赖 DDE 的 `org.kde.StatusNotifierWatcher`。
- 全局快捷键使用 X11 `XGrabKey`；如与系统快捷键冲突，可在功能中心中修改。
- “全屏应用之上可见”依赖 KWin 对 `_NET_WM_STATE_ABOVE` 的处理，真实全屏应用仍需实机回归。
- 第三方资源许可证随包安装到 `/usr/share/doc/dnote/licenses/`（JetBrains Mono OFL、Lucide ISC）。

### Windows

- 窗口使用 Win32 原生样式隐藏任务栏入口并支持当前虚拟桌面置顶；**不支持跨虚拟桌面常驻**，全屏应用之上可见未做保证（已确认的首期降级范围）。
- 托盘使用 `QSystemTrayIcon`，与通知共享同一个托盘图标；左键/右键弹出菜单，双击新建便签。
- 全局快捷键使用 `RegisterHotKey`（默认 `Alt+1/2/3`、`Ctrl+I` 与 `Alt+6` 功能中心）；被系统或其他应用占用时该组合键注册失败并记录警告，其余功能不受影响，可在功能中心中修改。
- 提醒通知通过 `QSystemTrayIcon::showMessage` 发送，可能受 Windows 专注助手/通知设置影响；通知发送失败不影响便签重新显示。
- 字体使用内置 JetBrains Mono + Windows 中文字体回退（Microsoft YaHei UI / Microsoft YaHei / SimHei）。
- 可执行文件为 Windows GUI 子系统程序，双击或从开始菜单启动不会弹出控制台窗口；从 PowerShell/终端启动时仍会连接父终端，正常显示 `--help`、`--version`、`--smoke-test` 输出和运行日志。
- 便携包中的第三方资源许可证位于 `docs/licenses/`（JetBrains Mono OFL、Lucide ISC）。
