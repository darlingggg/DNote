import { useEffect } from 'react'
import type { RefObject } from 'react'
import type { Editor } from '@tiptap/core'

export const NOTE_COLOR_LABELS = ['黄色', '薄荷绿', '蓝色', '粉色'] as const

export const TEXT_COLORS = [
  { label: '深灰', value: '#242429' },
  { label: '红色', value: '#A3273A' },
  { label: '橙色', value: '#855100' },
  { label: '绿色', value: '#146648' },
  { label: '蓝色', value: '#1657AD' },
  { label: '紫色', value: '#753797' },
] as const

export function clamp(value: number, low: number, high: number): number {
  return Math.min(high, Math.max(low, value))
}

export function errorMessage(error: unknown): string {
  return error instanceof Error ? error.message : String(error)
}

export function normalizeNewlines(text: string): string {
  return text.replace(/\r\n?/g, '\n')
}

function pad2(value: number): string {
  return String(value).padStart(2, '0')
}

function sameDay(left: Date, right: Date): boolean {
  return left.getFullYear() === right.getFullYear()
    && left.getMonth() === right.getMonth()
    && left.getDate() === right.getDate()
}

export function formatReminder(reminderAt: string, fired: boolean): string {
  if (fired) return '已到'
  if (!reminderAt) return ''
  const date = new Date(reminderAt)
  if (Number.isNaN(date.getTime())) return ''
  const now = new Date()
  const time = `${pad2(date.getHours())}:${pad2(date.getMinutes())}`
  if (sameDay(date, now)) return `今天 ${time}`
  const tomorrow = new Date(now.getFullYear(), now.getMonth(), now.getDate() + 1)
  if (sameDay(date, tomorrow)) return `明天 ${time}`
  return `${date.getFullYear()}/${pad2(date.getMonth() + 1)}/${pad2(date.getDate())} ${time}`
}

export function toLocalDateTimeInput(date: Date): string {
  return new Date(date.getTime() - date.getTimezoneOffset() * 60_000).toISOString().slice(0, 16)
}

export function copyText(text: string): void {
  const textarea = document.createElement('textarea')
  textarea.value = text
  textarea.setAttribute('readonly', '')
  textarea.style.position = 'fixed'
  textarea.style.opacity = '0'
  textarea.style.pointerEvents = 'none'
  document.body.appendChild(textarea)
  textarea.select()
  document.execCommand('copy')
  textarea.remove()
}

export function fontFamilyValue(family: string): string | undefined {
  const trimmed = family.trim()
  if (!trimmed) return undefined
  return `"${trimmed.replace(/["\\]/g, '\\$&')}", var(--font-ui)`
}

export function editorContentWidth(editor: Editor | null): number {
  if (!editor) return 440
  const dom = editor.view.dom as HTMLElement
  const style = window.getComputedStyle(dom)
  const padding = (Number.parseFloat(style.paddingLeft) || 0) + (Number.parseFloat(style.paddingRight) || 0)
  const width = dom.clientWidth - padding
  if (!Number.isFinite(width) || width <= 0) return 440
  return Math.min(440, Math.max(80, width))
}

export function selectionMatches(editor: Editor, selection: { from: number; to: number; text: string }): boolean {
  const { from, to, text } = selection
  if (from < 0 || to > editor.state.doc.content.size || from > to) return false
  try {
    return normalizeNewlines(editor.state.doc.textBetween(from, to, '\n')) === text
  } catch {
    return false
  }
}

export function useOutsideDismiss(
  ref: RefObject<HTMLElement | null>,
  active: boolean,
  onDismiss: () => void,
  ignoreSelector = '',
): void {
  useEffect(() => {
    if (!active) return
    const handle = (event: PointerEvent) => {
      const target = event.target as Element | null
      if (!target) return
      if (ref.current?.contains(target)) return
      if (ignoreSelector && target.closest(ignoreSelector)) return
      onDismiss()
    }
    document.addEventListener('pointerdown', handle, true)
    return () => document.removeEventListener('pointerdown', handle, true)
  }, [ref, active, onDismiss, ignoreSelector])
}