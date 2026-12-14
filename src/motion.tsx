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

export function dissolveSurface(element: HTMLElement | null, colorSource = element) {
  if (!element || !colorSource || window.matchMedia('(prefers-reduced-motion: reduce)').matches) return
  const { left, top, width, height } = element.getBoundingClientRect()
  const canvas = document.createElement('canvas')
  const context = canvas.getContext('2d')
  if (!context || !width || !height) return animateSurface(element, false)

  const pixelRatio = Math.min(window.devicePixelRatio, 2)
  canvas.className = 'delete-particles'
  canvas.setAttribute('aria-hidden', 'true')
  canvas.width = Math.round(window.innerWidth * pixelRatio)
  canvas.height = Math.round(window.innerHeight * pixelRatio)
  canvas.style.width = `${window.innerWidth}px`
  canvas.style.height = `${window.innerHeight}px`
  context.scale(pixelRatio, pixelRatio)
  document.body.append(canvas)

  const style = getComputedStyle(colorSource)
  const paper = style.getPropertyValue('--paper').trim() || '#fff0ad'
  const ink = style.getPropertyValue('--ink').trim() || '#372825'
  const spacing = Math.max(5, Math.sqrt(width * height / 950))
  const particles: Array<{
    x: number; y: number; dx: number; dy: number; size: number; delay: number; color: string
  }> = []
  for (let y = spacing / 2; y < height; y += spacing) {
    for (let x = spacing / 2; x < width; x += spacing) {
      const shade = Math.random()
      particles.push({
        x: left + x + (Math.random() - .5) * spacing,
        y: top + y + (Math.random() - .5) * spacing,
        dx: (x / width - .5) * 30 + (Math.random() - .5) * 32,
        dy: (Math.random() - .7) * 48,
        size: spacing * (.24 + Math.random() * .59),
        delay: (1 - x / width) * .22 + Math.random() * .17,
        color: shade < .06 ? ink : shade < .19 ? '#fff9ed' : paper,
      })
    }
  }

  const fade = element.animate([{ opacity: 1 }, { opacity: 0 }], {
    duration: 220, easing: 'ease-in', fill: 'forwards',
  })
  const duration = 480
  const started = performance.now()
  let frame = 0
  const draw = (now: number) => {
    const elapsed = (now - started) / duration
    context.clearRect(0, 0, canvas.width / pixelRatio, canvas.height / pixelRatio)
    for (const particle of particles) {
      const progress = (elapsed - particle.delay) / (1 - particle.delay)
      if (progress < 0 || progress >= 1) continue
      const drift = 1 - (1 - progress) ** 2
      const size = particle.size * (1 - progress * .82)
      context.fillStyle = particle.color
      context.globalAlpha = Math.min(progress * 12, 1) * (1 - progress ** 2)
      context.fillRect(particle.x + particle.dx * drift, particle.y + particle.dy * drift, size, size)
    }
    if (elapsed < 1) frame = requestAnimationFrame(draw)
  }
  frame = requestAnimationFrame(draw)
  let complete: () => void = () => {}
  const finished = new Promise<void>(resolve => { complete = resolve })
  const timer = setTimeout(complete, duration)
  return {
    finished,
    cancel() {
      clearTimeout(timer)
      cancelAnimationFrame(frame)
      fade.cancel()
      canvas.remove()
      complete()
    },
  }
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
