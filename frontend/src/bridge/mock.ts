import type {
  Bridge,
  NoteDto,
  NoteState,
  PreferencesState,
  RecallState,
} from './types'

const timestamp = '2026-12-25T10:00:00.000Z'

function makeNote(id: string, color: number, text: string, location = '', inLibrary = false): NoteDto {
  return {
    id,
    color,
    customColor: '',
    fontFamily: '',
    pinned: false,
    hidden: false,
    inLibrary,
    location,
    dockEdge: '',
    dockScreen: '',
    x: 120,
    y: 120,
    width: 520,
    height: 620,
    createdAt: timestamp,
    updatedAt: timestamp,
    reminderAt: '',
    reminderFired: false,
    contentHtml: `<p>${text}</p>`,
    contentJson: JSON.stringify({
      type: 'doc',
      content: [{ type: 'paragraph', content: [{ type: 'text', text }] }],
    }),
    plainText: text,
    opacity: 1,
    fontPointSize: 11,
    layoutVersion: 3,
    attachments: [],
    collapsedTodos: [],
  }
}

const note = makeNote('note-1', 0, '欢迎使用 DNote 便签')
const libraryNotes = [
  makeNote('note-1', 0, '欢迎使用 DNote 便签', '工作', true),
  makeNote('note-2', 1, '会议纪要', '工作/会议', true),
  makeNote('note-3', 2, '购物清单', '', true),
]

const noteState: NoteState = {
  note,
  attachments: [],
  editing: false,
  defaultFontFamily: 'JetBrains Mono',
  aiShortcuts: { translate: 'Alt+4', explain: 'Alt+5' },
  aiAvailable: true,
}

const preferencesState: PreferencesState = {
  shortcuts: {
    new: 'Alt+1',
    showAll: 'Alt+2',
    hideAll: 'Alt+3',
    recall: 'Ctrl+I',
    aiTranslate: 'Alt+4',
    aiExplain: 'Alt+5',
  },
  counts: { active: 1, library: libraryNotes.length },
  dockAtEdges: true,
  defaultFontFamily: 'JetBrains Mono',
  ai: {
    providers: [{ id: 'opencode', displayName: 'OpenCode', models: ['deepseek-v4.1-flash'] }],
    providerId: 'opencode',
    modelId: 'deepseek-v4.1-flash',
    error: '',
    status: '已就绪',
  },
  memory: { enabled: true, extracted: 1, pending: 0, lastError: '', organizing: false },
  cloud: {
    serverUrl: 'https://notes.example.com',
    username: '',
    loggedIn: false,
    status: '未登录',
    busy: false,
    cancelEnabled: false,
  },
  dataPath: '/home/user/.local/share/DNote',
}

const recallState: RecallState = {
  loading: false,
  question: '',
  answer: '',
  sources: [],
  error: '',
}

function initialState(page: string): unknown {
  if (page === 'library.html') return { notes: libraryNotes }
  if (page === 'preferences.html') return preferencesState
  if (page === 'recall.html') return recallState
  return noteState
}

export function createMockBridge(pathname: string = window.location.pathname): Bridge {
  const listeners = new Map<string, Set<(payload: any) => void>>()
  const page = pathname.split('/').pop() ?? ''
  const emit = (event: string, payload: unknown = {}) => {
    listeners.get(event)?.forEach(handler => handler(payload))
  }

  return {
    async request<T>(method: string, _params?: Record<string, unknown>): Promise<T> {
      switch (method) {
        case 'getState':
          return initialState(page) as T
        case 'saveNow':
        case 'manualSave':
          emit('saveState', { state: '已保存' })
          return {} as T
        case 'pickImageFiles':
          return { paths: [] } as T
        case 'pickReplaceImage':
          return { path: '' } as T
        case 'pickFont':
          return { family: '' } as T
        case 'aiRequest':
          return { requestId: 1 } as T
        default:
          return {} as T
      }
    },
    on(event, handler) {
      let set = listeners.get(event)
      if (!set) listeners.set(event, set = new Set())
      set.add(handler)
      return () => {
        set.delete(handler)
        if (set.size === 0) listeners.delete(event)
      }
    },
  }
}
