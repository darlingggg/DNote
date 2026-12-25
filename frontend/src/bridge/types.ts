/**
 * Frontend mirror of docs/WebEngine桥接契约.md.
 * Any method or field change must be reflected on both sides of QWebChannel.
 */
export type Bridge = {
  request<T = unknown>(method: string, params?: Record<string, unknown>): Promise<T>
  on<T = any>(event: string, handler: (payload: T) => void): () => void
}

export type NoteDto = {
  id: string
  color: number // 0 yellow, 1 mint, 2 blue, 3 pink
  customColor: string // "" or #RRGGBB
  fontFamily: string
  pinned: boolean
  hidden: boolean
  inLibrary: boolean
  location: string
  dockEdge: string // "" | "left" | "right" | "top"
  dockScreen: string
  x: number
  y: number
  width: number
  height: number
  createdAt: string
  updatedAt: string
  reminderAt: string
  reminderFired: boolean
  contentHtml: string
  contentJson: string
  plainText: string
  opacity: number // 0.35 – 1.0
  fontPointSize: number // 10 – 22
  layoutVersion: number
  attachments: string[]
  collapsedTodos: string[]
}

export type AttachmentDto = {
  path: string
  filename: string
  url: string // dnote://media/<noteId>/<filename>
}

export type AiShortcuts = {
  translate: string
  explain: string
}

export type NoteState = {
  note: NoteDto
  attachments: AttachmentDto[]
  editing: boolean
  defaultFontFamily: string
  aiShortcuts: AiShortcuts
  aiAvailable: boolean
}

export type DraftParams = {
  contentJson?: object | string
  contentHtml?: string
  plainText?: string
  collapsedTodos?: string[]
  fontPointSize?: number
}

export type LibraryState = {
  notes: NoteDto[]
}

export type PreferencesState = {
  shortcuts: {
    new: string
    showAll: string
    hideAll: string
    recall: string
    aiTranslate: string
    aiExplain: string
  }
  counts: { active: number; library: number }
  dockAtEdges: boolean
  defaultFontFamily: string
  ai: {
    providers: { id: string; displayName: string; models: string[] }[]
    providerId: string
    modelId: string
    error: string
    status: string
  }
  memory: {
    enabled: boolean
    extracted: number
    pending: number
    lastError: string
    organizing: boolean
  }
  cloud: {
    serverUrl: string
    username: string
    loggedIn: boolean
    status: string
    busy: boolean
    cancelEnabled: boolean
  }
  dataPath: string
}

export type RecallSourceDto = {
  index: number
  noteId: string
  title: string
  date: string
  location: string
  snippet: string
}

export type RecallState = {
  loading: boolean
  question: string
  answer: string
  sources: RecallSourceDto[]
  error: string
}

// NoteBridge events
export type SaveStatePayload = { state: '保存中' | '已保存' | '保存失败' }
export type ReminderPayload = { reminderAt: string; reminderFired: boolean }
export type EditingPayload = { editing: boolean }
export type DefaultFontPayload = { fontFamily: string }
export type ChromePayload = { visible: boolean; active: boolean }
export type AiResultPayload = { requestId: number; action: string; markdown: string }
export type AiErrorPayload = { requestId: number; action: string; code: string; message: string }
export type AiShortcutsPayload = AiShortcuts

// LibraryBridge / PreferencesBridge / RecallBridge events
export type NotesPayload = { notes: NoteDto[] }
export type NoteUpdatedPayload = { note: NoteDto }
export type RecallAnswerPayload = { markdown: string; sources: RecallSourceDto[] }
export type RecallErrorPayload = { message: string }
