import { useRef, type MouseEvent, type PointerEvent } from 'react'

interface Drag {
  id: number
  x: number
  y: number
  start: number
  active: boolean
}

// Leave vertical scrolling to Chromium. Acquire the pointer only when the
// movement is clearly horizontal, so a tap still reaches the original button.
export function useHorizontalDrag<T extends HTMLElement>(
  start: (event: PointerEvent<T>) => number | null,
  move: (value: number, event: PointerEvent<T>) => void,
  finish: (value: number | null, event: PointerEvent<T>) => void,
) {
  const gesture = useRef<Drag | null>(null)
  const swiped = useRef(false)
  function end(event: PointerEvent<T>) {
    const g = gesture.current
    if (!g || g.id !== event.pointerId) return
    gesture.current = null
    if (!g.active) return
    finish(event.type === 'pointerup' ? g.start + event.clientX - g.x : null, event)
  }
  return {
    onPointerDown(event: PointerEvent<T>) {
      if (event.button !== 0 || !event.isPrimary) return
      swiped.current = false
      const offset = start(event)
      if (offset === null) return
      gesture.current = { id: event.pointerId, x: event.clientX, y: event.clientY, start: offset, active: false }
    },
    onPointerMove(event: PointerEvent<T>) {
      const g = gesture.current
      if (!g || g.id !== event.pointerId) return
      const x = event.clientX - g.x
      if (!g.active) {
        const y = Math.abs(event.clientY - g.y)
        if (y > 6 && y > Math.abs(x)) { gesture.current = null; return }
        if (Math.abs(x) < 7) return
        g.active = swiped.current = true
        if (event.isTrusted) event.currentTarget.setPointerCapture(event.pointerId)
      }
      move(g.start + x, event)
    },
    onPointerUp: end,
    onPointerCancel: end,
    onLostPointerCapture: end,
    onClickCapture(event: MouseEvent<T>) {
      if (swiped.current && event.detail) {
        event.preventDefault()
        event.stopPropagation()
        swiped.current = false
      }
    },
  }
}
