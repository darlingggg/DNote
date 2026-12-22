# DNote SQLite 迁移 + AI 助手 MVP 方案

- 状态：M0 SQLite 迁移与 M1 AI 助手 MVP 已实现并通过自动化验证与独立审查（0.6.40 初始，0.6.41 结果浮层拖拽/缩放，0.6.42 将总结改为翻译讲解，0.6.44 增加便签记忆自动抽取，0.6.47 增加回忆便签检索与问答窗口）；真实 X11/DDE 实机验收待执行
- 日期：2026-12-21（0.6.44 记忆系统、0.6.47 回忆便签 2026-12-22）
- 顺序：**先做 SQLite 迁移，再做 AI 助手**

## 1. 已确认范围

| 项目 | 结论 |
| --- | --- |
| 最终定位 | 便签为基础的个人内容库；后续让 Agent 通过数据库检索笔记，而不是全量读取 |
| AI 动作 | 仅**翻译**、**翻译讲解**；暂不做润色、提取待办、自定义提示词 |
| 翻译方向 | 中英互译；默认自动判断：含中文→英文，否则→简体中文 |
| 触发方式 | 便签内左键划词后按快捷键；不做页面内 AI 入口 |
| 快捷键 | 便签窗口级生效，可在偏好设置修改；默认 `Alt+4` 翻译、`Alt+5` 翻译讲解；仅当前激活便签响应 |
| 结果展示 | 选区附近的小浮层；翻译提供**复制 / 替换 / 取消**，翻译讲解提供**复制 / 关闭** |
| 内容格式 | 模型输入输出按 Markdown 文本处理；应用时转换为编辑器富文本；替换后不保证保留原选区样式 |
| 配置来源 | 实时只读 OpenCode 配置；DNote 不保存 Key，不接入 keyring |
| OpenCode 选择 | 选中的 provider/model 标识保存到独立的 `~/.config/DNote/ai.json`（非敏感，不含 Key） |
| 数据存储 | 先迁移 SQLite；本次只做现有数据等价迁移，不新增字段、不做 FTS 索引 |
| 旧 JSON 处理 | 迁移成功后移入备份目录，不在原路径保留活动 JSON |

补充确认：`Alt+4` 为翻译、`Alt+5` 为翻译讲解；快捷键仅响应当前激活便签窗口。

## 2. 里程碑 M0：SQLite 迁移

### 2.1 目标

将 `~/.local/share/DNote/notes/*.json` 及其现有行为迁移到 SQLite，为后续个人内容库和 Agent 搜索打基础；本阶段不新增 `author` 等业务字段，不做搜索接口和 FTS5。

### 2.2 待 SDD 细化的设计

- 数据库位置：建议 `~/.local/share/DNote/dnote.db`，目录权限 `0700`、文件权限 `0600`
- 连接与事务：使用 `Qt6Sql` + `QSQLITE`；库依赖 `libqt6sql6-sqlite`
- 数据库层按当前字段拆为普通列：包括 `updatedAt`、`archived` 等查询/排序常用字段；`contentHtml`、`plainText` 等大文本直接存 TEXT
- Schema v1：映射现有 `Note` 全部字段；schema 版本用 `PRAGMA user_version` 管理
- `attachments` 与 `collapsedTodos`：**MVP 存为 JSON 文本列**，而不是立即拆子表
  - 两者当前都随整条 note 快照读写，不参与独立查询或排序
  - 子表会增加保存时多表删除/重建、事务和加载组装的复杂度，当前收益低
  - 未来若需要附件 MIME/大小/哈希查询、折叠状态独立统计等，再通过 schema migration 拆分；SQLite JSON1 也支持后续从 JSON 列迁移
- 迁移流程：检测到只有旧 JSON 数据时，在事务中导入 SQLite；校验成功后，将旧 `notes/` 目录移入 `~/.local/share/DNote/backup/notes-<timestamp>/`；失败保留旧数据并回滚
- 兼容接口：尽量保持 `NoteStore` 对外接口不变，由存储层内部替换实现
- 附件：继续保存在 `attachments/<note-id>/`，数据库只保存路径引用
- 后续扩展：新字段、FTS5 搜索索引通过后续 schema 迁移增加，不预埋未使用字段

### 2.3 TODOList

**S0 需求评估**

- [x] 明确旧 JSON 备份/恢复策略和首次启动迁移失败时的行为
- [x] 明确损坏 JSON、重复 ID、孤立附件、数据库损坏的处理方式
- [x] 明确单进程/并发启动边界、WAL 和退出时 flush 要求
- [x] 明确现有功能的回归范围：编辑、自动保存、归档、提醒、托盘、快捷键、边缘收纳

**S1 SDD 设计**

- [x] `NoteStore` 接口与 SQLite 内部实现职责
- [x] Schema v1 字段、类型、索引和 `PRAGMA user_version` 迁移规则
- [x] JSON → SQLite 迁移状态机、备份目录、校验和回滚方案
- [x] 错误处理和测试设计

**S2 实现**

- [x] `NoteStore` SQLite 实现与 CMake/打包依赖更新
- [x] 首次启动迁移与旧数据备份
- [x] 保持现有 Note 字段、附件和界面行为不变

**S3 功能测试**

- [x] JSON → SQLite 迁移完整性、幂等性、失败回滚
- [x] 保存/加载/删除/附件路径边界测试
- [x] 损坏数据库/损坏 JSON/写入失败测试
- [x] 现有 8 组测试 + 离屏 smoke 全通过

**S4 Review 与交付**

- [x] 独立代码审查 APPROVED
- [x] Debug/Release 构建、`ctest`、smoke、DEB 解包验证
- [x] 文档说明数据库位置和迁移行为

## 3. 里程碑 M1：AI 助手 MVP

### 3.1 交互流程

1. 用户在便签中左键划词。
2. 按 `Alt+4`（翻译）或 `Alt+5`（翻译讲解）。
3. 若当前无选区，显示提示，不发起请求。
4. 读取当前选中的 OpenCode provider/model；实时从 OpenCode 配置获取 Base URL、模型和 Key。
5. 选区附近显示小浮层：加载中 → 结果 / 错误。
6. 用户点击：
   - **复制**：复制结果文本到剪贴板
   - **替换**：仅翻译结果提供，用结果替换当前选区，单步可撤销
   - **取消 / 关闭 / Esc**：关闭浮层；请求中则中止请求

### 3.2 配置与 OpenCode 读取

- 读取 `~/.config/opencode/opencode.json`（遵循 `XDG_CONFIG_HOME`）
- 只识别 `provider.<id>` 中 `npm == "@ai-sdk/openai-compatible"` 的条目
- 从 `options.baseURL`、`options.apiKey`、`models` 读取连接信息；支持 `{env:VAR}` 展开
- DNote 只保存选中的 `provider` 和 `model` 标识（非敏感），写入独立的 `~/.config/DNote/ai.json`，格式例如 `{"version":1,"provider":"...","model":"..."}`；不保存 Key/Base URL
- 每次发起请求时重新读取 OpenCode 配置；源文件被修改后无需手动重新导入
- 不写回 OpenCode 配置；源文件不存在、格式错误、provider 被删除、环境变量未设置时显示明确错误
- 若存在多个 provider/model，在偏好设置中选择当前使用的 provider/model
- MVP 不支持 pi、Codex、Claude 等其它来源；后续按相同接口扩展

### 3.3 安全与网络约束

- 仅允许 `https://`；仅对本机回环地址允许 `http://`
- 禁用自动重定向，避免 `Authorization` 泄漏到其他主机
- 不忽略 TLS 错误
- API Key 不写入 DNote 配置、SQLite、便签内容、日志；界面不显示完整 Key
- 划词翻译/翻译讲解只在用户按快捷键后发起请求；便签记忆开启后仅在 `Ctrl+S` 与真正退出应用时静默抽取（可在偏好设置关闭）
- 超时 30 秒，可取消，不自动重试
- 错误码映射：401/403、404、429、超时/网络错误；响应与错误摘要截断后显示

### 3.4 TODOList

**A0 需求与交互细化**

- [x] 确认 `Alt+4/Alt+5` 与翻译/翻译讲解的映射及设置页修改方式
- [x] 确认无选区、未配置、查看态/编辑态下的提示与行为
- [x] 确认小浮层的定位、最大尺寸、滚动、Esc/失焦关闭规则
- [x] 确认替换选区时 Markdown 结果转富文本的边界规则

**A1 OpenCode 只读配置源**

- [x] 需求评估：只读 `opencode.json`、不存 Key、不接 keyring
- [x] SDD：配置解析接口、provider/model 选择持久化、`{env:VAR}` 解析、错误处理
- [x] 实现：`OpenCodeConfig` 读取器
- [x] 测试：兼容/不兼容 provider、多个模型、环境变量、缺失/损坏文件、源文件不变
- [x] Review

**A2 AI Client**

- [x] 需求评估：OpenAI Chat Completions 兼容协议，翻译/翻译讲解两个固定提示词
- [x] SDD：请求格式、Markdown 输出约束、超时/取消/错误映射、响应大小限制
- [x] 实现：异步 `AiClient`（不阻塞 UI）
- [x] 测试：本地 mock HTTP 覆盖成功、401/403、404、429、超时、取消、重定向、畸形响应
- [x] Review

**A3 划词与快捷键触发**

- [x] 需求评估：便签窗口内两个快捷键捕获当前选区
- [x] SDD：选区捕获、查看态/编辑态、无选区提示、快捷键配置与持久化
- [x] 实现：`NoteEditor`/`NoteWindow` 信号与 `QShortcut` 接入
- [x] 测试：两个快捷键、选区内容、无选区、查看态、快捷键修改后生效
- [x] Review

**A4 结果浮层与应用**

- [x] 需求评估：选区附近小浮层，翻译提供复制/替换/取消，翻译讲解提供复制/关闭
- [x] SDD：浮层状态（加载/结果/错误）、Markdown 展示、选区保持或校验、关闭与取消请求
- [x] 实现：浮层组件、翻译结果复制/替换与翻译讲解结果只读展示
- [x] 实现：Markdown → 编辑器富文本应用，翻译结果替换单步撤销
- [x] 测试：翻译复制/替换与翻译讲解只复制、关闭、Esc、关闭中止请求、选区校验与单步撤销
- [x] Review

**A5 偏好设置与 OpenCode 选择**

- [x] 需求评估：展示 OpenCode 可用 provider/model，选择当前项，修改快捷键
- [x] SDD：配置页交互、无可用配置时的提示、修改后生效时机
- [x] 实现：偏好设置 AI 页与快捷键设置
- [x] 测试：选择持久化、配置变化后重新读取、坏配置提示
- [x] Review

**A6 验收与交付**

- [x] Debug/Release 构建 0 warning/0 error
- [x] 全量 `ctest`（含新测试）+ 离屏 smoke
- [ ] 真实便签操作：划词、快捷键、浮层、复制/替换、撤销
- [x] 独立代码审查 APPROVED
- [x] 版本号、文档、DEB 解包验证

## 4. 便签记忆（0.6.44）

| 项目 | 结论 |
| --- | --- |
| 目标 | 让 Agent 通过便签内容了解用户，后续可按时间/关键词回忆到原便签 |
| 存储 | 本地 `dnote.db`，`PRAGMA user_version = 2` 新增 `note_processing`、`memories` 两表；`notes` 是唯一真相源，派生记忆按 `note_id` 外键级联删除 |
| 触发 | 仅窗口级 `Ctrl+S` 保存当前便签后（有哈希变化才请求）与真正退出应用时（全量补齐所有未更新便签，不设数量上限） |
| 静默 | 无进度弹窗、Toast；失败只写 `note_processing.last_error` 与日志，未更新状态保留到下次重试 |
| 增量 | 对比 `plain_text` 的 SHA-256 与 `extracted_hash` / `extractor_version`；格式/颜色变化不触发 |
| 批处理 | 超长便签按 JSON 转义编码成本 10000 的预算分块（不拆 UTF-16 代理对）；每批最多 8 个片段且 JSON 载荷不超过 18000 字符；请求串行执行 |
| 隐私与安全 | 结果仅本地 SQLite 保存；抽取时待整理便签纯文本会发送到 OpenCode 配置的 AI provider（可在偏好页关闭）。复用只读配置、HTTPS/回环 HTTP、禁重定向、30s 超时、响应上限；不保存 Key，忽略凭据类信息 |
| 偏好设置 | “AI”页提供自动整理开关（默认开启）、已整理/待整理计数、上次错误与“立即整理”按钮 |
| 后续 | 单条记忆管理 UI、向量召回、“提炼进 Viking/同步云端”状态列另行设计 |

## 5. 回忆便签（0.6.47）

| 项目 | 结论 |
| --- | --- |
| 目标 | 用自然语言按时间、关键词或模糊印象找回本地便签，并点击来源卡片回到原便签 |
| 入口 | 独立 `RecallWindow` 小窗；托盘菜单“回忆便签…”，全局快捷键默认 `Ctrl+I`（可在偏好设置修改，原编辑器斜体 `Ctrl+I` 已移除），`DNote --recall` |
| 检索 | 本地规则解析日期（明确/相对日期、单日/区间）与关键词；`dnote.db` `user_version` 3 新增 `memories_fts`（中文单字/bigram、英文/数字词及 `C++`/`C#` 等符号词）；FTS 不可用时回退本地扫描（含来源便签正文） |
| 回退 | 本地无结果时调用一次模型解析查询条件（严格 JSON），再次检索；仍无结果直接提示未找到，不再调用回答模型 |
| 回答 | 单轮问答；只把 Top-K 记忆（最多 4 篇来源便签、每篇最多 3 条记忆）与限长原文节选发给模型，要求标注 `[1][2]` 来源且不编造 |
| 结果 | 回答区 Markdown + 来源便签卡片（标题、日期、摘要）；仅展示回答实际引用的来源并保留原编号；提示词要求忽略候选中的无关便签；点击打开隐藏/收纳便签，已归档便签直接恢复并打开；打开便签后隐藏回忆窗口 |
| 交互 | Enter 提交，加载中 Esc 取消并保留窗口，非加载 Esc/关闭隐藏窗口；不保存问答历史、不修改便签 |
| 隐私与安全 | 复用 OpenCode 只读配置与 `AiClient` 安全限制；窗口提示问题与命中的便签片段会发送到所选模型 |

## 6. 本 MVP 不做

- 任意 Agent 工具调用、自动修改便签、多轮对话
- 润色、提取待办、自定义提示词
- 流式输出
- Keyring 或手动 API Key 输入（后续手动配置 provider 时再加）
- pi / Codex / Claude 等其它配置来源
- 便签主表新业务字段、FTS5/搜索接口（M0 未做；FTS5 检索已在 0.6.47 回忆便签中单独实现）
- 便签主存储改为 Markdown

## 7. 已确认的补充口径

1. `Alt+4` = 翻译，`Alt+5` = 翻译讲解
2. SQLite 迁移成功后，旧 `notes/` 移入 `~/.local/share/DNote/backup/notes-<timestamp>/`
3. `attachments` / `collapsedTodos` 在 MVP 中存 JSON 文本列，后续需要独立查询时再拆子表
4. 快捷键只由当前激活的便签窗口响应
5. OpenCode provider/model 选择保存到独立的 `~/.config/DNote/ai.json`，不含 Key

进入实现前仍需在 SDD 中细化的细节：SQLite 迁移失败/损坏数据的处理策略、小浮层布局与选区保护、OpenCode 配置异常时的提示文案。
