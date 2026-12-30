# DNote

DNote 是桌面便签应用 [DSticky](https://juejin.cn/post/7685559824034316339) 的跨平台复刻，支持 **Windows 10/11** 与 **Linux X11（DDE/SNI）**，使用 Qt 6 Widgets + C++17 编写。

- 便签数据默认全部保存在本机；
- 可选通过自建 NoteServer 进行账号密码云同步；
- 内置联网更新：支持检查更新、完整包/增量包下载、SHA-256 校验、安装重启，以及启动时静默检查。

详细实现文档见 [`docs/`](docs/)：
- [功能与实现计划](docs/功能与实现计划.md)
- [跨平台实现说明](docs/跨平台实现说明.md)
- [云同步方案](docs/云同步方案.md)
- [更新功能架构指导](docs/更新功能架构指导.md)
- [联网更新 TODO](docs/TODO-联网更新.md)
- [用户手册（详细版）](docs/README.md)

---

## 一、功能使用说明

### 1. 首次启动

首次启动（`Settings::firstRun` 为 `true` 且便签库为空）会自动创建一篇黄色置顶欢迎便签，介绍常用操作；随后 `firstRun` 自动写为 `false`。

之后如果便签数据被清空但 `firstRun=false`，只会创建空白便签，不再生成欢迎便签。

### 2. 便签窗口

一张便签对应一个无边框圆角窗口，支持多窗口并存、四边四角缩放、位置尺寸记忆和拖拽吸附屏幕边缘。

**顶栏按钮**（从左到右）：

- 拖动点阵：按住拖动便签；
- 四色圆点：切换预设便签颜色（黄 / 薄荷绿 / 蓝 / 粉）；
- 外观与编辑（调色板）：打开菜单；
  - 自定义颜色…
  - 便签字体…
  - 透明度
  - 字号
  - 进入编辑（仅在查看模式显示；编辑模式下不显示“退出编辑”）
- 复制为 Markdown；
- 新建便签（弹出位置选择窗）；
- 置顶 / 取消置顶；
- 设置提醒 / 修改提醒；
- 入库（保存到便签库，4 秒内可撤销）；
- 收起（收纳到屏幕边缘胶囊，不改变入库状态和 `location`）。

**查看/编辑双模式**：

- 默认查看模式，点击正文进入编辑模式；
- `Esc` 或点击外部失焦退出编辑；
- 失焦后保留顶栏，隐藏底部编辑工具栏、滚动条和提醒标签；
- 编辑模式下顶部“外观与编辑”菜单不再显示“退出编辑”项。

**编辑能力**：

- 富文本：正文、H1–H3、加粗、斜体、下划线、删除线、四色高亮、待办/无序/有序列表、行内代码、代码块、引用、链接、图片、表格、分隔线、撤销/重做、清除格式；
- `Ctrl+F` 查找当前便签并高亮；`Ctrl+E` 切换行内代码；`Ctrl+S` 手动保存；
- `Ctrl+B` / `Ctrl+U` 加粗/下划线；
- 底部工具栏会随窗口宽度自动收起低频按钮到“更多格式”菜单；
- 输入停止 **500ms** 自动保存；失焦/关闭前立即 flush；
- 中文输入法预编辑阶段直接交给 Qt 处理，避免输入拼音时编辑区闪烁；
- 当正文为中文与英文/数字交界时，支持自动插入中英文空格；行内代码、链接等结构会保持格式；
- 待办支持 `Tab` / `Shift+Tab` 缩进和折叠。

**提醒**：支持 15 分钟后、1 小时后、明天 9 点、自定义时间；到点重新显示便签并发送系统通知。

**AI 助手（`Alt+4` / `Alt+5`）**：

- 在便签中选中文本后按 `Alt+4` 翻译（中英互译），`Alt+5` 翻译讲解（英文句型结构、一词多义、固定搭配与易错点）；
- 结果浮窗默认 **720×405（16:9）**，可拖动、边缘缩放，最小 480×270；
- 浮窗配色跟随当前便签颜色（含自定义颜色）；
- 翻译结果可复制或替换选区；翻译讲解结果可复制/关闭；替换后单步可撤销；
- API Key 实时只读自 OpenCode 配置，不由 DNote 保存。

### 3. 功能中心

通过托盘菜单“功能中心”、全局快捷键 `Alt+6`、命令 `--preferences` 或功能中心按钮打开。Esc 或窗口关闭按钮可关闭；按 Esc 会接受事件并关闭窗口。

侧边栏页面：

1. **便签与操作**：新建便签、显示所有便签、隐藏所有便签、打开便签库、回忆便签；
2. **便签库**：内嵌文件夹树和便签列表（含桌面使用中、胶囊中、已入库便签）；支持按文件夹筛选、查看便签、永久删除；查看/收起不改变入库状态和 `location`；
3. **导入与导出**：导入 Markdown 文件、导入文件夹到便签库（保留目录层级并跳过坏图/非图片附件）、导出 Markdown；
4. **通用**：默认正文字体、边缘收纳；
5. **快捷键**：修改全局快捷键与 AI 快捷键；
6. **数据**：数据目录与便签数量；
7. **AI 与记忆**：OpenCode provider/model、划词翻译/翻译讲解快捷键、便签记忆自动整理开关、整理状态与“立即整理”；
8. **云同步**：NoteServer 地址、账号登录/注册/退出、上传到云端、从云端恢复、取消；
9. **软件更新**：当前版本、检查更新、自动检查更新开关、状态文本、版本说明、下载进度、下载并安装、取消下载、安装并重启、跳过此版本。

侧边栏底部显示 DNote 版本号和退出按钮。

### 4. 便签记忆与回忆

- 本地 SQLite 保存从便签提炼的记忆（摘要、事实、偏好、实体与事件时间）；
- 启动后或 `Ctrl+S` 保存当前便签后，后台线程静默批量整理有变化的便签，不阻塞编辑；待整理达到 10 篇自动最多 10 个 Agent 并发整理，失败按 2s/4s/8s/16s/32s 自动重试最多 5 轮；
- 独立“回忆”小窗可通过功能中心、全局快捷键 `Ctrl+I` 或 `DNote --recall` 打开；
- 优先本地 FTS5 检索，本地无结果时再调用模型解析查询；回答下方展示来源便签卡片，点击可打开原便签。

### 5. 云同步（可选）

连接自建 NoteServer，使用账号 + 密码登录；密码不落盘，登录令牌保存于独立 `cloud.json`（权限 0600）。支持手动上传/恢复，不做后台自动上传。

- 恢复前先下载并校验全部数据，并备份本地 `dnote.db` 与附件到 `backup/cloud-restore-<时间戳>/`，再原子替换；
- 恢复会覆盖本地全部便签、抽取状态、记忆与附件；
- 协议与字段详见 [`docs/云同步方案.md`](docs/云同步方案.md)。

### 6. 托盘与快捷键

- **Windows 托盘**：左键/右键弹出菜单；双击新建便签；菜单包含“功能中心”“关于 DNote”“退出”；
- **Linux**：通过 DDE SNI（`org.kde.StatusNotifierItem`）提供托盘菜单；
- 默认快捷键：
  - `Alt+1` 新建便签
  - `Alt+2` 显示所有便签
  - `Alt+3` 隐藏所有便签
  - `Alt+4` AI 翻译
  - `Alt+5` AI 翻译讲解
  - `Alt+6` 功能中心
  - `Ctrl+I` 回忆便签
- 全局快捷键可在功能中心修改，不能与保留的本地快捷键或 AI 快捷键冲突。

### 7. 命令行参数

```text
DNote.exe / DNote
  --new                 新建便签
  --show-all            显示全部便签
  --hide-all            隐藏全部便签
  --toggle              切换显示/隐藏全部
  --library             打开功能中心便签库页（--archive 为兼容别名）
  --import-library <目录> 导入 Markdown 文件夹到便签库
  --preferences         打开功能中心
  --recall              打开回忆便签
  --quit                退出正在运行的实例
  --version             输出版本
  --smoke-test          无界面冒烟测试
```

单实例：再次启动会通过本地 socket/命名管道把命令发送给已运行实例，不重复开进程。Windows 单实例 key 按当前用户 SID 隔离。

### 8. 数据位置

**Windows**

- 数据目录：`%LOCALAPPDATA%\DNote\`
  - `dnote.db`：便签、抽取状态、记忆与 FTS 索引
  - `attachments\<id>\`：图片等附件
  - `logs\dnote.log`：日志
- 配置文件：`%APPDATA%\DNote\DNote.conf`
- 云同步状态：`%APPDATA%\DNote\cloud.json`

**Linux**

- 数据目录：`~/.local/share/DNote/`（设置 `XDG_DATA_HOME` 时使用 `$XDG_DATA_HOME/DNote/`）
- 配置文件：`~/.config/DNote/DNote.conf`（设置 `XDG_CONFIG_HOME` 时使用 `$XDG_CONFIG_HOME/DNote/DNote.conf`）
- 云同步状态：`~/.config/DNote/cloud.json`
- 附件：`~/.local/share/DNote/attachments/<id>/`

---

## 二、编译、测试与打包

### 依赖

- CMake 3.21+
- C++17 编译器
- Qt 6.5+（Windows 验证版本 Qt 6.7.3；需要 `Widgets Gui Core Network Sql Svg Test`）
- Windows：MSVC 2022 64-bit；可选 **Inno Setup 6**（用于生成安装向导，找不到 `ISCC.exe` 时自动跳过安装包）
- Linux：X11、DBus 开发库（CMake 会检查 `X11` 与 `DBus`），`dpkg-deb` / `desktop-file-validate`（打 deb 需要）

### Linux 编译

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
./build/DNote
```

Release 编译：

```bash
cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-release -j"$(nproc)"
```

### Windows 编译

在 PowerShell 中执行：

```powershell
cmake -S . -B build-win -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_PREFIX_PATH "<Qt>\msvc2022_64"
cmake --build build-win --config Release --parallel
.\build-win\Release\DNote.exe
```

### 运行测试

配置阶段会生成 `ctest` 测试（`tst_editor`、`tst_notemanager`、`tst_update` 等）。Linux 使用：

```bash
QT_QPA_PLATFORM=offscreen ctest --test-dir build-release --output-on-failure
```

Windows 可直接运行需要的测试程序（确保 Qt 的 `bin` 在 `PATH` 中，或使用部署后的目录）：

```powershell
$env:QT_QPA_PLATFORM = "offscreen"
$env:PATH = "F:\Qt6software\6.7.3\msvc2022_64\bin;$env:PATH"
.\build-win-release\Release\tst_editor.exe
.\build-win-release\Release\tst_update.exe
.\build-win-release\Release\tst_notemanager.exe
```

### Linux 打包（deb）

```bash
./scripts/package.sh
```

脚本流程：

1. 解析 `CMakeLists.txt` 中的版本号；
2. CMake Ninja Release 构建；
3. `ctest`、构建 smoke 测试、`desktop-file-validate`；
4. CPack 生成 `build-deb/dnote_<version>_<arch>.deb`；
5. 校验 deb 内版本号与 `--smoke-test`；
6. 计算 SHA-256，输出更新清单 `dist/dnote_<version>_<arch>-update.json`。

可选环境变量：

- `DNOTE_RELEASE_NOTES_FILE`：版本说明文件（UTF-8，写入清单 `releaseNotes`）
- `DNOTE_UPDATE_CHANNEL`：更新渠道，默认 `stable`
- `DNOTE_JOBS`：并行编译任务数，默认 6

### Windows 打包（便携 zip + 更新清单 + 增量包 + 安装包）

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\package-windows.ps1 `
  -QtPrefix "F:\Qt6software\6.7.3\msvc2022_64" `
  -ReleaseNotesFile "C:\path\release-notes.txt"
```

可选参数：

- `-Channel <channel>`：更新渠道，默认 `stable`
- `-BuildDir <dir>`：构建目录，默认 `build-win-release`
- `-DistDir <dir>`：输出目录，默认 `dist`
- `-SkipTests`：跳过 `ctest`（仍执行 smoke 检查）
- `-SkipInstaller`：跳过 Inno Setup 安装向导构建
- `-ReleaseNotesFile <file>`：版本说明（UTF-8）

脚本输出到 `dist/`：

- `DNote-<version>-windows-x64/`：便携目录（含 `DNote.exe`、Qt DLL/插件、`docs/`、`README.md`）
- `DNote-<version>-windows-x64.zip`：完整便携包
- `DNote-<version>-windows-x64-update.json`：更新清单
- `DNote-<version>-windows-x64-from-<上一版本>.zip`：增量包（存在上一版本目录时自动生成）
- `DNote-<version>-windows-x64-setup.exe`：Windows 安装向导（本机存在 Inno Setup 6 的 `ISCC.exe` 时生成）

> 增量包生成规则：打包脚本会在 `dist/` 下寻找版本号低于当前版本的最高 `DNote-*-windows-x64` 目录，比较文件 SHA-256，只压缩新增/变化的文件。
>
> **注意**：不要在 `dist\DNote-<版本>-windows-x64\` 中直接运行程序测试自动更新，因为自动更新会原地覆盖该目录中的 `DNote.exe`，导致下一版本打包时增量对比把上一版本误认为与当前版本相同。测试更新请复制一份到其他目录运行，或保留未改动的上一版本目录。

### Windows 安装包说明

- 使用 Inno Setup 6 构建，脚本：`scripts/dnote-installer.iss`，语言文件：`scripts/ChineseSimplified.isl`；
- 默认安装到当前用户目录 `%LOCALAPPDATA%\Programs\DNote`，**不需要管理员权限**；安装目录对当前用户可写，应用内自动更新可直接覆盖文件；
- 安装向导为中文界面；创建开始菜单快捷方式、可选桌面快捷方式、卸载程序；
- 卸载程序文件名为 `uninstall.exe` / `uninstall.dat`（不是默认的 `unins000.exe`），并同步更新 Windows“应用和功能”中的卸载命令；
- `windeployqt` 收集 Qt 运行依赖并复制 MSVC 运行库；同时保留 `platforms/qoffscreen.dll` 供无头 smoke 检查；
- 安装包图标与可执行文件图标来自 `resources/icons/app/dnote.ico`（由 `dnote.svg` 生成的多尺寸 ico）。

---

## 三、联网更新与服务器发布

### 1. 客户端更新流程

功能中心 → 软件更新：

- **检查更新**：手动检查，不受 24 小时冷却和“跳过版本”限制；失败在页面显示原因；
- **自动检查更新**：默认开启；应用启动 5 秒后后台静默检查；失败只写日志；成功检查后 24 小时内不重复检查；自动检查遇到已跳过版本只更新状态，不提示下载；
- **跳过此版本**：只抑制该版本的自动提示，手动检查仍会显示；
- **下载并安装**：Windows 若清单提供匹配当前版本的 `delta`，只下载增量包（否则下载完整 `package`）；Linux 下载完整 `.deb`；
- 下载超时为**空闲超时**（默认 30 秒，每收到一块数据重置），慢速下载不会因总耗时被中止；
- 下载到系统临时目录 `DNote-updates/`，校验文件大小和 SHA-256；失败/取消会删除残留文件；
- **安装并重启**：
  - Windows：退出后由 PowerShell 脚本等待进程结束，备份 `DNote.exe`，按相对路径覆盖安装目录文件并重新启动；
  - Linux：写入临时 shell 脚本，退出后通过 `pkexec apt-get install -y <deb>` 安装并重启（需要系统授权及 `pkexec`/`apt-get`）；
- 默认更新服务器：`https://8.141.113.19`（复用 NoteServer）。

设置项（`DNote.conf`）：

| 键 | 默认值 | 说明 |
| --- | --- | --- |
| `update/autoCheck` | `true` | 启动后是否自动检查 |
| `update/channel` | `stable` | 更新渠道 |
| `update/serverUrl` | `https://8.141.113.19` | NoteServer 地址（测试可覆盖） |
| `update/skippedVersion` | 空 | 已跳过版本 |
| `update/lastCheckAt` | 空 | 最近一次成功检查时间（UTC ISO） |

安全约束：仅允许 HTTPS（本机回环 `127.0.0.1`/`localhost` 的 HTTP 仅用于测试），不忽略 TLS 错误，最多 5 次安全重定向，清单上限 256 KB，安装包上限 4 GiB，拒绝非法版本/SHA-256/文件名/路径。

### 2. NoteServer 接口与目录

默认服务器 `https://8.141.113.19`（nginx 反向代理到 `127.0.0.1:18080`，Go 服务 `noteserver.service` 以 `deploy` 用户运行，工作目录 `/srv/noteserver`）。

更新接口：

- `GET /api/v1/update/latest?platform=windows&arch=x64&channel=stable`
  - 返回清单 JSON；参数不合法 `400 invalid_request`；无匹配清单 `404 update_not_found`；清单非法/过大 `500 internal_error`；
- `GET|HEAD /downloads/{name}`
  - 返回安装包/增量包/安装器；校验安全文件名，支持 `Range`；不存在 `404 not_found`。

服务器目录布局：

```text
/srv/noteserver/
  bin/noteserver
  .env
  logs/server.log
  updates/
    latest/windows/x64/stable.json
    downloads/
      DNote-<version>-windows-x64.zip
      DNote-<version>-windows-x64-from-<prev>.zip
      DNote-<version>-windows-x64-setup.exe
```

清单示例：

```json
{
  "version": "0.6.63",
  "channel": "stable",
  "platform": "windows",
  "arch": "x64",
  "publishedAt": "2026-12-27T13:49:26Z",
  "mandatory": false,
  "package": {
    "url": "https://8.141.113.19/downloads/DNote-0.6.63-windows-x64.zip",
    "size": 48222056,
    "sha256": "<64位hex>"
  },
  "releaseNotes": "……",
  "delta": {
    "fromVersion": "0.6.62",
    "url": "https://8.141.113.19/downloads/DNote-0.6.63-windows-x64-from-0.6.62.zip",
    "size": 1441984,
    "sha256": "<64位hex>"
  },
  "installer": {
    "url": "https://8.141.113.19/downloads/DNote-0.6.63-windows-x64-setup.exe",
    "size": 41152832,
    "sha256": "<64位hex>"
  }
}
```

- 旧客户端会忽略 `delta` / `installer` 字段并使用完整包；
- 仅修改客户端版本时不需要重启 NoteServer（静态更新文件按请求读取）。

### 3. 发布新版本到 NoteServer（Windows）

1. 修改 `CMakeLists.txt` 版本号并打包（见上文），得到 `dist/DNote-<version>-windows-x64*` 文件；
2. 上传并安装到服务器（SSH 已配置 `root@8.141.113.19`）：

```powershell
$version = "0.6.64"
$prev = "0.6.63"

scp "dist\DNote-$version-windows-x64.zip" `
    "dist\DNote-$version-windows-x64-from-$prev.zip" `
    "dist\DNote-$version-windows-x64-setup.exe" `
    "dist\DNote-$version-windows-x64-update.json" `
    root@8.141.113.19:/root/

ssh root@8.141.113.19 "set -e; \
  install -m 644 -o deploy -g deploy \
    /root/DNote-$version-windows-x64.zip \
    /root/DNote-$version-windows-x64-from-$prev.zip \
    /root/DNote-$version-windows-x64-setup.exe \
    /srv/noteserver/updates/downloads/; \
  install -m 644 -o deploy -g deploy \
    /root/DNote-$version-windows-x64-update.json \
    /srv/noteserver/updates/latest/windows/x64/stable.json; \
  rm -f /root/DNote-$version-windows-x64*.zip /root/DNote-$version-windows-x64-setup.exe /root/DNote-$version-windows-x64-update.json; \
  systemctl is-active noteserver"
```

3. 验证：

```powershell
curl.exe -sS "https://8.141.113.19/api/v1/update/latest?platform=windows&arch=x64&channel=stable"
curl.exe -sS -I "https://8.141.113.19/downloads/DNote-$version-windows-x64-setup.exe"
ssh root@8.141.113.19 "sha256sum /srv/noteserver/updates/downloads/DNote-$version-windows-x64*.zip /srv/noteserver/updates/downloads/DNote-$version-windows-x64-setup.exe"
```

核对清单里的 `package.sha256`、`delta.sha256`、`installer.sha256` 与服务器文件一致。

发布 Linux 版本时，将 `scripts/package.sh` 生成的 `dist/dnote_<version>_<arch>-update.json` 和 `build-deb/dnote_<version>_<arch>.deb` 上传到服务器：

```bash
scp build-deb/dnote_<version>_<arch>.deb dist/dnote_<version>_<arch>-update.json root@8.141.113.19:/root/
ssh root@8.141.113.19 "set -e; \
  install -m 644 -o deploy -g deploy /root/dnote_<version>_<arch>.deb /srv/noteserver/updates/downloads/; \
  install -m 644 -o deploy -g deploy /root/dnote_<version>_<arch>-update.json /srv/noteserver/updates/latest/linux/<arch>/stable.json; \
  rm -f /root/dnote_<version>_<arch>.deb /root/dnote_<version>_<arch>-update.json"
```

（Linux 清单中的 `platform=linux`，`arch` 使用 `dpkg --print-architecture`，如 `amd64`。）

### 4. NoteServer 服务端代码更新

NoteServer 源码仓库：`git@github.com:xyhez/NoteServer.git`，本地路径 `F:\LreanProject\DNote\NoteServer`。

更新服务端二进制步骤：

```powershell
# 在 NoteServer 仓库执行
$env:GOOS="linux"; $env:GOARCH="amd64"; $env:CGO_ENABLED="0"
go build -trimpath -ldflags "-s -w" -o noteserver-linux-amd64 ./cmd/noteserver

scp noteserver-linux-amd64 root@8.141.113.19:/root/noteserver-new
ssh root@8.141.113.19 "set -e; \
  cp -a /srv/noteserver/bin/noteserver /srv/noteserver/bin/noteserver.bak-\$(date +%Y%m%d-%H%M%S); \
  install -m 755 -o root -g root /root/noteserver-new /srv/noteserver/bin/noteserver; \
  rm -f /root/noteserver-new; \
  systemctl restart noteserver; \
  sleep 2; systemctl is-active noteserver; \
  tail -n 5 /srv/noteserver/logs/server.log"
```

NoteServer 环境变量（`/srv/noteserver/.env`，0600，不提交仓库）：

- `DATABASE_URL`（必填）
- `DNOTE_LISTEN_ADDR`（默认 `127.0.0.1:18080`）
- `DNOTE_MAX_SNAPSHOT_BYTES`（默认 64 MiB）
- `DNOTE_MAX_BLOB_BYTES`（默认 10 MiB）
- `DNOTE_PER_USER_QUOTA_BYTES`（默认 1 GiB）
- `DNOTE_SESSION_TTL_HOURS`（默认 720）
- `DNOTE_LOGIN_RATE_LIMIT` / `DNOTE_REGISTER_RATE_LIMIT`
- `DNOTE_UPDATE_DIR`（默认 `updates`，相对工作目录 `/srv/noteserver`）

### 5. 常见更新问题

- **检查更新返回 HTTP 404**：NoteServer 未部署对应平台/架构/渠道的清单，或 `stable.json` 路径不正确；
- **自动检查没有提示**：自动检查默认静默（只更新功能中心状态与日志），且 24 小时内不重复检查；
- **增量包没有生成**：`dist/` 中不存在上一版本目录，或上一版本目录被自动更新原地覆盖；
- **安装按钮不可用**：Windows 安装目录不可写或缺少 PowerShell；Linux 缺少 `pkexec`/`apt-get`，页面会显示原因提示；
- **下载超时**：超时为空闲超时，网络长时间无数据才会失败，可重新下载或检查服务器状态。

---

## 四、许可证与致谢

- 图标：Lucide 0.545.0（ISC License）
- 字体：JetBrains Mono（SIL OFL 1.1）
- 许可证文件见 `docs/licenses/`
