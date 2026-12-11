import { useEffect, useRef, useState } from 'react'
import type { KeyboardEvent } from 'react'
import { invoke } from '@tauri-apps/api/core'
import { listen } from '@tauri-apps/api/event'
import { getCurrentWindow } from '@tauri-apps/api/window'
import { Archive, FolderOpen, Keyboard, RotateCcw, Settings2, Trash2, X } from 'lucide-react'
import { appAction, customColorStyle, errorText, formatDate, hasNoteContent, noteAction } from './api'
import type { Note, Overview, Preferences } from './api'
import { Confirm, Panel, ToolButton } from './ui'
import { animateSurface, MotionLayer } from './motion'
import icon from '../src-tauri/icons/icon.png?no-inline'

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
  const { data, error, setError } = useOverview()
  const [remove, setRemove] = useState<Note>()
  const [pending, setPending] = useState<string[]>([])
  const act = (note: Note, action: 'restore' | 'delete') => {
    if (pending.includes(note.id)) return
    setRemove(undefined)
    setPending(current => [...current, note.id])
    const duration = window.matchMedia('(prefers-reduced-motion: reduce)').matches ? 0 : 120
    setTimeout(() => {
      void noteAction(note.id, action).catch(value => setError(errorText(value)))
        .finally(() => setPending(current => current.filter(id => id !== note.id)))
    }, duration)
  }
  return <Panel title="已归档的便签">
    <div className="panel-body archive-list">
      {data?.archived.length === 0 &&
        <div className="empty-archive"><Archive /><strong>暂无已归档的便签</strong><p>标记完成的便签会出现在这里。</p></div>}
      {data?.archived.map(note => <article className="archive-row" key={note.id}
        data-exiting={pending.includes(note.id)} inert={pending.includes(note.id)}>
        <i className="swatch" data-color={note.color} style={customColorStyle(note.customColor)} />
        <div className="archive-text"><strong>{note.preview || '空白便签'}</strong>
          <small>{note.archivedAt && formatDate(note.archivedAt)}</small></div>
        <ToolButton label="恢复便签" onClick={() => act(note, 'restore')}><RotateCcw /></ToolButton>
        <ToolButton label="永久删除" onClick={() => {
          if (hasNoteContent(note.doc)) setRemove(note)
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

const shortcutLabels = ['新建便签', '显示所有便签', '隐藏所有便签']
const defaultShortcuts: Preferences['shortcuts'] = ['Alt+1', 'Alt+2', 'Alt+3']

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
  const [tab, setTab] = useState('shortcuts')
  const [recording, setRecording] = useState<number>()
  const [saving, setSaving] = useState(false)
  const save = async (preferences: Preferences) => {
    if (!data || saving) return
    setSaving(true)
    setError('')
    try {
      const saved = await invoke<Preferences>('set_preferences', { preferences })
      setData(current => current && { ...current, preferences: saved })
      setRecording(undefined)
    } catch (error) { setError(errorText(error)) }
    finally { setSaving(false) }
  }
  function setShortcut(index: number, key: string) {
    if (!data) return
    const shortcuts = [...data.preferences.shortcuts] as Preferences['shortcuts']
    shortcuts[index] = key
    void save({ ...data.preferences, shortcuts })
  }
  return <Panel title="偏好设置">
    <nav className="tabs" aria-label="偏好设置">
      {[{ id: 'shortcuts', label: '快捷键', Icon: Keyboard }, { id: 'general', label: '通用', Icon: Settings2 }, { id: 'data', label: '数据', Icon: FolderOpen }]
        .map(({ id, label, Icon }) =>
          <button key={id} data-current={tab === id} onClick={() => { setTab(id); setRecording(undefined); setError('') }}>
            <Icon />{label}</button>)}
    </nav>
    {data && <div key={tab} className="panel-body settings-body surface-content">
      {tab === 'shortcuts' && <>
        <div className="settings-group">{shortcutLabels.map((label, index) =>
          <div key={label} className="setting-row">
            <span>{label}</span>
            <button className="shortcut" disabled={saving} data-recording={recording === index}
              aria-label={`录制${label}快捷键`} onClick={() => setRecording(index)}
              onBlur={() => setRecording(current => current === index ? undefined : current)}
              onKeyDown={event => {
                if (recording !== index || event.key === 'Tab') return
                event.preventDefault()
                if (event.key === 'Escape') { setRecording(undefined); return }
                const key = captureShortcut(event)
                if (key) setShortcut(index, key)
              }}>{recording === index ? '请按下快捷键…' : data.preferences.shortcuts[index] || '未设置'}</button>
            <ToolButton label={`清空${label}快捷键`} disabled={saving || !data.preferences.shortcuts[index]}
              onClick={() => setShortcut(index, '')}><X /></ToolButton>
          </div>)}</div>
        <button className="system-button" disabled={saving}
          onClick={() => void save({ ...data.preferences, shortcuts: defaultShortcuts })}>恢复默认快捷键</button>
      </>}
      {tab === 'general' && <div className="settings-group">
        <label className="setting-row"><span>拖到屏幕边缘时收纳便签</span>
          <input type="checkbox" disabled={saving} checked={data.preferences.dockAtEdges}
            onChange={event => void save({ ...data.preferences, dockAtEdges: event.target.checked })} /></label>
        <label className="setting-row"><span>便签跟随当前虚拟桌面</span>
          <input type="checkbox" disabled={saving} checked={data.preferences.followDesktop}
            onChange={event => void save({ ...data.preferences, followDesktop: event.target.checked })} /></label>
      </div>}
      {tab === 'data' && <>
        <div className="settings-group">
          <div className="setting-row"><span>正在使用</span><strong>{data.active} 张</strong></div>
          <div className="setting-row"><span>已归档</span><strong>{data.archived.length} 张</strong></div>
        </div>
        <p className="data-path">{data.dataPath}</p>
        <button className="system-button" onClick={() => void invoke('open_data_folder').catch(error => setError(errorText(error)))}>
          <FolderOpen /> 在资源管理器中显示</button>
      </>}
      {error && <p className="error">{error}</p>}
    </div>}
    {!data && error && <p className="panel-body error">{error}</p>}
  </Panel>
}

export function AboutPanel() {
  return <Panel title="关于 DNote 便签">
    <div className="about-body">
      <img src={icon} alt="" width="68" height="68" />
      <strong>DNote 便签</strong>
      <p>Windows 版 · 0.1.0</p>
    </div>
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
