# TODO-跨平台改造

## 当前进度

- 已完成：
  - 跨平台改造架构文档 `docs/跨平台改造架构指导.md` 已完成 Review 并确认。
  - 8 项架构决策已确认，详见架构文档「11.2 已确认决策」。
  - Phase 1.1–1.3：X11/DBus 实现归位 `src/platform/linux/`，新增 `Platform::Window`、`GlobalHotkey`、`TrayBackend`、`Notification`、`currentUserToken()` 接口与工厂；CMake 按平台拆分 `dnote_platform`、依赖、测试和 Linux 安装/CPack 规则，Windows 后端可编译。
  - Phase 2.1–2.4：Windows 窗口样式/置顶/当前桌面降级、`RegisterHotKey` 快捷键、`QSystemTrayIcon` 托盘与共享图标、`QSystemTrayIcon` 通知、基于用户 SID 的单实例与命名管道收发修复。
  - Phase 3.1–3.3：`Paths` 平台化（Linux XDG / Windows `%LOCALAPPDATA%` + `%APPDATA%`）、OpenCode 配置路径统一与缺失提示、Windows 中文字体回退、平台中性文案、测试 `/tmp` 与 POSIX 权限假设清理，新增 `tst_paths`。
  - Phase 4.1：新增 `scripts/package-windows.ps1`，Release 构建/ctest/smoke/`windeployqt`/MSVC 运行库复制/便携 zip 已跑通；README、docs/README 与架构文档实施状态已更新。
  - Windows 验证结果：MSVC 2022 + Qt 6.7.3 Debug 与 Release 构建通过；12 个通用测试全部通过（`tst_tray` 仅 Linux）；Debug/Release smoke 输出 `SMOKE OK`；便携包在无 Qt PATH 环境下通过 smoke。
- 未完成：
  - Phase 4.2.1：Linux 端动态构建、完整 `ctest`、offscreen smoke、`./scripts/package.sh` 与 X11 手工回归尚未执行（当前环境无 Linux X11/WSL 发行版）。
  - Windows 人工实机验收项（托盘鼠标交互、真实按键快捷键、通知气泡、DPI/多显示器、单实例 CLI 跨进程切换等）待目标机器确认。
- 已知风险：
  - Windows 虚拟桌面常驻/全屏置顶仅做阶段性降级，不要求本轮与 Linux 完全等价。
  - Windows 通知通过 `QSystemTrayIcon::showMessage`，可能受系统专注助手/通知设置影响；不可用时仅记录警告，不影响便签显示。
  - Linux 代码路径虽保持行为不变，但 `X11WindowIntegration::prepare` 已恢复覆盖层初始 skip-taskbar/above 状态，仍需 Linux 实机回归确认时序。
- 本轮范围：
  - 代码实现与 Windows 自动化/便携包验证已完成；下一步在 Linux X11 环境补做 Phase 4.2.1 与 Windows 手工验收项。

## 已确认决策摘要

1. 本轮目标平台：Linux X11 + Windows 10/11；macOS 只保留接口，不实现。
2. Windows 工具链：MSVC 2022 64-bit + Qt 6.5+；Ninja / Visual Studio 生成器均可。
3. 托盘：Linux 保留 SNI/DDE 后端，Windows 使用 `QSystemTrayIcon` 后端。
4. Windows 目录：数据 `%LOCALAPPDATA%\DNote`，配置 `%APPDATA%\DNote`。
5. OpenCode 配置：按 Windows 实际配置路径读取，找不到时提供可配置/提示路径。
6. Windows 平台差异：接受当前桌面置顶/任务栏隐藏优先，跨虚拟桌面/全屏之上后续完善。
7. 打包：首期交付便携包（`windeployqt` 复制依赖），安装包后续增强。
8. 源码迁移：`X11Window`、`X11Hotkey`、`DBusMenu`、`StatusNotifierItem` 迁入 `src/platform/linux/`，只改 include 和 CMake，不改 Linux 行为。

## 执行约定

- 每完成一个可验收点后，更新本文件对应复选框及「当前进度」。
- 每步先做静态检查：

  ```powershell
  git diff --check -- <修改文件>
  git status --short -- <相关文件>
  ```

- 每步按需执行对应平台的构建、测试和手工验收；修改范围超出当前步骤时必须先说明原因并征求确认。
- 不修改 Linux 现有数据目录、设置键名、功能行为和 `./scripts/package.sh` 打包流程。
- 以下 Commit message 为建议文本，可按实际改动微调，但需保留 Conventional Commits 风格和变更说明。

---

## Phase 1：构建解耦与平台接口骨架

### Phase 1.1：Linux 平台实现归位（不改行为）

- [x] **Phase 1.1.1：迁移 X11 窗口与快捷键文件到 `src/platform/linux/`**
  - 目标：移动 `X11Window`、`X11Hotkey` 实现到 Linux 平台目录，更新 include 和 CMake，Linux 行为保持不变。
  - 修改文件：
    - 移动 `src/platform/X11Window.h/.cpp` -> `src/platform/linux/X11Window.h/.cpp`
    - 移动 `src/platform/X11Hotkey.h/.cpp` -> `src/platform/linux/X11Hotkey.h/.cpp`
    - 修改 `src/ui/OverlayWindow.cpp`、`src/ui/NoteWindow.cpp`、`src/app/AppController.cpp/.h`
    - 修改 `CMakeLists.txt`
  - 验收标准：Linux 能正常配置、编译；所有现有测试通过；X11 窗口状态和全局快捷键行为无变化。
  - 测试流程：
    - `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug`
    - `cmake --build build -j"$(nproc)"`
    - `ctest --test-dir build --output-on-failure`
    - `QT_QPA_PLATFORM=offscreen ./build/DNote --smoke-test`
    - 手工验证：新建便签、置顶切换、全局快捷键 `Alt+1/2/3`、`Ctrl+I`（Linux X11 环境）。
  - Commit message：
    ```text
    refactor(platform): 迁移 X11 窗口与快捷键实现到 platform/linux

    - 移动 X11Window/X11Hotkey 源文件到平台目录
    - 更新调用方 include 与 CMake 源文件列表
    - 保持 Linux 行为不变，现有测试全部通过
    ```

- [x] **Phase 1.1.2：迁移 Linux 托盘 SNI/D-Bus 实现到 `src/platform/linux/`**
  - 目标：将 `DBusMenu`、`StatusNotifierItem` 从 `src/app` 迁入 Linux 平台目录，先保持现有装配方式不变。
  - 修改文件：
    - 移动 `src/app/DBusMenu.h/.cpp` -> `src/platform/linux/DBusMenu.h/.cpp`
    - 移动 `src/app/StatusNotifierItem.h/.cpp` -> `src/platform/linux/StatusNotifierItem.h/.cpp`
    - 修改 `src/app/TrayController.h/.cpp`、`tests/tst_tray.cpp`
    - 修改 `CMakeLists.txt`
  - 验收标准：Linux 托盘仍能在 DDE/SNI 环境注册；菜单动作正常；`tst_tray` 通过。
  - 测试流程：
    - Linux 构建和 `ctest --test-dir build --output-on-failure`
    - 重点运行 `ctest --test-dir build -R tst_tray --output-on-failure`
    - 手工验证：SNI 托盘图标出现、右键/左键菜单、退出动作。
  - Commit message：
    ```text
    refactor(platform): 迁移 Linux 托盘实现到 platform/linux

    - 移动 DBusMenu 与 StatusNotifierItem 到平台目录
    - 更新 TrayController、tst_tray 与 CMake 引用
    - Linux SNI 行为保持不变
    ```

### Phase 1.2：平台接口收口（Linux 后端）

- [x] **Phase 1.2.1：抽取窗口平台接口 `Platform::Window`**
  - 目标：业务和 UI 通过平台无关接口设置便签/悬浮层窗口状态，Linux 后端复用现有 `X11Window`；保留 Windows 映射后的时序处理能力。
  - 修改文件：
    - 新增 `src/platform/WindowIntegration.h`
    - 新增 `src/platform/linux/X11WindowIntegration.cpp`（实现 `Platform::Window`，内部调用 `X11Window`）
    - 修改 `src/ui/OverlayWindow.h/.cpp`（委托到 `Platform::Window`）
    - 修改 `src/ui/NoteWindow.cpp`（移除 `platform/linux/X11Window.h` 直接 include）
    - 修改 `CMakeLists.txt`
  - 验收标准：`src/ui`、`src/controller`、`src/app` 不再直接依赖 `platform/linux/X11Window.h`；Linux 窗口类型、置顶、跳过任务栏、跨桌面和悬浮层行为不变。
  - 测试流程：
    - Linux 构建、完整 `ctest`
    - 手工 `xprop` 检查便签窗口 `_NET_WM_WINDOW_TYPE`、`_NET_WM_STATE`、`_NET_WM_DESKTOP`
    - 手工验证：置顶切换、收纳条悬停预览、点击穿透、窗口显示/隐藏。
  - Commit message：
    ```text
    refactor(platform): 抽取跨平台窗口状态接口

    - 新增 Platform::Window 窗口角色与状态接口
    - Linux 后端封装现有 X11Window 实现
    - 移除 UI 层对 X11 头文件的直接依赖
    ```

- [x] **Phase 1.2.2：抽取全局快捷键接口 `Platform::GlobalHotkey`**
  - 目标：将 `AppController` 对 `X11Hotkey` 具象线程类的依赖改为 `GlobalHotkey` 抽象 + 工厂创建；Linux 后端内部继续封装现有抓键线程。
  - 修改文件：
    - 新增 `src/platform/GlobalHotkey.h`
    - 重命名/调整 `src/platform/linux/X11Hotkey.h/.cpp` -> `src/platform/linux/X11GlobalHotkey.h/.cpp`，实现 `GlobalHotkey`
    - 修改 `src/app/AppController.h/.cpp`
    - 修改 `CMakeLists.txt`
  - 验收标准：`AppController` 不依赖 `X11Hotkey` 类型和线程 `wait()`；偏好设置打开时暂停快捷键、关闭后恢复的行为保持不变。
  - 测试流程：
    - Linux 构建、`ctest --test-dir build --output-on-failure`
    - 手工验证：默认快捷键触发；偏好设置中修改快捷键后立即生效；打开偏好设置时不再触发全局快捷键。
  - Commit message：
    ```text
    refactor(platform): 抽取全局快捷键抽象接口

    - 新增 GlobalHotkey 基类与平台工厂
    - 将 X11Hotkey 封装为 Linux 后端实现
    - AppController 仅依赖平台无关快捷键接口
    ```

- [x] **Phase 1.2.3：抽取托盘后端接口 `TrayBackend`**
  - 目标：`TrayController` 只负责构建菜单和绑定业务信号，Linux SNI 注册逻辑下沉到 `SniTrayBackend`。
  - 修改文件：
    - 新增 `src/platform/TrayBackend.h`
    - 新增 `src/platform/linux/SniTrayBackend.h/.cpp`
    - 修改 `src/app/TrayController.h/.cpp`
    - 修改 `tests/tst_tray.cpp`（如需调整 include/构造方式）
    - 修改 `CMakeLists.txt`
  - 验收标准：`TrayController` 不直接 include `DBusMenu`/`StatusNotifierItem`；Linux 托盘菜单全部动作和 DDE SNI 行为保持不变。
  - 测试流程：
    - Linux 构建、`ctest --test-dir build --output-on-failure`
    - 重点运行 `tst_tray`
    - 手工验证托盘全部菜单动作（偏好设置、新建、显示/隐藏、便签库、导入导出、关于、退出）。
  - Commit message：
    ```text
    refactor(platform): 将托盘动作与平台托盘后端解耦

    - 新增 TrayBackend 抽象与 Linux SNI 后端
    - TrayController 仅保留菜单和业务信号编排
    - 保持 DDE 托盘注册与菜单行为不变
    ```

- [x] **Phase 1.2.4：抽取通知门面与用户标识接口**
  - 目标：通知调用不再直接依赖 D-Bus 实现；单实例 key 不再依赖 `unistd.h/getuid()`。
  - 修改文件：
    - 新增 `src/platform/Notification.h`
    - 迁移/新增 `src/platform/linux/FreedesktopNotification.cpp`
    - 删除或改造 `src/app/Notification.h/.cpp`，修改 `src/controller/NoteManager.cpp` include
    - 新增 `src/platform/UserIdentity.h`、`src/platform/linux/LinuxUserIdentity.cpp`
    - 修改 `src/main.cpp`
    - 修改 `CMakeLists.txt`
  - 验收标准：Linux 提醒通知仍通过 `org.freedesktop.Notifications` 异步发送；单实例 key 仍按当前用户隔离；业务代码不直接依赖 QtDBus 或 `unistd.h`。
  - 测试流程：
    - Linux 构建、完整 `ctest`
    - `QT_QPA_PLATFORM=offscreen ./build/DNote --smoke-test`
    - 手工验证：提醒到期通知出现；已有实例运行时执行 `./build/DNote --new`/`--show-all` 复用现有实例。
  - Commit message：
    ```text
    refactor(platform): 抽取通知与用户标识平台接口

    - 新增 Notification 门面和 Linux Freedesktop 通知实现
    - 新增 currentUserToken 统一单实例用户 key
    - 移除 main.cpp 对 unistd.h/getuid 的直接依赖
    ```

### Phase 1.3：CMake 平台拆分与 Windows 最小可构建

- [x] **Phase 1.3.1：CMake 平台分支、`dnote_platform` 目标与 Windows 最小后端**
  - 目标：按平台只编译对应后端；Linux 依赖 X11/QtDBus，Windows 依赖 Win32/Qt；新增 Windows 最小后端，使 Windows 能编译启动基本便签窗口（复杂系统能力在 Phase 2 补齐）；同时裁剪平台专属测试和 Linux 打包规则。
  - 修改文件：
    - 修改 `CMakeLists.txt`：
      - 公共 Qt 组件与平台条件组件分离
      - 新增/调整 `dnote_platform` 静态库
      - 仅 Linux 查找 X11、Qt6::DBus 并编译 `src/platform/linux`
      - 仅 Windows 编译 `src/platform/windows`
      - `tst_tray` 仅在 Linux 构建
      - `tst_dock`、`tst_notemanager` 改为链接平台无关目标/platform target
      - `desktop` 安装规则、`CPACK_GENERATOR "DEB"` 仅在 Linux 生效
      - `QT_QPA_PLATFORM=offscreen` 仅 Linux 测试设置，或按平台设置可用的测试环境
    - 新增 `src/platform/windows/Win32Window.h/.cpp`（最小窗口角色实现）
    - 新增 `src/platform/windows/Win32GlobalHotkey.h/.cpp`（最小可构建实现，Phase 2 补全注册逻辑）
    - 新增 `src/platform/windows/WindowsTrayBackend.h/.cpp`（最小 `QSystemTrayIcon` 实现）
    - 新增 `src/platform/windows/WindowsNotification.cpp`（最小可构建实现）
    - 新增 `src/platform/windows/WindowsUserIdentity.cpp`（Windows 用户标识）
  - 验收标准：
    - Linux 全部现有测试、offscreen smoke 通过；`desktop`/deb 安装规则不在 Windows 生效。
    - Windows 上使用 MSVC 2022 + Qt 6.5+ 可完成 CMake configure/build，生成 `DNote.exe` 并能启动、显示便签、编辑并保存到 SQLite。
    - 业务模块不直接 include X11/DBus/Win32 头文件。
  - 测试流程：
    - Linux：构建、`ctest`、offscreen smoke；手工确认 `./scripts/package.sh` 的配置阶段不被破坏。
    - Windows：
      - `cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_PREFIX_PATH="<Qt>/msvc2022_64"`
      - `cmake --build build-win`
      - 启动 `build-win/DNote.exe`，新建/编辑/关闭重开便签，确认数据写入 Windows 数据目录。
      - 静态 grep 检查业务目录无 `X11/Xlib.h`、`QDBus`、`windows.h` 直接 include。
  - Commit message：
    ```text
    build(platform): 拆分平台构建目标并加入 Windows 最小后端

    - CMake 按平台选择 X11/DBus 或 Win32 平台后端
    - 新增 Windows 最小窗口/快捷键/托盘/通知/用户标识实现
    - 裁剪平台专属测试与 Linux deb 安装规则
    - 保持 Linux 构建、测试与 smoke 通过
    ```

---

## Phase 2：Windows 系统集成补齐

### Phase 2.1：Windows 窗口行为

- [x] **Phase 2.1.1：完善 `Win32Window` 窗口状态实现**
  - 目标：实现便签窗口和悬浮层的 Windows 原生行为：无边框置顶、隐藏任务栏入口、悬浮层不抢焦点/鼠标穿透、显示后状态保持。
  - 修改文件：
    - 修改 `src/platform/windows/Win32Window.h/.cpp`
    - 必要时修改 `src/platform/WindowIntegration.h`（仅当接口需要平台能力查询）
    - 必要时修改 `src/ui/NoteWindow.cpp`、`src/ui/DockRail.cpp`（仅修复平台交互差异，不改变 Linux 行为）
  - 验收标准：Windows 上便签置顶切换生效；便签不出现在任务栏；收纳条/预览不抢焦点且点击穿透；窗口显示/隐藏后样式不丢失。
  - 测试流程：
    - Windows 手工验收：便签创建/显示/隐藏/置顶切换；收纳到边缘条并悬停预览；多显示器移动；DPI 100%/125%/150% 下拖动和缩放。
    - Linux 构建、`ctest`、offscreen smoke 回归。
  - Commit message：
    ```text
    feat(windows): 实现 Win32 窗口状态集成

    - 通过原生窗口样式隐藏任务栏入口
    - 实现置顶切换与悬浮层不激活/鼠标穿透
    - 窗口显示后保持平台状态一致
    ```

- [x] **Phase 2.1.2：Windows 平台能力降级与验证**
  - 目标：按已确认决策处理 Windows 与 Linux 的能力差异；对跨虚拟桌面常驻/全屏应用之上可见不做伪实现，明确后续可扩展点。
  - 修改文件：
    - 修改 `src/platform/windows/Win32Window.cpp`
    - 如需要，补充 `docs/README.md` 中的平台差异说明（完整文档收尾在 Phase 4）
  - 验收标准：`Platform::Window::supports()` 返回符合实际的能力结果；Windows 上便签默认在当前虚拟桌面正常显示和置顶，不因不支持的原子/API 崩溃或阻塞；已知限制被记录。
  - 测试流程：
    - Windows：在多个虚拟桌面之间切换、普通窗口与全屏/最大化窗口场景下验证不崩溃、置顶行为符合降级说明。
    - Linux：`ctest` 回归。
  - Commit message：
    ```text
    feat(windows): 明确窗口能力边界与降级行为

    - 按实际支持情况返回窗口能力查询结果
    - 不支持的跨虚拟桌面/全屏置顶场景安全降级
    - 记录 Windows 与 Linux 的行为差异
    ```

### Phase 2.2：Windows 全局快捷键

- [x] **Phase 2.2.1：实现 `Win32GlobalHotkey`**
  - 目标：使用 `RegisterHotKey`/`UnregisterHotKey` 实现全局快捷键，映射 `QKeySequence`，在 Windows 消息循环中接收 `WM_HOTKEY` 并发出 `triggered(action)`。
  - 修改文件：
    - 修改 `src/platform/windows/Win32GlobalHotkey.h/.cpp`
    - 修改 `CMakeLists.txt`（如需链接 Win32 库/添加原生事件过滤器依赖）
  - 验收标准：默认 `Alt+1/2/3`、`Ctrl+I` 在 Windows 可触发对应动作；`stop()` 后不再触发；注册冲突时 `start()` 返回失败并给出错误信息，不崩溃、不阻塞启动。
  - 测试流程：
    - Windows：启动后验证四条默认快捷键；修改系统/其他应用占用同一组合键后验证失败降级；退出应用后重新登录验证快捷键释放。
    - Linux：完整 `ctest` 和快捷键手工回归。
  - Commit message：
    ```text
    feat(windows): 实现 Win32 全局快捷键后端

    - 使用 RegisterHotKey 注册动作快捷键
    - 原生事件过滤器处理 WM_HOTKEY 并分发动作
    - 处理注册冲突与停止/重启生命周期
    ```

- [x] **Phase 2.2.2：快捷键设置、暂停与错误提示验收修复**
  - 目标：确保 Windows 下偏好设置修改快捷键、打开偏好设置暂停、关闭恢复、重启后保持设置的行为与 Linux 一致。
  - 修改文件：
    - 视验收结果修改 `src/app/AppController.cpp`、`src/ui/PreferencesWindow.cpp`
    - 必要时修改 `src/platform/windows/Win32GlobalHotkey.cpp`
  - 验收标准：偏好设置内修改任一条快捷键立即生效；设置窗口打开期间全局快捷键不会抢占按键；冲突快捷键不会破坏应用其他功能；重启后设置持久化。
  - 测试流程：
    - Windows：打开偏好设置 -> 录制新快捷键 -> 关闭窗口触发新快捷键 -> 重启应用验证；输入与已占用快捷键冲突的组合验证提示/拒绝逻辑；检查无崩溃。
    - Linux：相同流程回归。
  - Commit message：
    ```text
    fix(windows): 完善快捷键偏好设置与暂停恢复流程

    - 对齐 Windows 与 Linux 的快捷键修改/暂停/恢复行为
    - 处理快捷键冲突错误提示与应用启动降级
    - 验证重启后快捷键设置持久化
    ```

### Phase 2.3：Windows 托盘

- [x] **Phase 2.3.1：完善 `WindowsTrayBackend` 与托盘图标资源**
  - 目标：使用 `QSystemTrayIcon` + 现有 `TrayController` 菜单实现 Windows 托盘；提供非空的跨平台应用图标资源；复用全部菜单业务信号。
  - 修改文件：
    - 修改 `src/platform/windows/WindowsTrayBackend.h/.cpp`
    - 修改 `resources/dnote.qrc`（将应用 SVG 图标加入 qrc 或新增 Windows 可用图标资源）
    - 如需要，新增/调整图标文件（如 `resources/icons/app/dnote.svg`）
    - 必要时修改 `src/app/TrayController.cpp`（仅处理图标/平台差异）
  - 验收标准：Windows 任务栏通知区域显示 DNote 图标；右键菜单完整显示并可执行全部动作；左键/双击行为符合已确认方案（默认左键菜单、双击新建、右键菜单）；退出后图标消失。
  - 测试流程：
    - Windows：点击托盘全部菜单项，验证新建、显示/隐藏、便签库、导入导出、偏好设置、关于、退出；验证托盘图标资源不空白；重启应用和资源管理器重启后托盘注册正常。
    - Linux：`tst_tray` 与 Linux 托盘手工回归。
  - Commit message：
    ```text
    feat(windows): 实现 Windows 系统托盘后端

    - 使用 QSystemTrayIcon 呈现托盘图标与菜单
    - 复用 TrayController 全部动作信号
    - 补充跨平台应用图标资源供托盘使用
    ```

### Phase 2.4：Windows 通知与单实例

- [x] **Phase 2.4.1：实现 Windows 通知后端**
  - 目标：`Platform::Notification::send()` 在 Windows 通过系统托盘通知/原生通知展示提醒，保持非阻塞且不额外创建持久托盘图标。
  - 修改文件：
    - 修改 `src/platform/windows/WindowsNotification.cpp`
    - 必要时修改 `src/platform/windows/WindowsTrayBackend.h/.cpp`、`src/platform/Notification.h`
  - 验收标准：便签提醒到点后便签重新显示并出现 Windows 系统通知；通知失败不影响主流程；不出现重复托盘图标或阻塞 GUI。
  - 测试流程：
    - Windows：设置 15 分钟/1 小时/自定义提醒，等待触发验证便签显示与通知；重复触发多次确认无崩溃；检查托盘图标没有重复。
    - Linux：提醒通知回归。
  - Commit message：
    ```text
    feat(windows): 实现 Windows 系统通知

    - 将通知门面接入 Windows 托盘/系统通知能力
    - 保持异步发送与失败降级
    - 避免重复托盘图标和界面阻塞
    ```

- [x] **Phase 2.4.2：Windows 单实例与命令行行为验收修复**
  - 目标：确保 Windows 下基于 `Platform::currentUserToken()` 的单实例 key、过期 socket 清理和全部命令行参数行为与 Linux 一致。
  - 修改文件：
    - 修改 `src/platform/windows/WindowsUserIdentity.cpp`
    - 必要时修改 `src/main.cpp`、`src/app/SingleInstance.cpp`
    - 必要时更新 `tests/tst_singleinstance.cpp`
  - 验收标准：重复启动 `DNote.exe` 不产生第二个进程；后启动实例能把 `--new`、`--show-all`、`--hide-all`、`--toggle`、`--library`、`--preferences`、`--recall`、`--quit` 传给已运行实例；异常退出后的旧 socket 可自动清理。
  - 测试流程：
    - Windows：启动主实例后逐条执行带参数的 `DNote.exe`；强杀进程后再次启动验证能恢复；不同 Windows 用户账户下验证实例互不干扰。
    - Linux：`tst_singleinstance`、完整 `ctest` 和 CLI 回归。
  - Commit message：
    ```text
    fix(windows): 完善单实例与命令行转发行为

    - 使用 Windows 用户标识隔离单实例 key
    - 验证过期 socket 清理与重新监听
    - 对齐全部命令行参数行为
    ```

---

## Phase 3：路径、配置、字体与平台体验统一

### Phase 3.1：路径与 OpenCode 配置

- [x] **Phase 3.1.1：`Paths` 实现平台化路径规则**
  - 目标：Linux 保持 `$XDG_DATA_HOME/DNote`、`$XDG_CONFIG_HOME/DNote/DNote.conf` 及默认 `~/.local/share`/`~/.config` 行为；Windows 使用 `%LOCALAPPDATA%\DNote` 和 `%APPDATA%\DNote`；目录权限逻辑区分平台。
  - 修改文件：
    - 修改 `src/util/Paths.h/.cpp`
    - 新增 `tests/tst_paths.cpp`（验证 Linux XDG 环境覆盖与 Windows 路径规则，按平台条件断言）
    - 修改 `CMakeLists.txt`（加入测试目标）
  - 验收标准：Linux 数据/设置路径与现状完全一致，旧数据无需迁移；Windows 新路径可创建数据库、附件、设置和备份目录；无业务代码自行读取 XDG/Win 环境变量。
  - 测试流程：
    - Linux：`ctest --test-dir build -R tst_paths`、完整 `ctest`；将已有旧数据目录放入环境验证可直接读取。
    - Windows：运行 `tst_paths`，启动应用检查 `%LOCALAPPDATA%\DNote`、`%APPDATA%\DNote` 生成文件和附件。
  - Commit message：
    ```text
    feat(paths): 按平台统一数据与配置目录

    - Linux 保持 XDG 默认路径和兼容行为
    - Windows 使用 LOCALAPPDATA/APPDATA 下的 DNote 目录
    - 增加路径解析单元测试与平台权限处理
    ```

- [x] **Phase 3.1.2：统一 OpenCode 配置路径与缺失提示**
  - 目标：`OpenCodeConfig::defaultPath()` 通过统一路径入口解析；Linux 保持 `~/.config/opencode/opencode.json`；Windows 按实际 OpenCode 配置位置读取，缺失时给出明确并便于配置的错误提示。
  - 修改文件：
    - 修改 `src/util/Paths.h/.cpp`
    - 修改 `src/ai/OpenCodeConfig.cpp/.h`
    - 修改 `tests/tst_ai.cpp`（补充默认路径/缺失配置测试）
  - 验收标准：Linux OpenCode provider/model 列表行为不变；Windows 能找到 OpenCode 配置并展示 provider/model；配置不存在时偏好设置给出明确提示而不是静默空白；支持的环境变量/覆盖路径在实现前确认并记录。
  - 测试流程：
    - Linux：`tst_ai`、完整 `ctest`；验证已有 `~/.config/opencode/opencode.json` 可读取。
    - Windows：配置真实/模拟 OpenCode JSON 验证 provider/model 显示；删除配置验证错误提示；测试环境变量或显式路径覆盖。
  - Commit message：
    ```text
    feat(config): 统一 OpenCode 配置的跨平台路径解析

    - Linux 保持 XDG OpenCode 配置路径
    - Windows 按实际 OpenCode 配置位置读取并支持缺失提示
    - 补充 OpenCode 路径解析测试
    ```

### Phase 3.2：字体与平台文案

- [x] **Phase 3.2.1：按平台提供中文字体回退**
  - 目标：保留内置 JetBrains Mono；Linux 保持现有中文回退顺序；Windows 使用系统常见中文字体回退，保证中文、英文、代码块排版正常。
  - 修改文件：
    - 修改 `src/ui/Theme.cpp`（必要时 `src/ui/Theme.h`）
  - 验收标准：Linux 字体渲染和现有排版尺寸不回归；Windows 中文不出现方块/异常行高；内置字体、标题、代码块在 100%/125%/150% DPI 下显示正常。
  - 测试流程：
    - Linux：`tst_editor`、`tst_transfer`、`ctest`；手工对比便签、标题、代码块排版。
    - Windows：打开中英文混合便签、代码块、标题，检查字体回退和行高；切换 DPI 验证。
  - Commit message：
    ```text
    feat(theme): 按平台调整中文字体回退列表

    - Linux 保留现有 WenQuanYi/Source Han/Noto 回退顺序
    - Windows 使用系统可用中文字体作为回退
    - 保留内置 JetBrains Mono 与现有排版规格
    ```

- [x] **Phase 3.2.2：统一跨平台文案**
  - 目标：移除关于窗口、命令行帮助中固定写死“Linux/X11 复刻”的描述，改为平台中性或按平台显示的文案。
  - 修改文件：
    - 修改 `src/main.cpp`
    - 修改 `src/app/AppController.cpp`
  - 验收标准：`--help`、`--version`、关于 DNote 窗口在两个平台显示准确文案，不误导为仅 Linux 应用。
  - 测试流程：
    - Linux/Windows 分别执行 `DNote --help`、`DNote --version` 并打开关于窗口核对文案。
    - Linux `ctest` 回归。
  - Commit message：
    ```text
    docs(ui): 统一跨平台应用与关于窗口文案

    - 移除固定 Linux/X11 描述
    - 使命令行帮助和关于窗口适配平台
    ```

### Phase 3.3：测试平台假设清理

- [x] **Phase 3.3.1：清理测试中的平台专属假设**
  - 目标：将测试中硬编码 `/tmp` 路径、仅 Linux 可用的平台设置和临时目录假设改为 Qt 跨平台 API；保证 Windows 上可运行的通用测试不被跳过。
  - 修改文件：
    - 修改 `tests/tst_notestore.cpp`（路径字符串、临时目录）
    - 修改 `tests/tst_notemanager.cpp`（路径字符串、临时文件）
    - 修改 `tests/tst_*` 中其他平台假设（按实际检索结果）
    - 修改 `CMakeLists.txt`（平台相关测试环境设置）
  - 验收标准：通用测试不含绝对 `/tmp` 临时路径假设；Windows 上通用测试可运行并通过；Linux 测试全部通过。
  - 测试流程：
    - Linux：完整 `ctest --test-dir build --output-on-failure`
    - Windows：完整 `ctest --test-dir build-win --output-on-failure`
    - 静态检查 `rg -n '"/tmp|/tmp/' tests` 确认无实际文件路径依赖（仅保留协议/URL 字面量时需注释说明）。
  - Commit message：
    ```text
    test: 清理跨平台测试中的临时路径与平台假设

    - 使用 QDir/QStandardPaths 临时目录替代 /tmp 硬编码
    - 按平台配置测试运行环境
    - 确保通用测试在 Windows 和 Linux 均可运行
    ```

---

## Phase 4：测试矩阵与分发收尾

### Phase 4.1：Windows 便携包与文档

- [x] **Phase 4.1.1：新增 Windows 便携包打包脚本**
  - 目标：提供可重复执行的 Windows Release 构建与 `windeployqt` 部署脚本，输出便携目录/压缩包，包含可执行文件、Qt 运行依赖、SQLite 驱动、文档和许可证。
  - 修改文件：
    - 新增 `scripts/package-windows.ps1`
    - 修改 `.gitignore`（忽略 `build-win/`、`dist/` 等）
    - 如需要，修改 `CMakeLists.txt` 以支持 Windows 安装/资源输出
  - 验收标准：在干净的 Windows 环境执行脚本可生成 `dist/DNote-<版本>-windows-x64/`（或 zip）；复制到未安装 Qt 的 Windows 机器可直接启动并完成新建、编辑、保存、托盘和快捷键核心流程。
  - 测试流程：
    - Windows PowerShell 执行：
      - `powershell -ExecutionPolicy Bypass -File .\scripts\package-windows.ps1 -QtPrefix "<Qt>/msvc2022_64"`
    - 检查便携目录包含 `DNote.exe`、`platforms/qwindows.dll`、`sqldrivers/qsqlite.dll`、必要的 Qt DLL、`docs`/licenses。
    - 在无 Qt 环境变量/未安装 Qt 的目录运行 `DNote.exe`，验证核心流程。
    - Linux `./scripts/package.sh` 回归确认不受影响。
  - Commit message：
    ```text
    build(windows): 新增 Windows 便携包打包脚本

    - 支持 Release 构建并调用 windeployqt 收集运行依赖
    - 输出带版本文档与许可证的便携目录/压缩包
    - 保持 Linux 打包流程不受影响
    ```

- [x] **Phase 4.1.2：更新跨平台构建、运行与限制文档**
  - 目标：更新根 README 和用户文档，补充 Windows 依赖、构建命令、便携包使用方式、数据目录、OpenCode 配置和平台差异说明。
  - 修改文件：
    - 修改 `README.md`
    - 修改 `docs/README.md`
    - 必要时更新 `docs/跨平台改造架构指导.md` 的实施结果/状态说明
  - 验收标准：文档覆盖 Linux 和 Windows 的构建/运行/测试命令；说明 Windows 数据/配置路径；列出 Windows 已知降级项（跨虚拟桌面/全屏置顶、通知/托盘差异等）；Linux 原有文档内容不丢失。
  - 测试流程：
    - 按文档中的 Linux 命令完整执行构建、测试、smoke。
    - 按文档中的 Windows 命令完整执行配置、构建、运行和便携包使用。
  - Commit message：
    ```text
    docs: 更新跨平台构建与运行说明

    - 补充 Windows 依赖、构建、测试和便携包文档
    - 补充 Windows 数据/配置路径与已知平台差异
    - 保持 Linux 构建与打包说明准确
    ```

### Phase 4.2：回归测试与收尾

- [ ] **Phase 4.2.1：跨平台完整回归与问题修复**
  - 目标：在两个平台执行完整构建、自动化测试、smoke 和核心功能手工回归，修复回归中发现的问题并记录无法在本轮解决的差异。
  - 修改文件：
    - 按回归失败项修改对应文件（预期集中在 `src/platform/windows/`、`tests/`、`CMakeLists.txt`，实际修改前记录原因）
    - 更新本 TODO 状态与遗留风险
  - 验收标准：
    - Linux：Debug 构建、完整 `ctest`、offscreen smoke、`./scripts/package.sh` 全部通过；托盘、窗口、字体、数据路径无回归。
    - Windows：Debug/Release 构建、通用 `ctest`、应用启动和便携包启动通过；新建/编辑/自动保存/置顶/收纳条/便签库/导入导出/提醒通知/托盘/快捷键/单实例/AI 配置/回忆便签核心流程通过。
    - 已知 Windows 平台差异写入文档，不阻塞交付。
  - 测试流程：
    - Linux：
      - `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug`
      - `cmake --build build -j"$(nproc)"`
      - `ctest --test-dir build --output-on-failure`
      - `QT_QPA_PLATFORM=offscreen ./build/DNote --smoke-test`
      - `./scripts/package.sh`
    - Windows：
      - Debug/Release 分别 configure/build
      - `ctest --test-dir build-win --output-on-failure`
      - 运行 `DNote.exe` 与便携包目录版本，按上述核心流程逐项验收。
    - 检查 `git status` 确认无未预期文件；`git diff --check` 通过。
  - Commit message：
    ```text
    fix(platform): 完成跨平台回归修复与验收收尾

    - 修复 Windows 实机回归发现的兼容问题
    - 验证 Linux/Windows 构建、测试与核心流程
    - 更新剩余风险与平台差异记录
    ```

---

## 风险与沟通点

- 实施 Phase 1.3 前需确认 Windows 构建环境已具备 MSVC 2022 + Qt 6.5+；如果 Qt 版本低于 6.5 或缺少 `qsqlite` 插件，应先补环境再继续。
- Phase 3.1.2 开始前需确认目标 Windows 机器上 OpenCode 的实际配置位置；如果实际路径与架构假设不同，只调整 `Paths`/`OpenCodeConfig` 的路径解析并在本 TODO 记录，不扩散到业务代码。
- Phase 2.4.1 若 `QSystemTrayIcon` 通知在目标 Windows 版本上不可用或体验不可接受，先向用户说明方案对比（托盘气泡 vs 原生 Toast），确认后再实现。
- Windows 虚拟桌面常驻、全屏应用之上可见不在本轮强制交付范围；若后续需要，应单独建 TODO，不混入本次跨平台基础改造。
- 当前执行环境若没有可用 Windows Qt/MSVC 或 Linux X11 环境，相关步骤只能完成静态检查，动态验收需在对应平台补做并记录结果。
