import { useEffect, useLayoutEffect, useRef, useState } from 'react'
import { autoUpdate, computePosition, flip, offset, shift } from '@floating-ui/dom'
import type { ButtonHTMLAttributes, ReactNode } from 'react'
import { getCurrentWindow } from '@tauri-apps/api/window'
import { ChevronLeft, Trash2, X } from 'lucide-react'
import { animateSurface } from './motion'

export function ToolButton({ label, active, children, ...props }: ButtonHTMLAttributes<HTMLButtonElement> & {
  label: string
  active?: boolean
  children: ReactNode
}) {
  return <button type="button" className="tool" data-tip={label} aria-label={label}
    data-active={active || undefined} {...props}>{children}</button>
}

export function Tooltips() {
  const [anchor, setAnchor] = useState<HTMLElement | null>(null)
  const tip = useRef<HTMLDivElement>(null)
  useEffect(() => {
    let timer: ReturnType<typeof setTimeout>
    let current: HTMLElement | null = null
    function clear() { clearTimeout(timer); current = null; setAnchor(null) }
    function hover(event: Event) {
      const next = (event.target as HTMLElement).closest?.<HTMLElement>('[data-tip]') ?? null
      if (current === next) return
      clear()
      current = next
      if (next) timer = setTimeout(() => setAnchor(next.isConnected ? next : null), 350)
    }
    document.addEventListener('pointerover', hover)
    document.addEventListener('focusin', hover)
    document.addEventListener('pointerdown', clear, true)
    document.addEventListener('keydown', clear, true)
    document.addEventListener('scroll', clear, true)
    document.addEventListener('pointerleave', clear)
    window.addEventListener('blur', clear)
    return () => {
      clearTimeout(timer)
      document.removeEventListener('pointerover', hover)
      document.removeEventListener('focusin', hover)
      document.removeEventListener('pointerdown', clear, true)
      document.removeEventListener('keydown', clear, true)
      document.removeEventListener('scroll', clear, true)
      document.removeEventListener('pointerleave', clear)
      window.removeEventListener('blur', clear)
    }
  }, [])
  useLayoutEffect(() => {
    const element = tip.current
    if (!anchor || !element) return
    return autoUpdate(anchor, element, () => {
      void computePosition(anchor, element, { strategy: 'fixed', placement: 'bottom', middleware: [offset(6), flip(), shift({ padding: 5 })] })
        .then(({ x, y }) => Object.assign(element.style, { left: x + 'px', top: y + 'px', visibility: 'visible' }))
    })
  }, [anchor])
  return anchor && <div ref={tip} role="tooltip" className="app-tip">{anchor.dataset.tip}</div>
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

export function NoteActions({ children, close, label = '便签操作', footer }: {
  children: ReactNode; close: () => void; label?: string; footer?: ReactNode
}) {
  const sheet = useRef<HTMLDialogElement>(null)
  useLayoutEffect(() => {
    const dialog = sheet.current!
    dialog.showModal()
    return () => dialog.close()
  }, [])
  return <dialog ref={sheet} className="note-sheet" aria-label={label}
    onCancel={event => { event.preventDefault(); close() }}
    onPointerDown={event => {
      if (event.target !== event.currentTarget) return
      const rect = event.currentTarget.getBoundingClientRect()
      if (event.clientX < rect.left || event.clientX > rect.right || event.clientY < rect.top || event.clientY > rect.bottom) close()
    }}>
    <div className="sheet-rows">{children}</div>
    <div className="sheet-footer"><button className="sheet-cancel" onClick={close}>取消</button>{footer}</div>
  </dialog>
}

export function Confirm({ title, children, confirm, cancel }: {
  title: string
  children: ReactNode
  confirm: () => void
  cancel: () => void
}) {
  return <div className="modal-shade" onPointerDown={event => { if (event.target === event.currentTarget) cancel() }}>
    <div className="dialog confirm-dialog" role="alertdialog" aria-modal="true" aria-label={title} onKeyDown={event => {
      if (event.key === 'Tab') {
        const buttons = event.currentTarget.querySelectorAll('button')
        event.preventDefault()
        buttons[document.activeElement === buttons[0] ? 1 : 0].focus()
      }
      if (event.key === 'Escape') {
        event.preventDefault()
        event.stopPropagation()
        cancel()
      }
    }}>
      <span className="confirm-symbol"><Trash2 /></span><strong>{title}</strong>
      <p>{children}</p>
      <div className="dialog-actions"><button autoFocus onClick={cancel}>取消</button><button className="danger" onClick={confirm}>永久删除</button></div>
    </div>
  </div>
}

export function Panel({ title, children, back }: { title: string; children: ReactNode; back?: () => void }) {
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
      if (back) back()
      else void close().catch(console.error)
    }
  }}>
    <header className="system-title" onPointerDown={event => {
      if (event.button === 0 && !(event.target as HTMLElement).closest('button')) {
        void getCurrentWindow().startDragging().catch(console.error)
      }
    }}>
      {back && <button type="button" autoFocus className="nav-back" onClick={back}><ChevronLeft />返回</button>}
      <strong>{title}</strong>
      <ToolButton label="关闭窗口" onClick={() => void close().catch(console.error)}><X /></ToolButton>
    </header>
    {children}
    <ResizeHandles />
  </main>
}
