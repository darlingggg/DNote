# DNote C++ + Qt WebEngine 桥接契约

> 本文件是前后端唯一契约：`frontend/` 通过 QWebChannel 调用 C++，C++ 通过事件推送状态。
> 任何一侧新增/修改方法或字段，必须同时更新本文件及两侧测试。

## 1. 传输层

每个 WebEngine 页面绑定一个 QWebChannel 对象，对象名为 `bridge`，类型为 `WebBridge` 子类：

```cpp
Q_INVOKABLE void request(const QString &id, const QString &method, const QString &paramsJson);
signals:
    void reply(const QString &id, bool ok, const QString &json);
    void notify(const QString &event, const QString &payloadJson);
```

- 请求 `paramsJson` 是 JSON 对象字符串（缺省 `{}`）。
- 成功回复：`json = {"result": <值>}`；失败回复：`json = {"error": "消息"}`。
- 事件 `payloadJson` 是 JSON 对象字符串。
- 前端 `frontend/src/bridge/client.ts` 封装：
  - `bridge.request<T>(method, params?): Promise<T>`
  - `bridge.on(event, handler): () => void`
  - 浏览器开发模式（无 `window.qt.webChannelTransport`）使用 `mock.ts`。

## 2. 数据类型

### NoteDto

对应 `Note::toJson()`，另加 `contentJson`（TipTap JSON 文本，空串表示旧笔记仅有 `contentHtml`）：

```ts
type NoteDto = {
  id: string
  color: number            // 0 yellow, 1 mint, 2 blue, 3 pink
  customColor: string      // "" 或 #RRGGBB
  fontFamily: string
  pinned: boolean
  hidden: boolean
  inLibrary: boolean
  location: string
  dockEdge: string         // "" | "left" | "right" | "top"
  dockScreen: string
  x: number; y: number; width: number; height: number
  createdAt: string; updatedAt: string; reminderAt: string; reminderFired: boolean
  contentHtml: string
  contentJson: string
  plainText: string
  opacity: number          // 0.35 – 1.0
  fontPointSize: number    // 10 – 22
  layoutVersion: number
  attachments: string[]
  collapsedTodos: string[]
}
```

### AttachmentDto

```ts
type AttachmentDto = { path: string; filename: string; url: string } // url = dnote://media/<noteId>/<filename>
```

## 3. 资源 URL

- `dnote://app/<path>`：前端构建产物（`frontend/dist` 内资源），由 `DnoteUrlSchemeHandler` 从内嵌资源 `/web/<path>` 提供。
- `dnote://media/<noteId>/<filename>`：`Paths::dataRoot()/attachments/<noteId>/<filename>`，仅允许该目录下的普通文件。
- 开发模式：环境变量 `DNOTE_WEB_DEV_URL`（如 `http://127.0.0.1:5173`）存在时，页面改从该地址加载 `<page>.html`，前端仍通过 QWebChannel 连真实后端。

## 4. NoteBridge（便签窗口 `index.html`）

### 请求

| method | params | result |
| --- | --- | --- |
| `getState` | `{}` | `{note: NoteDto, attachments: AttachmentDto[], editing: bool, defaultFontFamily: string, aiShortcuts: {translate: string, explain: string}, aiAvailable: bool}` |
| `draft` | `{contentJson?: object\|string, contentHtml?: string, plainText?: string, collapsedTodos?: string[], fontPointSize?: number}` | `{}`（同步更新窗口内存快照，不落盘） |
| `saveNow` | `{}` | `{}`（触发宿主 `saveNow()`，经 `NoteManager` 持久化） |
| `manualSave` | `{}` | `{}`（发出 `manualSaveRequested(id)`，由 `NoteManager` flush + 记忆抽取） |
| `setColor` | `{color: number, customColor?: string}` | `{}` |
| `setOpacity` | `{opacity: number}` | `{}` |
| `setFontFamily` | `{fontFamily: string}` | `{}` |
| `setPinned` | `{pinned: boolean}` | `{}` |
| `setReminder` | `{reminderAt: string}`（ISO 时间或空串清除） | `{}` |
| `setEditing` | `{editing: boolean}` | `{}` |
| `hide` | `{}` | `{}`（隐藏、保存并发出 `hideRequested`） |
| `store` | `{}` | `{}`（发出 `storeRequested`） |
| `collapse` | `{}` | `{}`（发出 `collapseRequested`） |
| `newNote` | `{}` | `{}`（发出 `newNoteRequested`） |
| `copyMarkdown` | `{markdown: string}` | `{}`（写剪贴板并发出 `markdownCopied`） |
| `openExternal` | `{url: string}` | `{}`（仅 http/https/mailto） |
| `pickImageFiles` | `{}` | `{paths: string[]}`（原生多选图片对话框） |
| `pickReplaceImage` | `{}` | `{path: string}`（取消为空串） |
| `importAttachment` | `{path: string}` | `{path: string, filename: string, url: string}` |
| `importImageData` | `{base64: string}` | `{path: string, filename: string, url: string}` |
| `aiRequest` | `{action: "translate"\|"translateExplain", text: string}` | `{requestId: number}` |
| `aiCancel` | `{requestId: number}` | `{}` |
| `beginMove` | `{}` | `{}`（开始原生拖动） |
| `beginResize` | `{edges: string}`（`left/right/top/bottom/topLeft/...`） | `{}` |

### 事件

| event | payload |
| --- | --- |
| `saveState` | `{state: string}`（`保存中` / `已保存` / `保存失败`） |
| `reminder` | `{reminderAt: string, reminderFired: boolean}` |
| `editing` | `{editing: boolean}` |
| `defaultFont` | `{fontFamily: string}` |
| `aiShortcuts` | `{translate: string, explain: string}` |
| `chrome` | `{visible: boolean, active: boolean}`（窗口悬停/激活态，前端据此显示工具栏等 chrome） |
| `shown` | `{}`（窗口重新显示；用于清理被隐藏时取消的 AI loading 等临时状态） |
| `aiResult` | `{requestId: number, action: string, markdown: string}` |
| `aiError` | `{requestId: number, action: string, code: string, message: string}`（`code = "cancelled"` 时前端关闭 loading 浮层） |

## 5. LibraryBridge（便签库 `library.html`）

| 方向 | 名称 | 数据 |
| --- | --- | --- |
| 请求 | `getState` | `{}` → `{notes: NoteDto[]}`（列表摘要：`contentHtml`/`contentJson`/`attachments`/`collapsedTodos` 为空，`plainText` 截断） |
| 请求 | `view` | `{id: string}` → `{}`，发出 `viewRequested(id)` |
| 请求 | `delete` | `{id: string}` → `{}`，发出 `deleteRequested(id)` |
| 请求 | `beginMove` | `{}` → `{}`，开始拖动无边框窗口 |
| 请求 | `close` | `{}` → `{}`，隐藏窗口 |
| 事件 | `notes` | `{notes: NoteDto[]}`（`setNotes` 后全量推送列表摘要） |
| 事件 | `noteUpdated` | `{note: NoteDto}`（`updateNote` 后只推送变更便签的摘要） |

## 6. PreferencesBridge（偏好设置 `preferences.html`）

### 状态 DTO

```ts
type PreferencesState = {
  shortcuts: { new: string; showAll: string; hideAll: string; recall: string; aiTranslate: string; aiExplain: string }
  counts: { active: number; library: number }
  dockAtEdges: boolean
  defaultFontFamily: string
  ai: { providers: {id: string; displayName: string; models: string[]}[]; providerId: string; modelId: string; error: string; status: string }
  memory: { enabled: boolean; extracted: number; pending: number; lastError: string; organizing: boolean }
  cloud: { serverUrl: string; username: string; loggedIn: boolean; status: string; busy: boolean; cancelEnabled: boolean }
  dataPath: string
}
```

快捷键字符串统一用 Qt `QKeySequence::PortableText`（如 `Alt+1`、`Ctrl+Shift+K`）。

### 请求

| method | params | 行为 |
| --- | --- | --- |
| `getState` | `{}` | 返回 `PreferencesState` |
| `setShortcuts` | `{new, showAll, hideAll}` | 发出 `shortcutsChanged` |
| `restoreDefaults` | `{}` | 发出 `restoreDefaultsRequested` |
| `setRecallShortcut` | `{shortcut}` | 发出 `recallShortcutChanged` |
| `setAiShortcuts` | `{translate, explain}` | 发出 `aiShortcutsChanged` |
| `setAiSelection` | `{provider, model}` | 发出 `aiSelectionChanged` |
| `setDockAtEdges` | `{enabled: boolean}` | 发出 `dockAtEdgesChanged` |
| `setDefaultFontFamily` | `{family: string}` | 发出 `defaultFontFamilyChanged` |
| `pickFont` | `{family: string}` | 原生字体对话框 → `{family: string}`（取消返回空串；仅返回结果，不自动 emit） |
| `openDataDir` | `{}` | 发出 `openDataDirRequested` |
| `setMemoryEnabled` | `{enabled: boolean}` | 发出 `memoryEnabledChanged` |
| `organizeMemory` | `{}` | 发出 `organizeMemoryRequested` |
| `cloudLogin` | `{serverUrl, username, password}` | 发出 `cloudLoginRequested` |
| `cloudRegister` | `{serverUrl, username, password}` | 发出 `cloudRegisterRequested` |
| `cloudLogout` / `cloudUpload` / `cloudRestore` / `cloudCancel` | `{}` | 发出同名 `*Requested` 信号 |
| `beginMove` | `{}` | 开始拖动无边框窗口 |
| `close` | `{}` | 关闭（隐藏）窗口 |

### 事件

| event | payload |
| --- | --- |
| `state` | `PreferencesState` 全量状态（任何 setter 更新后推送） |
| `clearPassword` | `{}`（宿主 `clearCloudPassword` 清空密码框） |

## 7. RecallBridge（回忆窗口 `recall.html`）

| 方向 | 名称 | 数据 |
| --- | --- | --- |
| 请求 | `getState` | `{}` → `{loading: bool, question: string, answer: string, sources: RecallSourceDto[], error: string}` |
| 请求 | `ask` | `{question: string}` → `{}`，发出 `questionSubmitted(question)` |
| 请求 | `cancel` | `{}` → `{}`，发出 `cancelRequested` |
| 请求 | `openNote` | `{noteId: string}` → `{}`，发出 `openNoteRequested(noteId)` |
| 请求 | `beginMove` | `{}` → `{}`，开始拖动无边框窗口 |
| 请求 | `close` | `{}` → `{}`，加载中先发 `cancelRequested`，然后隐藏 |
| 事件 | `loading` | `{}` |
| 事件 | `answer` | `{markdown: string, sources: RecallSourceDto[]}` |
| 事件 | `error` | `{message: string}` |
| 事件 | `focus` | `{}`（`showWithFocus` 后聚焦输入框） |

```ts
type RecallSourceDto = { index: number; noteId: string; title: string; date: string; location: string; snippet: string }
```
