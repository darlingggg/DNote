# DNote AI 助手 MVP 方案

- 状态：待用户确认，尚未开始实现
- 日期：2026-12-18
- 基线：`linux` 分支，`HEAD` 为 `7d6cc60`（0.6.36）
- 注意：当前工作区已有未提交的“复制为 Markdown”改动，实施前先确认基线，不要把无关改动混入 AI 提交

## 1. 目标

为 DNote 增加可选的、用户主动触发的 AI 文本处理功能，不改变本地优先定位：

- 用户可手动配置 OpenAI 兼容接口的 Base URL、模型和 API Key
- 可从本机 OpenCode / pi 的配置文件中只读导入一套配置，避免重复填 Key
- 在便签编辑器中右键触发固定动作：润色、总结、翻译、提取待办
- 结果先预览，由用户选择替换选区、插入光标处或复制
- 所有应用结果的编辑操作都是单步撤销
- 未配置时不发任何网络请求，不影响现有功能

## 2. MVP 范围

### 2.1 动作

| 动作 | 输入范围 | 输出 | 应用方式 |
| --- | --- | --- | --- |
| 润色 | 选中文本；无选区时整篇纯文本 | 润色后的纯文本 | 替换选区 / 插入光标 / 复制 |
| 总结 | 同上 | 简洁要点纯文本 | 替换选区 / 插入光标 / 复制 |
| 翻译 | 同上 | 中文→英文，其他语言→简体中文 | 替换选区 / 插入光标 / 复制 |
| 提取待办 | 同上 | Markdown 任务列表 `- [ ] ...` | 转换为便签待办块后替换/插入 / 复制 |

约束：

- 只发送纯文本，不发送富文本 HTML、图片二进制、附件
- 无选区时作用于整篇便签，预览标题必须标明“整篇便签”，与“选中文本”区分
- 有选区时，替换操作只替换发起请求时的选区
- 提取待办时，若模型未返回任务项，显示“没有可提取的待办事项”且不提供应用按钮

### 2.2 配置

MVP 只维护**一套当前生效配置**：

| 字段 | 说明 |
| --- | --- |
| 协议 | 固定 `openai-completions`（OpenAI Chat Completions 兼容） |
| Base URL | 必填，例如 `https://example.com/v1`；客户端自动追加 `/chat/completions` |
| 模型 | 必填，自由文本 |
| API Key | 可空（兼容无鉴权的本地服务）；非空时按鉴权头发送 |

### 2.3 从本机 Agent 导入（只读）

支持两个来源，均为一次性导入（快照），不实时跟随源文件：

1. **OpenCode**：`~/.config/opencode/opencode.json`（遵循 `XDG_CONFIG_HOME`）
   - 读取 `provider.<id>` 中 `npm == "@ai-sdk/openai-compatible"` 的条目
   - 字段映射：`options.baseURL` → Base URL，`options.apiKey` → API Key，`models` 的键 → 可选模型列表
   - 支持 `{env:VAR}` 占位符展开；无法解析的占位符不当作 Key，提示用户手动填写
   - 跳过 `@ai-sdk/google` 等其他协议，不写入源文件
2. **pi**：`~/.pi/agent/models.json`
   - 读取 `providers.<id>` 中 `api == "openai-completions"` 的条目
   - 字段映射：`baseUrl` → Base URL，`apiKey` → API Key，`models[].id` → 可选模型列表
   - 跳过其他协议，不写入源文件

MVP 不支持：Codex（TOML + Responses API）、Claude Code（OAuth 登录态/环境变量）、Anthropic/Gemini 原生协议。

导入流程：偏好设置“AI”页点击“从本机 Agent 导入…”→ 弹出候选列表（显示来源、provider 名、模型下拉框）→ 选中后填入表单 → 用户点击“保存”才落盘。读取失败/文件不存在/协议不匹配时显示明确提示，不弹崩溃或覆盖已有配置。

## 3. 用户界面

### 3.1 编辑器右键菜单

- 在 `NoteEditor::contextMenuEvent` 的普通文本菜单中追加“AI 助手”子菜单（图片右键菜单保持不变）
- 子菜单项：润色、总结、翻译、提取待办
- 未配置有效 AI 配置时点击任一项：提示“请先在 偏好设置 → AI 中配置模型和 API Key”，不发起请求
- 请求期间：显示结果对话框的加载态和“取消”按钮，可中止网络请求
- 预览对话框窗口模态于当前便签窗口（不阻塞其他便签、不阻塞主事件循环）：
  - 标题显示动作 + 范围（选中文本 / 整篇便签）
  - 只读多行文本框展示结果
  - 按钮：有选区时为“替换选区 / 插入到光标处 / 复制 / 取消”；无选区时为“插入到光标处 / 复制 / 取消”
  - 网络失败时显示错误信息，不自动重试
  - 关闭/取消时中止未完成请求

### 3.2 偏好设置“AI”页

在现有“快捷键 / 通用 / 数据”之后新增“AI”页：

- Base URL 输入框
- 模型输入框
- API Key 密码输入框（掩码显示，不提供完整回显）
- 按钮：“从本机 Agent 导入…”、“保存”、“清除”
- 状态文字：未配置 / 已配置（不显示 Key 内容）
- 说明文字：内容会发送到所配置的服务地址；Key 只保存在本机；未配置时不会联网
- 保存时校验 URL 和必填项；校验失败在页内提示，不关闭页面

## 4. 架构与文件

### 4.1 新增模块 `src/ai/`（不依赖 QtWidgets）

建议新增静态库 `dnote_ai`（链接 `Qt6::Core`、`Qt6::Network`），供 DNote 与测试链接：

| 文件 | 职责 |
| --- | --- |
| `src/ai/AiTypes.h` | `AiAction` 枚举、`AiProfile` 结构、错误类型枚举 |
| `src/ai/AiConfig.h/.cpp` | 配置 JSON 序列化/反序列化、URL/字段校验、Base URL 规范化 |
| `src/ai/AiConfigStore.h/.cpp` | 读写 `~/.config/DNote/ai.json`，缺失/损坏处理，0600 权限 |
| `src/ai/AiClient.h/.cpp` | `QNetworkAccessManager` 异步请求，超时、取消、响应解析、错误映射 |
| `src/ai/AiPrompts.h/.cpp` | 四个动作的 system prompt 与输出约束 |
| `src/ai/ExternalAgentConfigImporter.h/.cpp` | 只读扫描 OpenCode/pi 配置，返回候选 |
| `src/controller/AiController.h/.cpp`（可选） | 若 `NoteManager` 过于膨胀，则独立承接请求生命周期与配置读写 |

### 4.2 修改现有文件

- `CMakeLists.txt`：新增 `dnote_ai` 与 `tst_ai`，DNote 链接 `dnote_ai`
- `src/ui/NoteEditor.h/.cpp`：
  - 右键菜单追加“AI 助手”子菜单并发射 `aiActionRequested(AiAction, bool hasSelection)`
  - 提供单步撤销的纯文本/待办结果应用方法；应用后调用现有 `normalizeBlockLayout`、`applyTodoVisibility`、`normalizeInlineCodeSpaces` 等收尾逻辑
- `src/ui/NoteWindow.h/.cpp`：
  - 捕获选区范围/文本/整篇纯文本，管理 `AiResultDialog` 生命周期，连接 `NoteEditor` 信号
  - 应用结果前确保编辑态与保存流程正常
- `src/ui/AiResultDialog.h/.cpp`（新增）：加载/结果/错误三态、应用方式按钮
- `src/ui/PreferencesWindow.h/.cpp`：新增 AI 页、导入候选弹窗、配置读写信号
- `src/controller/NoteManager.h/.cpp` 或 `AiController`：连接配置、请求和窗口，处理“未配置”提示
- `tests/tst_ai.cpp`（新增）、`tests/tst_editor.cpp`（应用结果单步撤销）、`tests/tst_settings.cpp`（如配置路径/持久化相关）
- `docs/README.md` 与 `docs/功能与实现计划.md`：补充 AI 功能、配置位置与隐私说明
- 版本号：实现时升到下一版本（当前 0.6.36，建议 0.6.37），同步 `CMakeLists.txt` 与 `docs/README.md` 安装示例

依赖方向：`ui → controller → ai`；`ai` 不依赖 Widgets；`model` 层不引入网络依赖。

## 5. 数据契约

配置文件：`~/.config/DNote/ai.json`（目录 0700，文件 0600，原子写入，独立于 `DNote.conf`）：

```json
{
  "version": 1,
  "profile": {
    "protocol": "openai-completions",
    "baseUrl": "https://example.com/v1",
    "model": "example-model",
    "apiKey": ""
  }
}
```

规则：

- 文件不存在视为未配置；损坏 JSON 不自动覆盖，返回错误状态并在 UI 提示
- Key 只存在此文件，不写入 `DNote.conf`、便签 JSON、Markdown 导出或日志
- 清除配置删除 `profile`（或整个文件）并置为未配置
- 不保存对话历史；每次动作独立请求

## 6. 网络与安全约束

- 仅允许 `https://`；仅对 `http://localhost`、`http://127.0.0.1`、`http://[::1]` 放行本地明文（便于本地模型）
- 拒绝 URL 中带用户名/密码；Base URL 去尾部 `/` 后拼接 `/chat/completions`
- 禁用自动重定向（返回 3xx 直接报错，避免 `Authorization` 泄漏到其他主机）
- 不忽略 TLS 错误；不提供“跳过证书校验”
- 请求头：`Content-Type: application/json`，`Authorization: Bearer <key>`（Key 非空时），自定义 `User-Agent: DNote/<version>`
- 请求体：`{ "model": "...", "messages": [{"role":"system","content":"..."}, {"role":"user","content":"..."}] }`；MVP 不做流式输出
- 超时 30 秒；用户取消立即 `abort()`；失败不自动重试，不重发扣费请求
- 响应体上限（例如 1 MiB）；仅解析 `choices[0].message.content`，缺失/格式异常报错
- 输入纯文本上限（例如 20,000 字符），超限明确提示，不静默截断
- 错误码映射文案：
  - 401/403：认证失败，请检查 API Key
  - 404：接口地址或模型不存在
  - 429：请求过于频繁或额度不足
  - 超时/网络：请求超时或网络不可用
  - 其他：显示状态码与截断后的服务端错误摘要，不显示请求头/Key
- 所有日志不打印 Key、Authorization、完整便签内容

## 7. 测试与验收

### 7.1 新增测试 `tst_ai`

用 `QTcpServer` 在 `127.0.0.1` 启动 mock HTTP 服务，不访问外网：

- 配置：JSON 往返、URL 校验（https/本地 http/拒绝凭据和 query）、文件 0600 权限、损坏文件不覆盖
- 请求：路径拼接、Authorization、model/messages JSON、成功解析、401/404/429、超时、取消中止、302 不跟随、畸形 JSON、超大响应
- 导入：OpenCode 兼容/不兼容 provider、`{env:VAR}` 展开、pi 兼容 provider、缺失文件/坏 JSON、导入过程不修改源文件
- 提示词：四个动作输出约束存在，纯文本输入正确放入 user message

### 7.2 现有测试补充

- `tst_editor`：应用结果后单次 `undo()` 恢复原文档（纯文本替换/插入、待办提取各一条）
- 所有现有 8 组测试保持通过

### 7.3 验收命令

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
QT_QPA_PLATFORM=offscreen ./build/DNote --smoke-test
```

- Debug / Release clean-first 构建均 0 warning / 0 error
- `ctest` 9/9 通过
- 离屏 smoke 输出 `SMOKE OK`，且无网络请求
- `desktop-file-validate data/dnote.desktop` 通过
- CPack DEB 生成并解包验证版本与 `SMOKE OK`
- 独立子代理代码审查 APPROVED
- 未安装系统包

## 8. 实施步骤（可按小提交拆分）

1. `src/ai`：配置、存储、校验与单元测试
2. `src/ai`：`AiClient`、提示词、mock 服务测试
3. `src/ai`：OpenCode/pi 只读导入及 fixture 测试
4. `NoteEditor` 结果应用方法与单步撤销测试
5. `PreferencesWindow` AI 页与导入弹窗
6. 右键菜单、结果对话框、`NoteManager` 接线
7. 文档、版本号、全量验收与打包

## 9. 本 MVP 不做

- 自主 Agent、多步工具调用、自动修改便签
- 对话侧栏、多轮上下文、自定义提示词
- 流式输出、多配置切换、模型列表在线拉取
- Codex / Claude Code / Anthropic / Gemini 原生协议
- 系统 keyring（MVP 使用 0600 独立文件；后续阶段可迁移 Secret Service / QtKeychain）
- GitHub 同步联动

## 10. 待用户确认

1. 首批动作是否就定为：润色、总结、翻译、提取待办
2. 入口是否用编辑器右键“AI 助手”子菜单
3. MVP 的 API Key 存 `~/.config/DNote/ai.json`（0600）是否接受，还是必须直接接系统 keyring
4. 导入来源是否只做 OpenCode 和 pi，Codex 留到下一阶段
