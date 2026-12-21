import { useEffect, useLayoutEffect, useRef, useState } from 'react'
import type { KeyboardEvent } from 'react'
import { invoke } from '@tauri-apps/api/core'
import { getCurrentWebviewWindow } from '@tauri-apps/api/webviewWindow'
import { Archive, ChevronDown, ClipboardPlus, Eye, EyeOff, GalleryHorizontalEnd, Info, LayoutTemplate, LogOut, Plus, Search, Settings2 } from 'lucide-react'
import { appAction, customColorStyle, errorText, type Note } from './api'
import { createClipboardNote } from './clipboard'
import icon from '../src-tauri/icons/icon.png?no-inline'
import './tray-menu.css'

const groups = [
  [
    { id: 'new', title: '新建便签', icon: Plus, shortcut: 0 },
    { id: 'templates', title: '从模板新建', icon: LayoutTemplate },
    { id: 'clipboard', title: '从剪贴板新建', icon: ClipboardPlus, shortcut: 4 },
    { id: 'search', title: '搜索便签', icon: Search, shortcut: 3 },
    { id: 'show', title: '显示所有便签', icon: Eye, shortcut: 1 },
    { id: 'hide', title: '隐藏所有便签', icon: EyeOff, shortcut: 2 },
    { id: 'archive', title: '已归档的便签', icon: Archive },
    { id: 'today', title: '今日便签墙', icon: GalleryHorizontalEnd },
  ],
  [
    { id: 'about', title: '关于 DNote 便签', icon: Info },
  ],
  [{ id: 'quit', title: '退出', icon: LogOut }],
]

export function TrayMenu() {
  type Summary = { active: number; archived: number; reminders: number; hasUpdate: boolean; shortcuts: string[]; recent: Pick<Note, 'id' | 'preview' | 'color' | 'customColor'>[] }
  const [summary, setSummary] = useState<Summary>({ active: 0, archived: 0, reminders: 0, hasUpdate: false, recent: [], shortcuts: [] })
  const { shortcuts } = summary
  const [error, setError] = useState('')
  const [keyboard, setKeyboard] = useState(false)
  const [visible, setVisible] = useState(false)
  const [recentOpen, setRecentOpen] = useState(true)
  const menu = useRef<HTMLDivElement>(null)
  const recentList = useRef<HTMLDivElement>(null)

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
    if (!visible || !panel || !list) return
    const frame = getComputedStyle(panel.parentElement!)
    const padding = parseFloat(frame.paddingTop) + parseFloat(frame.paddingBottom)
    const base = panel.scrollHeight + panel.offsetHeight - panel.clientHeight + padding - list.offsetHeight
    const expandedHeight = base + list.firstElementChild!.scrollHeight
    let cancelled = false
    const present = () => {
      if (cancelled) return
      void invoke('present_tray_menu', { logicalHeight: recentOpen ? expandedHeight : base, expandedHeight })
        .catch(value => setError(errorText(value)))
    }
    // Reserve space before unfolding. Keep it until the last folding frame has painted.
    if (recentOpen) present()
    else void Promise.allSettled(list.getAnimations().map(animation => animation.finished)).then(present)
    return () => { cancelled = true }
  }, [visible, summary, recentOpen])

  function navigate(event: KeyboardEvent<HTMLDivElement>) {
    if (event.key === 'Escape') {
      event.preventDefault()
      void getCurrentWebviewWindow().close()
      return
    }
    const buttons = Array.from(menu.current?.querySelectorAll('button') ?? []).filter(button => !button.closest('[inert]'))
    if (!buttons.length) return
    const current = buttons.indexOf(document.activeElement as HTMLButtonElement)
    let next: number
    switch (event.key) {
      case 'ArrowDown': next = (current + 1) % buttons.length; break
      case 'ArrowUp': next = current <= 0 ? buttons.length - 1 : current - 1; break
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
      <div className="tray-menu-title"><img src={icon} alt="" /><span>DNote 便签</span>
        <button className="tool" aria-label="偏好设置" data-tip="偏好设置" onClick={() => void getCurrentWebviewWindow().close().then(() => appAction('settings'))}><Settings2 /></button>
      </div>
      <div className="tray-counts">
        {([['使用中', summary.active], ['待提醒', summary.reminders], ['已归档', summary.archived]] as const).map(([name, value]) =>
          <div key={name}><small>{name}</small><strong>{value}</strong></div>)}
      </div>
      <section className="tray-recent"><button type="button" className="tray-disclosure" aria-expanded={recentOpen} aria-controls="tray-recent-list"
        onClick={() => setRecentOpen(value => !value)}>最近便签<ChevronDown size={14} /></button>
        <div ref={recentList} id="tray-recent-list" className="tray-recent-list" inert={!recentOpen}>
          <div>
            {summary.recent.map(note => <button key={note.id} className="tray-menu-item" onClick={() => {
              void invoke('open_tray_note', { id: note.id }).then(() => getCurrentWebviewWindow().close()).catch(value => setError(errorText(value)))
            }}><i data-color={note.color} style={customColorStyle(note.customColor)} /><span>{note.preview || '空白便签'}</span></button>)}
            {!summary.recent.length && <small>暂无使用中的便签</small>}
          </div>
        </div>
      </section>
      {groups.map(group => <div key={group[0].id} className="tray-menu-group" role="group">
        {group.map(({ id, title, icon: Icon, shortcut }) => <button key={id} type="button"
          role="menuitem" className="tray-menu-item" data-action={id} onClick={() => {
            void getCurrentWebviewWindow().close().then(() => appAction(id)).catch(value => setError(errorText(value)))
          }}>
          <Icon /><span>{id === 'about' && summary.hasUpdate ? '软件更新可用' : title}</span>
          {shortcut !== undefined && shortcuts[shortcut] && <kbd>{shortcuts[shortcut]}</kbd>}
        </button>)}
      </div>)}
      {error && <div className="tray-menu-error" role="alert">{error}</div>}
    </div>
  </div>
}
