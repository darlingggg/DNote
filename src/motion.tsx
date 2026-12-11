import { useLayoutEffect, useRef, useState } from 'react'
import type { ReactElement } from 'react'

const easeOut = 'cubic-bezier(.22,.8,.28,1)'
const easeIn = 'cubic-bezier(.35,0,.6,1)'
const exitDuration = 120

export function animateSurface(element: HTMLElement | null, entering: boolean) {
  if (!element || window.matchMedia('(prefers-reduced-motion: reduce)').matches) return
  return element.animate(
    entering
      ? [{ opacity: 0, transform: 'translateY(5px) scale(.985)' }, { opacity: 1, transform: 'none' }]
      : [{ opacity: 1, transform: 'none' }, { opacity: 0, transform: 'translateY(3px) scale(.988)' }],
    { duration: entering ? 170 : exitDuration, easing: entering ? easeOut : easeIn, fill: entering ? 'none' : 'forwards' },
  )
}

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
