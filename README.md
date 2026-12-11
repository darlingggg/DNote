# DNote 便签 for Windows

独立的 Windows 桌面便签应用，使用 React、TypeScript、Tiptap 和 Rust / Tauri 2。

## 使用

安装后从开始菜单打开 DNote 便签。首次启动会打开一张可直接输入的便签。通过任务栏通知区域的「DNote 便签」图标访问偏好设置、归档和全局操作。

| 操作 | 默认全局快捷键 |
| --- | --- |
| 新建便签 | Alt+1 |
| 显示所有便签 | Alt+2 |
| 隐藏所有便签 | Alt+3 |

顶部可拖动、选色、新建、置顶、设置提醒、隐藏、归档或删除。拖到屏幕左侧、右侧或顶部可收纳，点击边缘标签展开。每张便签记住位置、尺寸、颜色和透明度。

便签窗口会出现在 Windows 任务栏。取消置顶后可点击任务栏里的便签切回。通过底部「更多格式 → 便签字体」可搜索并选择当前电脑安装的字体，选择会随便签保存。

底部工具栏支持标题、文字样式、颜色、字号、高亮、三类列表、代码、图片、链接及撤销重做。缩窄便签时，工具仍可在「更多格式」中使用。可选择、粘贴或拖入 PNG、JPEG、WebP 和 GIF，单张最多 10 MB。编辑时按 Ctrl+点击打开链接。

提醒到点会重新显示对应的便签，系统允许通知时还会发送 Windows 通知。点击完成后可在四秒内撤销，也可以随时在归档窗口恢复。

内容和图片存放于 `%LOCALAPPDATA%\local.dsticky.windows`，也可通过「偏好设置 → 数据」打开目录。

## 开发和打包

目录职责、换行格式和协作约定见 [AGENTS.md](AGENTS.md)。

在 Windows 上安装 Node.js、Rust MSVC 工具链、Visual Studio C++ Build Tools、Windows SDK 和 Edge WebView2 Runtime。具体环境要求见 [Tauri Windows 开发环境](https://v2.tauri.app/start/prerequisites/#windows)。

```powershell
npm ci
npm run tauri dev
npm run tauri build
```

x64 安装包输出到 `src-tauri/target/release/bundle/nsis/`。安装器会在需要时下载 WebView2。

点击 Windows 托盘图标可管理便签和偏好设置。虚拟桌面跟随调用 Windows 的虚拟桌面接口，依赖当前桌面的前台窗口可识别。置顶支持普通窗口和一般的无边框全屏，独占全屏和系统安全桌面由 Windows 控制。
