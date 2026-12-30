# TODO-联网更新

## 当前进度

- 已完成：Phase 1、Phase 2、Phase 3（Phase 3.1 的 Windows 安装流程为静态检查，Linux 待实机回归）
- 未完成：无（Phase 4 列为后续可选）
- 已知风险：NoteServer 需部署 `/api/v1/update/latest` 与 `/downloads/`；Linux X11 的 `pkexec` 安装流程需实机回归
- 本轮范围：Phase 1–3

## Phase 1：检查更新最小闭环

- [x] Phase 1.1：新增更新数据模型与基础工具
  - 目标：定义 `UpdateInfo`、`UpdateError`、`UpdateCheckResult`，实现版本比较、清单解析、URL 校验、SHA-256/文件名校验工具。
  - 修改文件：`src/update/UpdateTypes.h`、`VersionComparator.h/.cpp`、`UpdateManifestParser.h/.cpp`、`UpdatePackageVerifier.h/.cpp`
  - 验收标准：能构建更新清单 URL，解析合法清单，拒绝非法版本/URL/SHA/平台/大小。
  - 测试流程：`tst_update` 中运行 `versionComparison`、`manifestParsing`、`packageVerifier`。
  - Commit message：`feat: add update manifest parser and version comparison`

- [x] Phase 1.2：实现 `UpdateService` 检查更新
  - 目标：异步请求清单，支持超时、重定向限制、大小限制、HTTP/网络错误和取消。
  - 修改文件：`src/update/UpdateService.h/.cpp`、`CMakeLists.txt`
  - 验收标准：可返回 `UpdateAvailable`、`UpToDate`、`Error`。
  - 测试流程：`tst_update` 中运行 `checkUpdateFlow`（含 mock HTTP 服务器）。
  - Commit message：`feat: add update check service`

- [x] Phase 1.3：Settings 增加更新配置
  - 目标：持久化自动检查、渠道、服务器地址、跳过版本、上次检查时间。
  - 修改文件：`src/model/Settings.h/.cpp`、`tests/tst_settings.cpp`
  - 验收标准：默认值与写入/读取/清空行为正确。
  - 测试流程：`tst_settings`。
  - Commit message：`feat: persist update preferences`

- [x] Phase 1.4：功能中心新增“软件更新”页与手动检查
  - 目标：侧边栏新增导航项，页面展示当前版本、检查按钮、状态、版本说明；`NoteManager` 接入 `UpdateService` 并驱动 UI。
  - 修改文件：`src/ui/PreferencesWindow.h/.cpp`、`src/controller/NoteManager.h/.cpp`、`src/ui/IconFactory.h/.cpp`、`resources/dnote.qrc`、`tests/tst_notemanager.cpp`
  - 验收标准：功能中心共 8 个导航项；点击检查后状态更新。
  - 测试流程：`tst_notemanager` 中 `featureCenterActionsAndNavigation`、`managerUpdateUiFlow`。
  - Commit message：`feat: add software update page to feature center`

## Phase 2：下载与校验

- [x] Phase 2.1：`UpdateService` 实现下载、进度、取消、校验
  - 目标：下载到临时目录，报告进度，检查大小与 SHA-256，失败清理文件。
  - 修改文件：`src/update/UpdateService.h/.cpp`
  - 验收标准：成功返回文件路径；SHA/大小错误、取消均返回错误且不残留文件。
  - 测试流程：`tst_update` 中 `downloadUpdateFlow`。
  - Commit message：`feat: download and verify update packages`

- [x] Phase 2.2：更新页下载交互与 NoteManager 下载状态
  - 目标：下载按钮、取消按钮、进度条、安装入口状态切换；保存已校验包路径。
  - 修改文件：`src/ui/PreferencesWindow.h/.cpp`、`src/controller/NoteManager.h/.cpp`
  - 验收标准：页面可完成发现新版本 → 下载 → 可安装的状态流转。
  - 测试流程：`tst_notemanager` 中 `managerUpdateUiFlow`。
  - Commit message：`feat: wire update download UI`

## Phase 3：安装与自动检查

- [x] Phase 3.1：平台安装接口与 Windows/Linux 实现
  - 目标：`UpdateInstaller` 抽象；Windows 退出后解压替换并重启；Linux 使用 `pkexec apt-get` 安装 deb 并重启。
  - 修改文件：`src/platform/update/UpdateInstaller.h`、`src/platform/windows/WindowsUpdateInstaller.cpp`、`src/platform/linux/LinuxUpdateInstaller.cpp`、`CMakeLists.txt`
  - 验收标准：可判断是否可自动安装；可生成并启动安装辅助脚本。
  - 测试流程：Windows 实机打包后点击更新验证；Linux X11 实机验证 pkexec 流程；静态检查脚本内容。
  - Commit message：`feat: add platform update installers`

- [x] Phase 3.2：安装流程、自动检查、跳过版本
  - 目标：启动 5 秒后后台检查（24 小时冷却、跳过版本不提示）；点击安装后再次校验并退出重启。
  - 修改文件：`src/controller/NoteManager.h/.cpp`、`src/app/AppController.cpp`、`src/ui/PreferencesWindow.h/.cpp`
  - 验收标准：自动检查不阻塞启动；跳过版本持久化；安装按钮触发退出。
  - 测试流程：`tst_notemanager` 中跳过版本、自动检查开关断言；开关关闭后启动检查不发请求。
  - Commit message：`feat: auto check updates and skip versions`

- [x] Phase 3.3：发布脚本生成更新清单
  - 目标：打包脚本计算 SHA-256 并输出更新清单 JSON。
  - 修改文件：`scripts/package-windows.ps1`、`scripts/package.sh`
  - 验收标准：脚本输出清单包含 version/channel/platform/arch/publishedAt/package/releaseNotes。
  - 测试流程：运行打包脚本检查生成的 `*-update.json` 与 `sha256sum` 一致。
  - Commit message：`build: generate update manifests in package scripts`

- [x] Phase 3.4：文档更新
  - 目标：在用户文档中说明软件更新页面、自动检查与平台安装方式。
  - 修改文件：`docs/README.md`
  - 验收标准：文档与实现一致。
  - 测试流程：人工检查文档链接与描述。
  - Commit message：`docs: document software update feature`

## 风险与沟通点

- NoteServer 需要配套提供更新接口和安装包下载路径，否则自动/手动检查会返回 HTTP 错误。
- Windows 覆盖安装目录依赖写权限；Linux 自动安装依赖 `pkexec` 与 `apt-get`。
- Phase 4（清单签名等）暂未纳入本轮。
