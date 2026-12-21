# DNote 便签 for Windows

独立的 Windows 桌面便签应用，使用 React、TypeScript、Tiptap 和 Rust / Tauri 2。

## 使用

安装后从开始菜单打开 DNote 便签。首次启动会打开一张可直接输入的便签。通过任务栏通知区域的「DNote 便签」图标访问偏好设置、归档和全局操作。

| 操作 | 默认全局快捷键 |
| --- | --- |
| 新建便签 | Alt+1 |
| 显示所有便签 | Alt+2 |
| 隐藏所有便签 | Alt+3 |

从顶部可拖动、新建、置顶或归档便签。点「…」打开底部操作面板，可换色、设置提醒、暂时收起或删除，按 Esc 取消。偏好设置按通用、快捷键和数据分组，点击「返回」或按 Esc 回到分类列表。拖到屏幕左侧、右侧或顶部可收纳，点击边缘标签展开。每张便签记住位置、尺寸、颜色和透明度。

便签共用一个托盘图标和一个任务栏入口。左键单击托盘图标打开最近使用的便签，右键打开便签概览和操作菜单。按住 Alt 在正文内拖动，或拖动右下角的斜纹手柄，都可以调整窗口大小。

正文和代码默认使用随安装包分发的 JetBrains Mono，中文由本机中文字体补齐。「偏好设置 → 通用」可更改默认正文字体。也可通过「更多格式 → 便签字体」单独设置一张便签。

在正文段首输入 `/`，接着输入“表格”“待办”等关键词，用方向键选择、回车插入。Esc 收起菜单并保留输入的文字。顶部工具栏的「＋」和 Ctrl+/ 也可以打开插入菜单。点进表格后，工具栏会出现「编辑表格」，可以增删行列或切换表头。

选中文字后，可以在选区旁加粗、高亮、改色或添加链接。顶部工具栏提供段落样式，缩窄窗口时可从「更多格式」调整字号、对齐或撤销重做。图片支持选择、粘贴或拖入 PNG、JPEG、WebP 和 GIF，单张最多 10 MB。Ctrl+点击可打开链接。

从 `.md` 文件复制 Markdown 源文，在便签正文按 Ctrl+V，标题、强调、列表、任务框、引用、链接、表格和代码块会转为可编辑的便签内容。在代码块内粘贴可保留源码。

提醒到点会重新显示对应的便签，系统允许通知时还会发送 Windows 通知。点击完成后可在四秒内撤销，也可以随时在归档窗口恢复。

内容和图片默认存放于 `%LOCALAPPDATA%\local.dsticky.windows`。在「偏好设置 → 数据」选择「迁移到其他文件夹」，可以把现有便签和图片迁移到其他盘。应用在选定位置创建「DNote 便签」子目录，并记住位置。

## 开发和打包

目录职责、换行格式和协作约定见 [AGENTS.md](AGENTS.md)。

在 Windows 上安装 Node.js、Rust MSVC 工具链、Visual Studio C++ Build Tools、Windows SDK 和 Edge WebView2 Runtime。具体环境要求见 [Tauri Windows 开发环境](https://v2.tauri.app/start/prerequisites/#windows)。

```powershell
npm ci
npm run tauri dev
npm run package:win
```

x64 安装包默认输出到 `src-tauri/target/release/bundle/nsis/`。双击 `DNote_版本号_x64-setup.exe` 即可安装。安装器会在需要时下载 WebView2。只生成普通安装包也可运行 `npm run tauri build`。

## 检查和发布更新

从托盘的「关于 DNote 便签 → 检查更新」查看新版。点击「更新并重启」后，应用下载并验证安装包签名，等待已打开的便签保存，再启动安装程序。0.2.9 起，Windows 使用 `win` 分支的 `updates/windows/latest.json`。0.2.8 及更早版本读取 GitHub Latest 的 Windows 更新清单，也可从 [GitHub Releases](https://github.com/darlingggg/DNote/releases) 下载新版 Windows 安装包覆盖安装。

1. 在 `win` 分支运行 `npm version patch --no-git-tag-version` 递增应用版本，同步修改 `src-tauri/Cargo.toml` 和 `src-tauri/Cargo.lock` 的包版本。在 `release-notes.json` 以新版本号为键，逐条填写面向用户的改动。「关于」窗口和更新清单共用这些内容。
2. 运行 `npm run package:win`。脚本默认读取发布机上的 `%USERPROFILE%\.tauri\dsticky-windows.key`，生成安装包、同名的 `.exe.sig` 和 `latest.json`。在其他发布机上可通过 `TAURI_SIGNING_PRIVATE_KEY` 指定同一份私钥，加密密钥的密码使用 `TAURI_SIGNING_PRIVATE_KEY_PASSWORD`。请单独备份私钥，仅公钥随仓库分发。
3. 把生成的 `latest.json` 复制到 `updates/windows/latest.json`，和版本变更一起提交。用已登录的 GitHub CLI 在 Git Bash 发布当前提交对应的 Windows 标签和三个附件，并标为 Latest 供旧版获取更新。安装包上传成功后再推送 `win`，0.2.9 及更新版本即可通过分支清单下载该版本。

```bash
version=$(node -p "require('./package.json').version")
assets=src-tauri/target/release/bundle/nsis
git tag "v$version"
git push origin "refs/tags/v$version"
node -p "require('./$assets/latest.json').notes" | gh release create "v$version" \
  --repo darlingggg/DNote --verify-tag --latest \
  --title "DNote 便签 v$version（Windows）" --notes-file - \
  "$assets/DNote_${version}_x64-setup.exe" "$assets/DNote_${version}_x64-setup.exe.sig" "$assets/latest.json" &&
git push origin win
```

点击 Windows 托盘图标可管理便签和偏好设置。虚拟桌面跟随调用 Windows 的虚拟桌面接口，依赖当前桌面的前台窗口可识别。置顶支持普通窗口和一般的无边框全屏，独占全屏和系统安全桌面由 Windows 控制。
