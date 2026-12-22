import { useEffect, useRef, useState } from 'react'
import { invoke } from '@tauri-apps/api/core'
import { getCurrentWebviewWindow } from '@tauri-apps/api/webviewWindow'
import { customColorStyle, errorText } from './api'
import type { Note, TaskProgress } from './api'

type DockLayout = {
  edge: NonNullable<Note['edge']>
  tabLength: number
  notes: (Pick<Note, 'id' | 'color' | 'customColor' | 'preview'> & { tasks: TaskProgress })[]
}
type DockEntry = DockLayout['notes'][number]
type Preview = { note: DockEntry; edge: DockLayout['edge'] }

export function DockRail() {
  const [layout, setLayout] = useState<DockLayout | null>(null)
  const [opening, setOpening] = useState<string>()
  const [error, setError] = useState('')
  const hover = useRef<ReturnType<typeof setTimeout> | undefined>(undefined)
  const preview = (id: string, button: HTMLButtonElement) => {
    clearTimeout(hover.current)
    const bounds = button.getBoundingClientRect()
    hover.current = setTimeout(() => {
      void invoke('dock_preview', { id, center: [bounds.x + bounds.width / 2, bounds.y + bounds.height / 2] }).catch(console.error)
    }, 210)
  }
  const dismissPreview = () => {
    clearTimeout(hover.current)
    void invoke('dock_preview', { id: null, center: null }).catch(console.error)
  }
  useEffect(() => {
    const listener = getCurrentWebviewWindow().listen<DockLayout>('dock-layout', ({ payload }) => setLayout(payload))
    void listener.then(() => invoke<DockLayout | null>('dock_layout')).then(setLayout).catch(value => setError(errorText(value)))
    return () => { clearTimeout(hover.current); void listener.then(stop => stop()) }
  }, [])
  useEffect(() => {
    if (layout) void invoke('dock_ready').catch(value => setError(errorText(value)))
  }, [layout])
  if (!layout) return null
  return <div className="dock-rail" data-edge={layout.edge} aria-label="已收纳的便签"
    onContextMenu={event => event.preventDefault()}>
    {layout.notes.map(note => {
      const { done, total } = note.tasks
      const fraction = `${done}/${total}`
      const count = fraction.length <= 4 ? fraction : `${Math.floor(done * 100 / total)}%`
      const label = note.preview ? `展开便签 · ${note.preview}` : '展开空白便签'
      return <button key={note.id} className="dock-tab" data-color={note.color}
      style={{ ...customColorStyle(note.customColor), flexBasis: layout.tabLength }} disabled={opening === note.id}
      aria-description={error || undefined} aria-label={total ? `${label} · 已完成 ${fraction}` : label}
      onPointerEnter={event => preview(note.id, event.currentTarget)}
      onPointerLeave={dismissPreview}
      onFocus={event => preview(note.id, event.currentTarget)}
      onBlur={dismissPreview}
      onClick={() => {
        dismissPreview()
        setOpening(note.id)
        setError('')
        void invoke('expand_note', { id: note.id }).catch(value => setError(errorText(value)))
          .finally(() => setOpening(current => current === note.id ? undefined : current))
      }}>{total > 0 && <span className="dock-task-count" data-compact={count.length > 3} aria-hidden="true">{count}</span>}</button>
    })}
  </div>
}

export function DockPreview() {
  const [preview, setPreview] = useState<Preview | null>(null)
  const [requested, setRequested] = useState(false)
  const [visible, setVisible] = useState(false)
  useEffect(() => {
    const update = (content: Preview | null) => {
      if (content) setPreview(content)
      setRequested(Boolean(content))
    }
    let receivedEvent = false
    const listener = getCurrentWebviewWindow().listen<Preview | null>('dock-preview-content', ({ payload }) => {
      receivedEvent = true
      update(payload)
    })
    void listener.then(() => invoke<Preview | null>('dock_preview_content')).then(content => {
      if (!receivedEvent) update(content)
    }).catch(console.error)
    return () => { void listener.then(stop => stop()) }
  }, [])

  useEffect(() => {
    let active = true
    let frame = 0
    if (requested) {
      void invoke('dock_preview_ready').then(() => {
        if (active) frame = requestAnimationFrame(() => {
          frame = requestAnimationFrame(() => setVisible(true))
        })
      }).catch(console.error)
    } else {
      setVisible(false)
    }
    return () => {
      active = false
      cancelAnimationFrame(frame)
    }
  }, [requested, preview])

  useEffect(() => {
    if (requested || visible || !preview) return
    const delay = window.matchMedia('(prefers-reduced-motion: reduce)').matches ? 0 : 180
    const timer = setTimeout(() => {
      void invoke('dock_preview_hidden').catch(console.error)
    }, delay)
    return () => clearTimeout(timer)
  }, [requested, visible, preview])

  if (!preview) return null
  const { note, edge } = preview
  const { done, total, nextTask } = note.tasks
  return <aside className="dock-preview" data-color={note.color} data-edge={edge} data-visible={visible}
    aria-hidden={!visible} style={customColorStyle(note.customColor)} role="tooltip">
    <span className="dock-preview-color" />
    <span className="dock-preview-body">
      <span className="dock-preview-text" data-has-tasks={total > 0}>{note.preview || '空白便签'}</span>
      {total > 0 && <>
        <span className="dock-task-progress"><progress value={done} max={total} aria-label="待办完成进度" /><span>{done}/{total}</span></span>
        <span className="dock-next-task">{nextTask || '待办已全部完成'}</span>
      </>}
    </span>
  </aside>
}
