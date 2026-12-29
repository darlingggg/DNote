import { useEffect, useLayoutEffect, useRef, useState } from 'react'
import { autoUpdate, computePosition, flip, offset, shift } from '@floating-ui/dom'
import type { ButtonHTMLAttributes, ReactNode } from 'react'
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
