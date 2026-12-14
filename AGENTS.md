# DNote 便签 协作指南

DNote 便签是面向 Windows 10 和 Windows 11 的独立桌面便签应用。React 与 Tiptap 负责编辑和交互，Rust 与 Tauri 2 管理原生窗口、托盘、快捷键和本地数据。

## 工作区与 Git

- 已有修改默认属于用户；切换分支或编辑前先检查工作区，禁止覆盖、回滚或带走无关修改。
- 完成代码、配置、规则、技能或文档的实际修改后，必须在当前项目允许的开发分支创建本地 commit，即使当前任务不要求 push。
- merge、创建合并请求和发布是独立动作，仅在当前任务明确要求时执行；纯计划、说明、审查、状态查询和无文件修改不创建 commit。
- 不得推送 `main` 或 `master`。
- 提交信息使用 `<type>: <具体中文说明>`，准确描述本次改动。

## 目录与入口

| 路径 | 用途 |
| --- | --- |
| 仓库根目录 | `index.html` 加载前端，`package.json` 定义 npm 命令，`tsconfig.json` 和 `vite.config.ts` 配置类型检查和构建。安装和使用方法见 `README.md`。 |
| `src/` | React / TypeScript 前端。`main.tsx` 按 Tauri 窗口标签选择视图。`note.tsx`、`editor.ts` 和 `format.tsx` 负责便签和富文本编辑。`dock.tsx` 负责边缘收纳与预览，`tray-menu.tsx` 负责托盘菜单。`api.ts` 放共享类型和命令封装，`motion.tsx` 放进出场动效。 |
| `src-tauri/` | Rust crate 和桌面应用配置。`Cargo.toml` 声明依赖，`build.rs` 执行 Tauri 构建步骤，`tauri.conf.json` 配置应用标识、前端资源和安装包。 |
| `src-tauri/src/` | Rust 源码。`main.rs` 注册命令并处理便签生命周期，`desktop.rs` 管理窗口和收纳，`store.rs` 管理本地存储，`fonts.rs` 读取系统字体，`tray_menu.rs` 管理托盘菜单窗口。 |
| `src-tauri/capabilities/` | Tauri 权限配置。新增窗口能力时，在此核对窗口标签和需要的权限。 |
| `src-tauri/icons/` | 桌面图标和前端使用的 PNG、ICO 二进制资源。 |
| `node_modules/`、`dist/` | 分别由 npm 安装和 Vite 构建生成，已由 Git 忽略。 |
| `src-tauri/gen/schemas/`、`src-tauri/target/` | 分别存放自动生成的 Tauri 配置模式和 Cargo 构建产物，均已由 Git 忽略。 |

## 代码与文件格式

Windows 版本使用 `win` 分支。提交前用 `git branch --show-current` 核对当前分支，每完成一个小功能，验证后单独提交并立即推送到 `origin/win`。

- 文本使用 **UTF-8 无 BOM、LF 换行**，文件末尾保留换行。`.gitattributes` 控制 Git 的检入与检出，`.editorconfig` 控制编辑器保存格式。遇到换行报错时用 `git ls-files --eol` 查看索引和工作区，再将报错文件保存为 LF。
- TypeScript、TSX、CSS 和 JSON 使用两空格缩进。TypeScript 沿用单引号，语句末尾省略分号。React 组件使用 PascalCase，函数和变量使用 camelCase。保持 TypeScript 严格类型检查。
- Rust 使用四空格缩进和 rustfmt，函数及模块使用 snake_case，类型使用 PascalCase。变更跨语言命令或事件时，一起检查 Rust 注册、序列化字段和 TypeScript 调用端。
- 应用依赖的变更随对应的 `package-lock.json` 或 `src-tauri/Cargo.lock` 一起提交。日常修改聚焦当前任务，方便其他人审阅差异。

## 容易影响用户数据和交互的改动

- Windows 界面和交互遵循 iOS 风格。操作面板、确认弹窗与危险操作使用一致的视觉层级、系统红和简短的状态反馈，动效保持轻盈，响应 `prefers-reduced-motion`。
- 拖动便签时，在指针所在屏幕的可用桌面底部显示贴底的红色半椭圆光晕，弧边向上及两侧自然淡出。便签底边触及桌面工作区底部且便签水平中心落在投放区时，高亮并提示松开以删除。拖放和更多菜单共用删除流程，有内容的便签须确认，空便签直接删除，并使用与便签配色一致的粒子消散动效。
- 按便签 ID 和窗口标签定位编辑、提醒和外观事件。修改收纳或展开逻辑时，用两张不同颜色的便签在同一边缘反复展开，确认各自的内容和颜色独立。
- 修改存储结构时，为新增字段提供兼容默认值，沿用 `store.rs` 的原子写入。运行数据位于 `%LOCALAPPDATA%\local.dsticky.windows`，验证时使用专用测试便签。
- 浮层和面板复用现有动效，响应 `prefers-reduced-motion`。输入、拖动和缩放应紧跟用户操作。修改原生窗口的显隐顺序时，在桌面应用中检查快速切换和失焦收起。

## 本地验证

在仓库根目录运行与改动相关的命令。

| 命令 | 用途 |
| --- | --- |
| `npm ci` | 根据锁文件安装前端依赖。 |
| `npm run tauri dev` | 启动带原生窗口和 Rust 后端的开发版。 |
| `npm run build` | 运行 TypeScript 类型检查并构建前端。 |
| `cargo fmt --manifest-path src-tauri/Cargo.toml -- --check` | 检查 Rust 格式。 |
| `cargo check --locked --manifest-path src-tauri/Cargo.toml` | 使用锁定依赖检查 Rust 代码。 |
| `git diff --cached --check` | 提交前检查暂存内容的空白错误。 |
