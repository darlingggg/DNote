# DNote

DNote 是 macOS 便签工具 [DSticky](https://juejin.cn/post/7685559824034316339) 的 Linux（X11/DDE）复刻，使用 Qt 6 Widgets + C++17 编写，数据全部保存在本机。

## 功能

- 一张便签一个无边框窗口，多窗口并存，四色（黄/薄荷绿/蓝/粉）。
- 顶栏：拖动、换色、外观（透明度/字号/编辑切换）、新建、置顶、提醒、暂时收起、入库、收纳到边缘条。
- 圆角卡片、轻阴影、四边四角缩放、位置尺寸记忆。
- 新建便签：从托盘、顶栏“+”或全局快捷键新建时弹出位置选择窗，可输入或从已有 location 列表选择，支持 Tab 补全路径；留空或选择“未分类”归入未分类，不存在的路径二次确认后创建；新建便签记录 location，入库后显示在对应文件夹。
- 置顶切换、跨虚拟桌面常驻、不进入任务栏和多任务视图。
- 富文本编辑器：正文/H1–H3、加粗、斜体、下划线、删除线、四色高亮、无序/有序/待办列表、行内代码、代码块、引用、链接、图片、分隔线、撤销/重做、清除格式。
- 默认字体：内置 JetBrains Mono（含 Regular/Bold/Italic/Bold Italic，SIL OFL 1.1），中文优先回退 WenQuanYi Micro Hei，再回退 Source Han Sans SC / Noto Sans CJK SC；可在偏好设置中更换默认正文字体，或在单张便签中覆盖字体，字号、加粗/斜体等格式保持不变。
- 排版与语雀笔记对齐：正文 11pt（15px）/行高 26.1px，H1–H3 为 28/24/20px（行高 38/34/30px），段后 7.83px、列表项 3.915px；引用 2px 竖条、16px 圆角待办框、圆角代码块卡片与行号、表格网格线和 1px 全宽分隔线；旧便签加载时自动迁移，保存/加载往返保持。
- 全部工具栏、顶栏和菜单图标使用 Lucide 0.545.0 线性 SVG（ISC 许可），按当前文字颜色渲染并适配高分屏。
- 斜杠命令：行首或空格后输入 `/` 唤起命令面板，`/1` `/2` `/3` 回车出标题，可过滤、方向键选择、Esc 取消。
- 常用 Markdown 输入与快捷键（Ctrl+F 查找当前便签并黄色高亮，Ctrl+E 切换行内代码；斜体通过工具栏切换，Ctrl+I 为回忆便签）；工具栏随窗口宽度自动收起。
- 编辑/查看双模式：默认查看，点击正文进入编辑，Esc 或失焦退出；失焦后保留顶栏，只隐藏底部编辑工具栏、滚动条和提醒标签。
- 顶部“更多”菜单可调每张便签的背景透明度和正文字号；右键图片可调整宽度、替换或删除。
- AI 助手：便签中左键划词后按 `Alt+4` 翻译（中英互译）、`Alt+5` 翻译讲解（英文句型结构、一词多义、固定搭配与易错点，中文给出英文表达），翻译结果可复制或替换选区，讲解结果可复制/关闭；仅当前激活便签响应，可在“偏好设置 → AI”修改快捷键和选择 OpenCode provider/model。结果在小浮层中预览，替换后单步可撤销；结果窗口可拖动、可拖拽边缘或右下角调整大小；API Key 实时只读自 `~/.config/opencode/opencode.json`，不由 DNote 保存。
- AI 记忆：在本地 SQLite 中保存从便签提炼的记忆（摘要、事实、偏好、实体与事件时间）；应用启动后、或按 `Ctrl+S` 保存当前便签后静默批量抽取有变化的便签（无数量上限、无进度弹窗，抽取在独立后台线程执行，不阻塞编辑），只对 `plainText` 哈希或抽取器版本变化的便签重新请求模型，抽取时会把待整理便签纯文本、标题与便签库文件夹（location）发送到 OpenCode 所选 provider；待整理便签达到 10 篇时自动启用最多 10 个整理 Agent 并发协同、动态分批并合并分块结果，出现可重试错误且仍有未整理便签时最多自动重试 2 轮，失败或取消后保留待整理状态。退出应用不再等待记忆整理完成。抽取提示词按 location/标题/正文优先识别英语学习等便签用途与分类，关键词包含分类词并区分短文/范文观点与个人经历；抽取器版本升级后旧便签会在下次整理时自动重抽。可在“偏好设置 → AI”关闭自动整理、查看已整理/待整理数量、手动“立即整理”；整理及自动重试期间状态显示“正在整理...”，不保留旧错误说明，结束后恢复计数并仅在仍有失败时显示最新错误。
- 回忆便签：独立“回忆”小窗，可通过托盘菜单“回忆便签…”、全局快捷键 `Ctrl+I`（可在偏好设置修改）或 `DNote --recall` 打开。本地解析日期与关键词并优先用 SQLite FTS5 检索记忆，本地检索无结果时再调用模型解析查询；问题与命中的便签片段发送到 OpenCode 所选模型，回答下方展示来源便签卡片，点击可打开原便签（便签库中便签会取出并打开）。单轮问答，不保存问答历史。
- 待办支持 Tab/Shift+Tab 缩进；拖拽靠近屏幕边缘自动吸附。
- 自动保存（500ms 防抖，失焦/关闭前 flush），底部显示保存状态；收起便签只更新内存状态，不写磁盘。
- 提醒：15 分钟后、1 小时后、明天 9 点、自定义时间；到点重新显示便签并发送系统通知。
- 生命周期：暂时隐藏、收纳到边缘条、入库（4 秒撤销）、永久删除；便签库按文件夹层级展示入库便签，支持查看/删除（查看不取出，便签仍保存在便签库），支持“导入文件夹到便签库…”保留源目录层级并同步笔记位置。
- 边缘条：点击顶栏收纳按钮或把便签拖到屏幕边缘都会收纳；边缘条本身可拖动，松手吸附最近屏幕边缘；悬停收纳标签会显示与 Win 分支一致的预览卡片（纸色竖条 + 两行正文摘要），随标签位置展开并限制在屏幕工作区内，离开、拖动或点击时隐藏。
- DDE 托盘 SNI 菜单：偏好设置、回忆便签、新建、显示/隐藏全部、便签库、导入 Markdown、导入文件夹到便签库、导出 Markdown、关于、退出。
- 单实例：再次启动通过本地 socket 发送命令，不重复开进程；支持 `--new`、`--show-all`、`--hide-all`、`--toggle`、`--library`（`--archive` 为兼容别名）、`--import-library <目录>`、`--preferences`、`--recall`、`--quit`。
- 偏好设置：快捷键（Alt+1/2/3 与 Ctrl+I 回忆便签）、默认正文字体（默认显示“JetBrains Mono（内置）”，可恢复内置字体）、边缘收纳、数据目录与数量、AI 页（OpenCode provider/model、划词翻译/翻译讲解快捷键、便签记忆开关与整理状态）。
- 本地优先：无账号、无云同步、无广告/统计。

## 构建与运行

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
./build/DNote
```

依赖：Qt 6.5+（Widgets、Gui、Core、DBus、Network、Sql、Svg、Test）及 QSQLITE 驱动、CMake 3.21+、Ninja、X11 开发库。

## 测试

```bash
ctest --test-dir build --output-on-failure
QT_QPA_PLATFORM=offscreen ./build/DNote --smoke-test
```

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

生成的 deb 固定输出到 `build-deb/dnote_<版本>_<架构>.deb`（当前 amd64 为 `build-deb/dnote_0.6.51_amd64.deb`）。

安装后可从应用菜单启动 DNote，或直接执行 `DNote`。

## 数据位置

- 便签数据库：`~/.local/share/DNote/dnote.db`（含便签、`note_processing` 抽取状态、`memories` 记忆表与 `memories_fts` 检索索引）
- 附件：`~/.local/share/DNote/attachments/<id>/`
- 旧版 JSON 迁移备份：`~/.local/share/DNote/backup/notes-<时间戳>/`
- 设置：`~/.config/DNote/DNote.conf`
- AI 选择：`~/.config/DNote/ai.json`（仅保存所选 OpenCode provider/model，不含 Key）

## 平台说明

- 当前只支持 X11；Wayland 下的跨虚拟桌面、全屏置顶需要合成器协议支持，未实现。
- 托盘使用 SNI（`org.kde.StatusNotifierItem`），依赖 DDE 的 `org.kde.StatusNotifierWatcher`。
- 全局快捷键使用 X11 `XGrabKey`；如与系统快捷键冲突，可在偏好设置中修改。
- “全屏应用之上可见”依赖 KWin 对 `_NET_WM_STATE_ABOVE` 的处理，真实全屏应用仍需实机回归。
- 第三方资源许可证随包安装到 `/usr/share/doc/dnote/licenses/`（JetBrains Mono OFL、Lucide ISC）。
