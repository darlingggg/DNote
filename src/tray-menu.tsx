import { useEffect, useRef, useState } from 'react'
import type { KeyboardEvent } from 'react'
import { invoke } from '@tauri-apps/api/core'
import { getCurrentWebviewWindow } from '@tauri-apps/api/webviewWindow'
import { Archive, Eye, EyeOff, Info, LogOut, Plus, Settings2 } from 'lucide-react'
import { appAction, errorText } from './api'
import icon from '../src-tauri/icons/icon.png?no-inline'
import './tray-menu.css'

const groups = [
  [{ id: 'settings', title: '偏好设置', icon: Settings2 }],
  [
    { id: 'new', title: '新建便签', icon: Plus, shortcut: 0 },
    { id: 'show', title: '显示所有便签', icon: Eye, shortcut: 1 },
    { id: 'hide', title: '隐藏所有便签', icon: EyeOff, shortcut: 2 },
    { id: 'archive', title: '已归档的便签', icon: Archive },
  ],
  [
    { id: 'about', title: '关于 DNote 便签', icon: Info },
  ],
  [{ id: 'quit', title: '退出', icon: LogOut }],
]

export function TrayMenu() {
  const [shortcuts, setShortcuts] = useState<string[]>([])
  const [error, setError] = useState('')
  const [keyboard, setKeyboard] = useState(false)
  const [visible, setVisible] = useState(false)
  const menu = useRef<HTMLDivElement>(null)

  useEffect(() => {
    const window = getCurrentWebviewWindow()
    let hide: ReturnType<typeof setTimeout> | undefined
    const listeners = [
      window.listen<string[]>('tray-menu-opened', ({ payload }) => {
        clearTimeout(hide)
        setShortcuts(payload)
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

  function navigate(event: KeyboardEvent<HTMLDivElement>) {
    if (event.key === 'Escape') {
      event.preventDefault()
      void getCurrentWebviewWindow().close()
      return
    }
    const buttons = Array.from(menu.current?.querySelectorAll('button') ?? [])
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
      <div className="tray-menu-title" aria-hidden="true"><img src={icon} alt="" /><span>DNote 便签</span></div>
      {groups.map(group => <div key={group[0].id} className="tray-menu-group" role="group">
        {group.map(({ id, title, icon: Icon, shortcut }) => <button key={id} type="button"
          role="menuitem" className="tray-menu-item" data-action={id} onClick={() => {
            void getCurrentWebviewWindow().close().then(() => appAction(id)).catch(value => setError(errorText(value)))
          }}>
          <Icon /><span>{title}</span>
          {shortcut !== undefined && shortcuts[shortcut] && <kbd>{shortcuts[shortcut]}</kbd>}
        </button>)}
      </div>)}
      {error && <div className="tray-menu-error" role="alert">{error}</div>}
    </div>
  </div>
}
