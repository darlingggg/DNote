import { useLayoutEffect, useRef, useState } from 'react'
import type { ReactElement } from 'react'

const exitDuration = 120

export function MotionLayer({ children }: { children: ReactElement | null | false }) {
  const previous = useRef<ReactElement | null>(null)
  const [, clear] = useState(0)
  const exiting = !children
  useLayoutEffect(() => {
    if (children) {
      previous.current = children
    } else if (previous.current) {
      const duration = window.matchMedia('(prefers-reduced-motion: reduce)').matches ? 0 : exitDuration
      const timeout = setTimeout(() => {
        previous.current = null
        clear(value => value + 1)
      }, duration)
      return () => clearTimeout(timeout)
    }
  }, [children])
  const content = children || previous.current
  if (!content) return null
  return <div className="motion-layer" data-exiting={exiting} inert={exiting}>{content}</div>
}
