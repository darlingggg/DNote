import { invoke } from '@tauri-apps/api/core'
import type { JSONContent } from '@tiptap/core'
import type { CSSProperties } from 'react'

export type Color = 'yellow' | 'mint' | 'blue' | 'pink'
export type TaskProgress = { done: number; total: number; nextTask: string | null }
export const completionStamps = { done: '搞定', submitted: '已交差', finished: '今天到此为止' } as const
export type CompletionStamp = keyof typeof completionStamps
export type Note = {
  id: string
  color: Color
  customColor: string | null
  doc: JSONContent
  title: string
  preview: string
  pinned: boolean
  opacity: number
  fontFamily: string | null
  hidden: boolean
  archivedAt: number | null
  reminderAt: number | null
  reminderFired: boolean
  edge: 'left' | 'right' | 'top' | null
}

export type Preferences = {
  fontFamily: string | null
  shortcuts: string[]
  dockAtEdges: boolean
  followDesktop: boolean
  completionStamp: CompletionStamp
}

export type Overview = { active: number; archived: Note[]; preferences: Preferences; dataPath: string; unavailableShortcuts: number[] }
export type Change =
  | { kind: 'color'; value: Color }
  | { kind: 'customColor'; value: string }
  | { kind: 'pinned'; value: boolean }
  | { kind: 'opacity'; value: number }
  | { kind: 'fontFamily'; value: string | null }
  | { kind: 'reminder'; value: number | null }

export const colors: Record<Color, string> = {
  yellow: '黄色', mint: '薄荷绿', blue: '蓝色', pink: '粉色',
}

export function customColorStyle(color: string | null) {
  if (!color || !/^#[\da-f]{6}$/i.test(color)) return
  const [red, green, blue] = color.slice(1).match(/../g)!.map(channel => {
    const value = Number.parseInt(channel, 16) / 255
    return value <= .04045 ? value / 12.92 : ((value + .055) / 1.055) ** 2.4
  })
  const dark = .2126 * red + .7152 * green + .0722 * blue < .18
  return { '--paper': color, '--ink': dark ? '#ffffff' : '#202126', '--dock-color': color } as CSSProperties
}

export function hasNoteContent(doc: JSONContent): boolean {
  return !!doc.text?.trim() || doc.type === 'image' || doc.type === 'horizontalRule' || doc.type === 'table'
    || (doc.type === 'taskItem' && doc.attrs?.checked === true)
    || (doc.content?.some(hasNoteContent) ?? false)
}

export const appAction = (action: string) => invoke<void>('app_action', { action })
export const noteAction = (id: string, action: 'hide' | 'archive' | 'restore' | 'delete') =>
  invoke<void>('note_action', { id, action })
export const openLink = (url: string) => invoke<void>('open_link', { url })
export const errorText = (error: unknown) => error instanceof Error ? error.message : String(error)
export const formatDate = (value: number) =>
  new Intl.DateTimeFormat('zh-CN', { month: 'numeric', day: 'numeric', hour: '2-digit', minute: '2-digit' }).format(value)
