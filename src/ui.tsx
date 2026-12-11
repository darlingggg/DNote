import { useRef } from 'react'
import type { ButtonHTMLAttributes, ReactNode } from 'react'
import { getCurrentWindow } from '@tauri-apps/api/window'
import { X } from 'lucide-react'
import { animateSurface } from './motion'

export function ToolButton({ label, active, children, ...props }: ButtonHTMLAttributes<HTMLButtonElement> & {
  label: string
  active?: boolean
  children: ReactNode
}) {
  return <button type="button" className="tool" title={label} aria-label={label}
    data-active={active || undefined} {...props}>{children}</button>
}

export function ResizeHandles() {
  const directions = ['North', 'NorthEast', 'East', 'SouthEast', 'South', 'SouthWest', 'West', 'NorthWest'] as const
  return <>{directions.map(direction =>
    <div className={`resize resize-${direction.toLowerCase()}`} key={direction} onPointerDown={event => {
      if (event.button === 0) {
        event.preventDefault()
        void getCurrentWindow().startResizeDragging(direction).catch(console.error)
      }
    }} />
  )}</>
}

export function Confirm({ title, children, confirm, cancel }: {
  title: string
  children: ReactNode
  confirm: () => void
  cancel: () => void
}) {
  return <div className="modal-shade" onPointerDown={event => { if (event.target === event.currentTarget) cancel() }}>
    <div className="dialog" role="alertdialog" aria-modal="true" aria-label={title} onKeyDown={event => {
      if (event.key === 'Escape') {
        event.preventDefault()
        event.stopPropagation()
        cancel()
      }
    }}>
      <strong>{title}</strong>
      <p>{children}</p>
      <div className="dialog-actions"><button autoFocus onClick={cancel}>取消</button><button className="danger" onClick={confirm}>永久删除</button></div>
    </div>
  </div>
}

export function Panel({ title, children }: { title: string; children: ReactNode }) {
  const panel = useRef<HTMLElement>(null)
  const closing = useRef(false)
  async function close() {
    if (closing.current) return
    closing.current = true
    const exit = animateSurface(panel.current, false)
    try {
      await exit?.finished
      await getCurrentWindow().close()
    } finally {
      exit?.cancel()
      closing.current = false
    }
  }
  return <main ref={panel} className="system-panel" onKeyDown={event => {
    if (event.key === 'Escape' && !event.defaultPrevented && !panel.current?.querySelector('[aria-modal=true]')) {
      event.preventDefault()
      void close().catch(console.error)
    }
  }}>
    <header className="system-title" onPointerDown={event => {
      if (event.button === 0 && !(event.target as HTMLElement).closest('button')) {
        void getCurrentWindow().startDragging().catch(console.error)
      }
    }}>
      <strong>{title}</strong>
      <ToolButton label="关闭窗口" onClick={() => void close().catch(console.error)}><X /></ToolButton>
    </header>
    {children}
    <ResizeHandles />
  </main>
}
