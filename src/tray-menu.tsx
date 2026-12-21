import { useEffect, useLayoutEffect, useRef, useState } from 'react'
import type { KeyboardEvent } from 'react'
import { invoke } from '@tauri-apps/api/core'
import { getCurrentWebviewWindow } from '@tauri-apps/api/webviewWindow'
import { Archive, ChevronDown, ChevronLeft, ClipboardPlus, Eye, EyeOff, GalleryHorizontalEnd, Info, LayoutTemplate, LogOut, Plus, Search, Settings2, StickyNote } from 'lucide-react'
import { appAction, customColorStyle, errorText, type Note } from './api'
import { createClipboardNote } from './clipboard'
import icon from '../src-tauri/icons/icon.png?no-inline'
import './tray-menu.css'

const newActions = [
  { id: 'new', title: '新建便签', icon: Plus, shortcut: 0 },
  { id: 'templates', title: '从模板新建', icon: LayoutTemplate },
  { id: 'clipboard', title: '从剪贴板新建', icon: ClipboardPlus, shortcut: 4 },
]
const noteActions = [
  { id: 'show', title: '显示所有便签', icon: Eye, shortcut: 1 },
  { id: 'hide', title: '隐藏所有便签', icon: EyeOff, shortcut: 2 },
  { id: 'archive', title: '已归档的便签', icon: Archive },
]

export function TrayMenu() {
  type Summary = { active: number; archived: number; reminders: number; hasUpdate: boolean; shortcuts: string[]; recent: Pick<Note, 'id' | 'preview' | 'color' | 'customColor'>[] }
  const [summary, setSummary] = useState<Summary>({ active: 0, archived: 0, reminders: 0, hasUpdate: false, recent: [], shortcuts: [] })
  const { shortcuts } = summary
  const [error, setError] = useState('')
  const [keyboard, setKeyboard] = useState(false)
  const [visible, setVisible] = useState(false)
  const [recentOpen, setRecentOpen] = useState(true)
  const [choosingSource, setChoosingSource] = useState(false)
  const menu = useRef<HTMLDivElement>(null)
  const recentList = useRef<HTMLDivElement>(null)
  const backButton = useRef<HTMLButtonElement>(null)
  const newButton = useRef<HTMLButtonElement>(null)
  const returnFocus = useRef(false)
  const anchorHeight = useRef(0)

  useEffect(() => {
    const window = getCurrentWebviewWindow()
    let hide: ReturnType<typeof setTimeout> | undefined
    let captures = Promise.resolve()
    const listeners = [
      window.listen<{ text: string; html: string }>('clipboard-note', ({ payload }) => {
        captures = captures.then(() => createClipboardNote(payload)).catch(async error => {
          await invoke('notify_clipboard_error', { message: errorText(error) }).catch(console.error)
        })
      }),
      window.listen<Summary>('tray-menu-opened', ({ payload }) => {
        clearTimeout(hide)
        setSummary(payload)
        setKeyboard(false)
        setError('')
        setChoosingSource(false)
        returnFocus.current = false
        setVisible(true)
        menu.current?.focus()
      }),
      window.listen('tray-menu-closing', () => {
        setVisible(false)
        const duration = globalThis.matchMedia('(prefers-reduced-motion: reduce)').matches ? 0 : 135
        hide = setTimeout(() => { void invoke('tray_menu_hidden').catch(console.error) }, duration)
      }),
    ]
    void Promise.all(listeners).then(() => invoke('tray_menu_ready')).catch(value => setError(errorText(value)))
    return () => { clearTimeout(hide); listeners.forEach(listener => void listener.then(stop => stop())) }
  }, [])

  useLayoutEffect(() => {
    const panel = menu.current
    const list = recentList.current
    if (!visible || !panel) return
    const frame = getComputedStyle(panel.parentElement!)
    const padding = parseFloat(frame.paddingTop) + parseFloat(frame.paddingBottom)
    const base = panel.scrollHeight + panel.offsetHeight - panel.clientHeight + padding - (list?.offsetHeight ?? 0)
    if (!choosingSource) anchorHeight.current = base + (list?.firstElementChild?.scrollHeight ?? 0)
    const expandedHeight = Math.max(base, anchorHeight.current)
    let cancelled = false
    const present = () => {
      if (cancelled) return
      void invoke('present_tray_menu', { logicalHeight: list && recentOpen ? expandedHeight : base, expandedHeight })
        .catch(value => setError(errorText(value)))
    }
    // Reserve space before unfolding. Keep it until the last folding frame has painted.
    if (!list || recentOpen) present()
    else void Promise.allSettled(list.getAnimations().map(animation => animation.finished)).then(present)
    return () => { cancelled = true }
  }, [visible, summary, recentOpen, choosingSource, error])

  useLayoutEffect(() => {
    if (!visible) return
    if (choosingSource) backButton.current?.focus({ preventScroll: true })
    else if (returnFocus.current) {
      newButton.current?.focus({ preventScroll: true })
      returnFocus.current = false
    }
  }, [choosingSource, visible])

  function run(action: string) {
    void getCurrentWebviewWindow().close().then(() => appAction(action)).catch(value => setError(errorText(value)))
  }

  function navigate(event: KeyboardEvent<HTMLDivElement>) {
    if (event.key === 'Escape' || (event.key === 'ArrowLeft' && choosingSource)) {
      event.preventDefault()
      if (choosingSource) setChoosingSource(false)
      else void getCurrentWebviewWindow().close()
      return
    }
    const buttons = Array.from(menu.current?.querySelectorAll('button') ?? []).filter(button => !button.closest('[inert]'))
    if (!buttons.length) return
    const current = buttons.indexOf(document.activeElement as HTMLButtonElement)
    let next: number
    switch (event.key) {
      case 'ArrowDown': case 'ArrowRight': next = (current + 1) % buttons.length; break
      case 'ArrowUp': case 'ArrowLeft': next = current <= 0 ? buttons.length - 1 : current - 1; break
      case 'Home': next = 0; break
      case 'End': next = buttons.length - 1; break
      case 'Tab':
        next = event.shiftKey ? (current <= 0 ? buttons.length - 1 : current - 1) : (current + 1) % buttons.length
        break
      default: return
    }
    event.preventDefault()
    setKeyboard(true)
    buttons[next]?.focus()
  }

  return <div className="tray-menu-frame" onContextMenu={event => event.preventDefault()} onPointerDown={event => {
    if (event.target === event.currentTarget) void getCurrentWebviewWindow().close()
  }}>
    <div className="tray-menu" role="menu" aria-label="DNote 便签" tabIndex={-1} ref={menu}
      data-visible={visible} data-keyboard={keyboard} onKeyDown={navigate} onPointerMove={() => setKeyboard(false)}>
      {!choosingSource ? <>
        <div className="tray-menu-title"><img src={icon} alt="" /><span>DNote 便签</span>
          <button className="tool" role="menuitem" aria-label="偏好设置" data-tip="偏好设置" onClick={() => run('settings')}><Settings2 /></button>
        </div>
        <div className="tray-overview" role="group" aria-label="便签概况">
          <span>使用中 <strong>{summary.active}</strong></span>
          <span>待提醒 <strong>{summary.reminders}</strong></span>
          <span>已归档 <strong>{summary.archived}</strong></span>
        </div>
        <div className="tray-actions">
          <div className="tray-quick" role="group" aria-label="常用操作">
            <button ref={newButton} className="tray-menu-item" role="menuitem" data-action="new" aria-label="新建便签"
              aria-haspopup="menu" onClick={() => { returnFocus.current = true; setChoosingSource(true) }}><Plus />新建</button>
            <button className="tray-menu-item" role="menuitem" aria-label="搜索便签" title={shortcuts[3]} onClick={() => run('search')}><Search />搜索</button>
            <button className="tray-menu-item" role="menuitem" onClick={() => run('today')}><GalleryHorizontalEnd />今日便签墙</button>
          </div>
          <div className="tray-navigation" role="group">
            {summary.recent.length > 0 ? <div className="tray-recent"><button type="button" role="menuitem" className="tray-menu-item tray-disclosure" aria-expanded={recentOpen}
              aria-controls="tray-recent-list" onClick={() => setRecentOpen(value => !value)}><span>最近便签</span><ChevronDown size={14} /></button>
              <div ref={recentList} id="tray-recent-list" className="tray-recent-list" inert={!recentOpen}>
                <div>{summary.recent.slice(0, 2).map(note => <button key={note.id} role="menuitem" className="tray-menu-item" onClick={() => {
                  void invoke('open_tray_note', { id: note.id }).then(() => getCurrentWebviewWindow().close()).catch(value => setError(errorText(value)))
                }}><i data-color={note.color} style={customColorStyle(note.customColor)} /><span>{note.preview || '空白便签'}</span></button>)}
                </div>
              </div>
            </div> : <div className="tray-empty" role="group" aria-label="最近便签">
              <span className="tray-empty-icon"><StickyNote /></span>
              <span className="tray-empty-copy"><strong>暂无最近便签</strong><small>新建后可从这里快速打开</small></span>
              <button className="tool" role="menuitem" aria-label="新建空白便签" data-tip="新建空白便签" onClick={() => run('new')}><Plus /></button>
            </div>}
          </div>
          <div className="tray-menu-group tray-direct" role="group" aria-label="便签管理">
            {noteActions.map(({ id, title, icon: Icon, shortcut }) => <button key={id} type="button" role="menuitem"
              className="tray-menu-item" onClick={() => run(id)}><Icon /><span>{title}</span>
              {shortcut !== undefined && shortcuts[shortcut] && <kbd>{shortcuts[shortcut]}</kbd>}
            </button>)}
          </div>
        </div>
        <div className="tray-footer" role="group">
          <button className="tray-menu-item" role="menuitem" aria-label={summary.hasUpdate ? '软件更新可用' : '关于 DNote 便签'} onClick={() => run('about')}>
            <Info />{summary.hasUpdate ? '更新可用' : '关于'}
          </button>
          <button className="tray-menu-item" role="menuitem" data-action="quit" onClick={() => run('quit')}><LogOut />退出</button>
        </div>
      </> : <>
        <div className="tray-menu-title tray-subtitle">
          <button ref={backButton} type="button" className="tool" role="menuitem" aria-label="返回托盘首页" onClick={() => setChoosingSource(false)}>
            <ChevronLeft />
          </button><span>新建便签</span>
        </div>
        <div className="tray-menu-group" role="group">{newActions.map(({ id, title, icon: Icon, shortcut }) =>
          <button key={id} type="button" role="menuitem" className="tray-menu-item" data-action={id} onClick={() => run(id)}>
            <Icon /><span>{title}</span>{shortcut !== undefined && shortcuts[shortcut] && <kbd>{shortcuts[shortcut]}</kbd>}
          </button>)}</div>
      </>}
      {error && <div className="tray-menu-error" role="alert">{error}</div>}
    </div>
  </div>
}
