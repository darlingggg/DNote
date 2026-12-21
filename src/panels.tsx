import { useEffect, useRef, useState } from 'react'
import type { KeyboardEvent } from 'react'
import { invoke } from '@tauri-apps/api/core'
import { listen } from '@tauri-apps/api/event'
import { getCurrentWindow } from '@tauri-apps/api/window'
import { FontPicker } from './fonts'
import { Archive, ChevronRight, FolderOpen, Keyboard, RotateCcw, Settings2, Trash2, X } from 'lucide-react'
import { appAction, completionStamps, customColorStyle, errorText, formatDate, hasNoteContent, noteAction } from './api'
import type { CompletionStamp, Note, Overview, Preferences } from './api'
import { Confirm, Panel, ToolButton } from './ui'
import { SoftwareUpdate } from './update'
import { animateSurface, dissolveSurface, MotionLayer } from './motion'

function useOverview() {
  const [data, setData] = useState<Overview>()
  const [error, setError] = useState('')
  useEffect(() => {
    const refresh = () => void invoke<Overview>('overview').then(setData).catch(error => setError(errorText(error)))
    refresh()
    const unlisten = listen('desktop-changed', refresh)
    return () => void unlisten.then(stop => stop())
  }, [])
  return { data, error, setError, setData }
}

export function ArchivePanel() {
  const { data, error, setError, setData } = useOverview()
  const [remove, setRemove] = useState<Note>()
  const [pending, setPending] = useState<string[]>([])
  const act = async (note: Note, action: 'restore' | 'delete') => {
    if (pending.includes(note.id)) return
    setRemove(undefined)
    setPending(current => [...current, note.id])
    const row = document.getElementById(`archive-note-${note.id}`)
    const exit = action === 'delete' ? dissolveSurface(row, row?.querySelector<HTMLElement>('.swatch')) : animateSurface(row, false)
    try {
      await exit?.finished
      await noteAction(note.id, action)
      if (action === 'delete') setData(current => current && { ...current, archived: current.archived.filter(item => item.id !== note.id) })
    } catch (value) { setError(errorText(value)) }
    finally {
      exit?.cancel()
      setPending(current => current.filter(id => id !== note.id))
    }
  }
  return <Panel title="已归档的便签">
    <div className="panel-body archive-list">
      {data?.archived.length === 0 &&
        <div className="empty-archive"><Archive /><strong>暂无已归档的便签</strong><p>标记完成的便签会出现在这里。</p></div>}
      {data?.archived.map(note => <article className="archive-row" key={note.id} id={`archive-note-${note.id}`}
        inert={pending.includes(note.id)}>
        <i className="swatch" data-color={note.color} style={customColorStyle(note.customColor)} />
        <div className="archive-text"><strong>{note.title || note.preview || '空白便签'}</strong>
          <small>{note.archivedAt && formatDate(note.archivedAt)}</small></div>
        <ToolButton label="恢复便签" onClick={() => act(note, 'restore')}><RotateCcw /></ToolButton>
        <ToolButton label="永久删除" onClick={() => {
          if (note.title.trim() || hasNoteContent(note.doc)) setRemove(note)
          else act(note, 'delete')
        }}><Trash2 /></ToolButton>
      </article>)}
      {error && <p className="error">{error}</p>}
    </div>
    <MotionLayer>{remove ? <Confirm title="永久删除这张便签？" confirm={() => act(remove, 'delete')} cancel={() => setRemove(undefined)}>
      便签及其图片将被永久删除。
    </Confirm> : null}</MotionLayer>
  </Panel>
}

const shortcutLabels = ['新建便签', '显示所有便签', '隐藏所有便签', '搜索便签', '从剪贴板新建']
const settingsPages = [
  { id: 'general', label: '通用', Icon: Settings2 },
  { id: 'shortcuts', label: '快捷键', Icon: Keyboard },
  { id: 'data', label: '数据', Icon: FolderOpen },
]
const defaultShortcuts = shortcutLabels.map((_, index) => `Alt+${index + 1}`)

function captureShortcut(event: KeyboardEvent<HTMLButtonElement>) {
  const modifiers = [event.ctrlKey && 'Ctrl', event.altKey && 'Alt', event.shiftKey && 'Shift', event.metaKey && 'Super'].filter(Boolean)
  if (!modifiers.length || /^s*$/.test(event.code)) return ''
  const code = event.code
  if (/^(?:Key[A-Z]|Digit[0-9]|F(?:[1-9]|1[0-9]|2[0-4])|Arrow(?:Left|Right|Up|Down)|Space|Home|End|PageUp|PageDown|Insert|Delete|Comma|Period|Slash|Backslash|Semicolon|Quote|BracketLeft|BracketRight|Backquote|Minus|Equal)$/.test(code)) {
    return [...modifiers, code.replace(/^(Key|Digit)/, '')].join('+')
  }
  return ''
}

export function SettingsPanel() {
  const { data, setData, error, setError } = useOverview()
  const [tab, setTab] = useState('')
  const previousPage = useRef('')
  const page = settingsPages.find(item => item.id === tab)
  const [recording, setRecording] = useState<number>()
  const [modifiers, setModifiers] = useState<string[]>(['Ctrl'])
  const [saving, setSaving] = useState(false)
  const [fontPicker, setFontPicker] = useState(false)
  const [moving, setMoving] = useState(false)
  const [startupEnabled, setStartupEnabled] = useState<boolean>()
  useEffect(() => {
    if (tab !== 'general') return
    let active = true
    void invoke<boolean>('startup_enabled').then(enabled => {
      if (active) setStartupEnabled(enabled)
    }).catch(error => {
      if (active) setError(errorText(error))
    })
    return () => { active = false }
  }, [tab])
  useEffect(() => {
    if (tab !== 'shortcuts') return
    const enable = () => void invoke('set_shortcut_capture', { enabled: true }).catch(value => setError(errorText(value)))
    enable()
    return () => {
      void invoke('set_shortcut_capture', { enabled: false }).catch(() => {})
    }
  }, [tab])
  const save = async (preferences: Preferences, shortcutIndices?: number[]) => {
    if (!data || saving) return
    setSaving(true)
    setError('')
    try {
      await invoke<Preferences>('set_preferences', { preferences, shortcutIndices })
      setData(await invoke<Overview>('overview'))
      setRecording(undefined)
    } catch (error) { setError(errorText(error)) }
    finally { setSaving(false) }
  }
  async function changeStartup(enabled: boolean) {
    if (saving) return
    setSaving(true)
    setError('')
    try {
      await invoke('set_startup_enabled', { enabled })
      setStartupEnabled(enabled)
    } catch (error) {
      setError(errorText(error))
      setStartupEnabled(await invoke<boolean>('startup_enabled').catch(() => undefined))
    } finally { setSaving(false) }
  }
  function setShortcut(index: number, key: string) {
    if (!data) return
    const shortcuts = [...data.preferences.shortcuts]
    shortcuts[index] = key
    void save({ ...data.preferences, shortcuts }, [index])
  }
  function back() {
    previousPage.current = tab
    setTab('')
    setFontPicker(false)
    setRecording(undefined)
  }
  return <Panel title={page?.label ?? '偏好设置'} back={page ? back : undefined}>
    {!page && <div className="panel-body settings-body"><nav className="settings-index" aria-label="偏好设置">
      {settingsPages.map(({ id, label, Icon }) =>
        <button key={id} autoFocus={previousPage.current === id} onClick={() => { setTab(id); setError('') }}>
          <span className={'settings-icon ' + id}><Icon /></span>{label}<ChevronRight /></button>)}
    </nav></div>}
    {data && page && <div key={tab} className="panel-body settings-body settings-detail">
      {tab === 'shortcuts' && <>
        <div className="settings-group">{shortcutLabels.map((label, index) =>
          <div key={label} className="setting-row">
            <span>{label} {data.unavailableShortcuts?.includes(index) && <small className="error">快捷键被占用</small>}</span>
            <button className="shortcut" disabled={saving} data-recording={recording === index}
              aria-label={`录制${label}快捷键`} onClick={() => {
                setRecording(index)
                const parts = data.preferences.shortcuts[index].split('+').slice(0, -1)
                setModifiers(parts.length ? parts : ['Ctrl'])
              }}
              onKeyDown={event => {
                if (recording !== index || event.repeat || event.key === 'Tab') return
                event.preventDefault()
                if (event.key === 'Escape') { event.stopPropagation(); setRecording(undefined); return }
                const key = captureShortcut(event)
                if (key) setShortcut(index, key)
                else if (modifiers.length && /^(Key[A-Z]|Digit[0-9]|F(?:[1-9]|1[0-9]|2[0-4]))$/.test(event.code)) {
                  setShortcut(index, [...modifiers, event.code.replace(/^(Key|Digit)/, '')].join('+'))
                }
              }}>{recording === index ? '请按下快捷键…' : data.preferences.shortcuts[index] || '未设置'}</button>
            <ToolButton label={`清空${label}快捷键`} disabled={saving || !data.preferences.shortcuts[index]}
              onClick={() => setShortcut(index, '')}><X /></ToolButton>
          </div>)}</div>
        <div className="chord-picker">
          {recording !== undefined && <small>可直接按组合键，或点选修饰键后单按一个键。</small>}
          <div className="shortcut-actions">
            {recording !== undefined && <div className="modifier-keys">{['Ctrl', 'Alt', 'Shift', 'Super'].map(key => <button key={key} aria-pressed={modifiers.includes(key)}
            onMouseDown={event => event.preventDefault()} onClick={() => {
              setModifiers(current => current.includes(key) ? current.filter(m => m !== key) : [...current, key])
              document.querySelector<HTMLButtonElement>('[data-recording="true"]')?.focus()
            }}>{key === 'Super' ? 'Win' : key}</button>)}</div>}
            <button className="system-button restore-shortcuts" disabled={saving}
              onClick={() => void save({ ...data.preferences, shortcuts: defaultShortcuts }, shortcutLabels.map((_, index) => index))}>恢复默认快捷键</button>
          </div>
        </div>
      </>}
      {tab === 'general' && <div className="settings-group">
        <label className="setting-row"><span>开机自启动</span>
          <input type="checkbox" role="switch" disabled={saving || startupEnabled === undefined}
            checked={startupEnabled ?? false} onChange={event => void changeStartup(event.target.checked)} /></label>
        <div className="setting-row font-setting"><span>便签正文字体</span>
          <button className="shortcut" onClick={() => setFontPicker(!fontPicker)}>{data.preferences.fontFamily || 'JetBrains Mono（内置）'} ▾</button>
          {fontPicker && <FontPicker selected={data.preferences.fontFamily} select={fontFamily => {
            setFontPicker(false)
            void save({ ...data.preferences, fontFamily })
          }} />}
        </div>
        <label className="setting-row"><span>拖到屏幕边缘时收纳便签</span>
          <input type="checkbox" role="switch" disabled={saving} checked={data.preferences.dockAtEdges}
            onChange={event => void save({ ...data.preferences, dockAtEdges: event.target.checked })} /></label>
        <label className="setting-row"><span>便签跟随当前虚拟桌面</span>
          <input type="checkbox" role="switch" disabled={saving} checked={data.preferences.followDesktop}
            onChange={event => void save({ ...data.preferences, followDesktop: event.target.checked })} /></label>
        <label className="setting-row"><span>待办完成章</span>
          <select className="setting-select" disabled={saving} value={data.preferences.completionStamp}
            onChange={event => void save({ ...data.preferences, completionStamp: event.target.value as CompletionStamp })}>
            {Object.entries(completionStamps).map(([key, label]) => <option key={key} value={key}>{label}</option>)}
          </select></label>
      </div>}
      {tab === 'data' && <>
        <div className="settings-group">
          <div className="setting-row"><span>正在使用</span><strong>{data.active} 张</strong></div>
          <div className="setting-row"><span>已归档</span><strong>{data.archived.length} 张</strong></div>
        </div>
        <p className="data-path">{data.dataPath}</p>
        <button className="system-button" disabled={moving} onClick={async () => {
          setMoving(true)
          setError('')
          try {
            const dataPath = await invoke<string | null>('choose_data_folder')
            if (dataPath) setData(current => current && { ...current, dataPath })
          } catch (value) { setError(errorText(value)) }
          finally { setMoving(false) }
        }}>{moving ? '正在选择或迁移…' : '迁移到其他文件夹'}</button>
        <button className="system-button" onClick={() => void invoke('open_data_folder').catch(error => setError(errorText(error)))}>
          <FolderOpen /> 在资源管理器中显示</button>
      </>}
      {error && <p className="error" role="alert">{error}</p>}
    </div>}
    {(!data || !page) && error && <p className="panel-body error">{error}</p>}
  </Panel>
}

export function AboutPanel() {
  return <Panel title="关于 DNote 便签">
    <SoftwareUpdate />
  </Panel>
}

export function UndoPopup({ id }: { id: string }) {
  const [error, setError] = useState('')
  const popup = useRef<HTMLDivElement>(null)
  const closing = useRef(false)
  async function close() {
    if (closing.current) return
    closing.current = true
    const exit = animateSurface(popup.current, false)
    try {
      await exit?.finished
      await getCurrentWindow().close()
    } catch (value) {
      exit?.cancel()
      closing.current = false
      setError(errorText(value))
    }
  }
  useEffect(() => {
    void invoke('ready', { focus: false }).catch(error => setError(errorText(error)))
    const timer = setTimeout(() => void close(), 3900)
    return () => clearTimeout(timer)
  }, [])
  return <div ref={popup} className="undo-popup">
    <Archive /><span>{error || '便签已归档'}</span>
    <button onClick={() => void noteAction(id, 'restore').then(close).catch(error => setError(errorText(error)))}>撤销</button>
  </div>
}

export function ErrorPanel({ error }: { error: string }) {
  return <Panel title="DNote 便签"><div className="panel-body error">{error}</div>
    <button className="system-button" onClick={() => void appAction('settings')}>偏好设置</button></Panel>
}
