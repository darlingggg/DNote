# DNote C++ + Qt WebEngine 迁移架构方案（实施版）

> 状态：已确认并实施，分支 `note-ex`（基线 `cross` 5c685c7，版本 0.6.53）。
> 目标平台：Linux X11 + Windows 10/11。macOS、Wayland 不在本轮范围。

## 1. 目标

1. 一套前端：`frontend/`（React 19 + TypeScript + Vite + TipTap 3），Linux/Windows 共用。
2. 一套 C++ 业务与平台层：`model/controller/ai/memory/sync/util/platform` 保留，不引入 Rust/GTK/WebView2/WebKitGTK。
3. 前台/后台通过 QWebChannel 窄契约隔离：前端不接触 SQLite、文件系统和平台 API；契约见 `docs/WebEngine桥接契约.md`。
4. 数据兼容：保留 Linux 数据路径、附件目录、设置键；新增 `content_json` 为 TipTap 权威格式，`content_html` 继续双写作镜像。

## 2. 架构

```text
frontend/ (React + TS + Vite + TipTap, 多入口 index/library/preferences/recall)
   │  QWebChannel: request/reply + notify（每窗口一个窄 bridge）
   │  dnote://app/*（前端产物）  dnote://media/<noteId>/<file>（附件）
   ▼
src/shell/        WebEngineRuntime（共享 profile/安全策略/建视图） + DnoteUrlSchemeHandler
   ▼
src/ui/ 的 Web 宿主壳（原位替换，保留原类名与 NoteManager 接口）：
   NoteWindow / LibraryWindow / PreferencesWindow / RecallWindow
   - 原生窗口壳：无边框/阴影/置顶/跨桌面/跳任务栏/拖动/缩放/吸附/几何/悬停激活态
   - 内嵌 QWebEngineView，装载前端页面，向 bridge 转发宿主状态与信号
   ▼
src/bridge/       WebBridge 基类 + NoteBridge/LibraryBridge/PreferencesBridge/RecallBridge + DTO
   ▼
src/model · controller · ai · memory · sync · util · platform（业务与平台层，基本不动）
```

### 2.1 分界与保留项

| 归属 | 内容 |
| --- | --- |
| 前端 Web | 便签内容（顶栏、TipTap 编辑器、格式栏、slash 菜单、图片、提醒 UI、AI 选区操作与结果浮层）；便签库；偏好设置；回忆窗口 |
| C++ Web 宿主壳 | 窗口标志与阴影绘制、拖动/边缘缩放/贴边吸附/几何持久化、置顶与 EWMH/Win32 窗口集成（复用 `Platform::Window`）、悬停/激活态、保存时序与快照、页面生命周期 |
| 保留的原生 UI | `DockRail`/`OverlayWindow`/`DockPreview`、`Toast`、`TransferProgressDialog`、`NewNoteLocationDialog`、`ExportSelectionDialog`、`Theme`/`IconFactory` 等原生浮层与对话框；平台自带文件/字体对话框 |
| 保留的 C++ 转换引擎 | `NoteEditor` 不再作为可见 UI，仅作为 `MarkdownTransfer` 导入/导出 Markdown 的无界面 `QTextDocument` 转换引擎，旧 `tst_editor`/`tst_transfer` 继续守护其行为 |

说明：为控制回归风险，本轮 Web 宿主以原类名原位替换（`src/ui/NoteWindow.*` 等），`NoteManager`/`AppController` 的装配与业务流程不改；NoteManager 完全去 UI 化列入后续清理项。

### 2.2 桥接协议

- 传输：QWebChannel + 显式信封（`request(id, method, paramsJson)` / `reply(id, ok, json)` / `notify(event, payloadJson)`），方法白名单按窗口隔离，不设通用 `invoke(cmd,args)`。
- 请求/事件清单与 DTO 以 `docs/WebEngine桥接契约.md` 为准。

### 2.3 资源与安全

- `dnote` scheme 在 `QApplication` 构造前注册（Host 语法，`app` 提供内嵌前端资源，`media` 提供附件）；`DnoteUrlSchemeHandler` 校验路径不越出附件目录。
- QWebEngine 安全设置：禁止本地内容访问远程 URL 与 `file://`、禁止页面弹窗与新窗口、禁用插件/PDF/拼写检查、外链经 bridge 白名单（http/https/mailto）交给系统打开。
- 附件地址统一使用 `dnote://media/<noteId>/<filename>`；`NoteStore::referencedImages` 同时识别 `file://` 与 `dnote://media`，附件对账不误删图片。
- 开发模式：`DNOTE_WEB_DEV_URL` 存在时加载 Vite dev server，仍走真实 QWebChannel。

### 2.4 内容数据格式

- `Note` 新增 `contentJson`（TipTap JSON 文本）：新保存以它为权威格式；`contentHtml` 由前端同步输出作为派生镜像；`plainText` 同步派生。
- `NoteStore` schema 升到 5：`notes` 增加 `content_json TEXT NOT NULL DEFAULT ''`，旧库自动 `ALTER TABLE` 迁移，旧数据可直接读取。
- 旧笔记（`contentJson` 为空）由前端 `legacyHtml` 适配层解析 `content_html`（含 Qt 表格、`☐/☑` 前缀待办、旧文件图片 URL 映射到 `dnote://media`）。
- `CloudSnapshotCodec` 通过 `Note::toJson/fromJson` 自动携带 `contentJson`；`dnote://media/<noteId>/<file>` 由 noteId+文件名决定，云恢复后仍可解析。
- 云快照/导出仍读写 `contentHtml` 镜像，不破坏旧链路。

### 2.5 生命周期与性能

- 共享单个 `QWebEngineProfile`（off-the-record，关闭不必要的引擎特性）。
- 窗口隐藏时 `QWebEnginePage::setLifecycleState(Frozen)`，显示时恢复 `Active`；关闭的便签窗口销毁页面。
- 目标门限（Linux 本机实测口径：`/proc` 5 秒增量 CPU + `smaps_rollup` PSS）：单窗口空闲总 PSS ≤ 160 MB、空闲 CPU ≤ 1%、5 窗口总 PSS ≤ 260 MB；未达标记为风险并记录实测值。

## 3. 实施范围与结果

- [x] 文档：本方案 + 桥接契约。
- [x] 前端工程 `frontend/`：React + TS + Vite 多入口；QWebChannel 客户端 + mock；便签页 + TipTap 编辑器（核心格式/表格/待办/图片/链接/slash/高亮/颜色/AI 浮层/提醒/查找）；便签库；偏好设置；回忆窗口。
- [x] 桥接层 `src/bridge/`：协议基类 + 四个窄 bridge + DTO 适配。
- [x] Shell `src/shell/`：WebEngineRuntime、DnoteUrlSchemeHandler；窗口宿主原位替换。
- [x] 数据：`content_json` schema v5 迁移、镜像双写、附件引用识别、云快照兼容。
- [x] 构建/打包：CMake 接入 Qt6 WebEngineWidgets/WebChannel 与前端产物内嵌；`scripts/build-frontend.sh`；Linux deb 依赖与 Windows 便携包脚本更新。
- [x] 测试：保留纯后端与 `tst_editor`/`tst_transfer`/`tst_dock`/`tst_tray`；新增 `tst_bridge`、`tst_web_scheme`、`tst_bridge_hosts` 与前端 Vitest/typecheck 及页面组件测试；废弃依赖旧 Widgets 内部结构的 `tst_notemanager`（架构原因：窗口已改为 Web 宿主，旧 findChild 断言不再适用）。
- [x] 文档更新：README、docs/README。

## 4. 验收清单

### 4.1 Linux 自动化

```bash
./scripts/build-frontend.sh                 # npm ci + tsc --noEmit + vitest + vite build
npm --prefix frontend run typecheck
npm --prefix frontend test
cmake -S . -B build-web -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build-web -j"$(nproc)"
ctest --test-dir build-web --output-on-failure
QT_QPA_PLATFORM=offscreen ./build-web/DNote --smoke-test   # 期望 SMOKE OK
./scripts/package.sh                                        # 期望产出 deb
```

期望：全部退出码 0；现有后端测试通过；`tst_bridge` 覆盖协议信封、DTO、内容字段与附件 URL；前端测试通过。

### 4.2 运行与手工验收项

- 启动 DNote：便签窗口为 WebEngine 页面，能新建/编辑/格式化/保存/重新打开且内容不丢。
- 便签库、偏好设置、回忆窗口页面加载、操作经 bridge 回到 C++ 生效。
- 图片插入/粘贴经附件目录保存，`dnote://media` 显示，关闭窗口后未被引用附件清理。
- Linux X11：无边框/透明背景/置顶/跨桌面/跳任务栏/拖动/缩放/贴边/收起/托盘/热键/提醒/中文输入法；Windows：MSVC 构建与便携包（本环境无 Windows 机器时标记未验证）。
- 性能：按 2.5 口径采样并记录。

### 4.3 回滚

- 分支回滚：`cross`（5c685c7）保留旧 Widgets UI；`note-ex` 按阶段提交，可按文件组回退。
- 数据回滚：`content_json` 为加列，旧版本忽略；`content_html` 始终双写，旧版本仍可读；SQLite `user_version` 升级前备份旧库由既有迁移机制覆盖。

## 5. 验证记录（2026-12-25）

- 前端：`./scripts/build-frontend.sh` 通过（typecheck、11 个测试文件 / 28 个测试、Vite 构建）。页面组件测试覆盖便签页（渲染/缩放热区/隐藏）、便签库（查看/noteUpdated）、偏好设置（通用开关/数据目录）、回忆（提问/来源打开）。
- 构建：`cmake -S . -B build-web -G Ninja -DCMAKE_BUILD_TYPE=Debug` + `cmake --build build-web` 通过（Qt 6.8 + WebEngineWidgets/WebChannel）。
- 自动化：`ctest --test-dir build-web` 16/16 通过（含新增 `tst_bridge`、`tst_web_scheme`、`tst_bridge_hosts` 与扩充的 `tst_notestore`/`tst_cloud`/`tst_transfer`）；`QT_QPA_PLATFORM=offscreen ./build-web/DNote --smoke-test` 输出 `SMOKE OK`。`tst_bridge_hosts` 通过真实 `WebBridge::request` 验证四个 bridge 的请求、DTO、事件、信号与错误路径。
- 打包：`./scripts/package.sh` 通过，产出 `build-deb/dnote_0.6.53_amd64.deb`（1,801,432 字节，SHA256 `f6408e047993a2e64d2a2865e4644d9445d47189a97c3d516a20efbf3128bc6b`），依赖包含 `libqt6webenginewidgets6`、`libqt6webenginecore6`、`libqt6webenginecore6-bin`、`libqt6webchannel6`。
- 离屏运行时（`QT_QPA_PLATFORM=offscreen` + `QTWEBENGINE_REMOTE_DEBUGGING`，临时 XDG 目录，`unshare -r` 隔离单实例）：
  - 便签页 `dnote://app/index.html` 渲染真实前端与欢迎便签，8 个缩放热区存在；点击进入编辑（工具条 20 个控件）、输入文本后 500ms 防抖保存成功，SQLite 中 `content_json` 与 `content_html` 镜像同步写入文本；切换预设颜色落库；保存状态显示 `已保存`。
  - 便签库页渲染欢迎便签（经 LibraryBridge 摘要数据）；偏好设置页渲染快捷键/通用/AI/云同步页签，切换“拖到屏幕边缘时收纳便签”后 `DNote.conf` 写入 `dockAtEdges=false`；回忆页渲染输入与关闭按钮；三个辅助窗口根节点圆角 16px 且继承无边框置顶阴影壳。
  - `dnote://media/<noteId>/ok.png` 加载成功（1×1 PNG），缺失文件与 `../` 路径均加载失败。
- 独立代码审查：首轮 REQUEST CHANGES，修复数据链路（Markdown 导出 `dnote://media`、云恢复 `content_json`、双格式附件对账）、保存时序/草稿节流、缩放热区、AI 快捷键动态更新、AI 隐藏后状态恢复、辅助窗口无边框壳、便签库摘要增量推送与测试覆盖后，复审 **APPROVED（90/100，安全漏洞 0）**。
- 性能抽样（离屏软件渲染、Debug 构建、单便签窗口）：主进程 + 两个 zygote + renderer 合计 RSS 443.1 MB / PSS 278.2 MB，空闲 CPU 0.4%。空闲 CPU 达标（≤1%），但单窗口 PSS 超过 2.5 目标 ≤160 MB；该数值来自离屏软件渲染 Debug 构建，真实显示/GPU 环境、5 窗口与 10 窗口尚未测量，列为待优化风险。
- 未验证项：真实 X11 桌面交互（透明无边框/置顶/跨桌面/拖动缩放/贴边/中文输入法/托盘与全局热键会话总线）、真实 GPU 渲染下的内存与帧率、Windows MSVC 构建与便携包、AI/云同步网络端到端。
