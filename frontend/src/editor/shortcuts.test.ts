import { describe, expect, it } from 'vitest'
import { matchesShortcut, parseShortcut } from './shortcuts'

describe('shortcut parsing', () => {
  it('parses Qt PortableText combos', () => {
    expect(parseShortcut('Alt+4')).toEqual({ alt: true, ctrl: false, shift: false, meta: false, key: '4' })
    expect(parseShortcut('Ctrl+Shift+K')).toEqual({ alt: false, ctrl: true, shift: true, meta: false, key: 'k' })
    expect(parseShortcut('Meta+Alt+Enter')).toMatchObject({ meta: true, alt: true, key: 'enter' })
    expect(parseShortcut('')).toBeNull()
    expect(parseShortcut('Alt+Unknown+4')).toBeNull()
  })

  it('matches modifiers and key case-insensitively', () => {
    const alt4 = parseShortcut('Alt+4')!
    expect(matchesShortcut({ key: '4', altKey: true, ctrlKey: false, shiftKey: false, metaKey: false }, alt4)).toBe(true)
    expect(matchesShortcut({ key: '4', altKey: false, ctrlKey: false, shiftKey: false, metaKey: false }, alt4)).toBe(false)

    const ctrlShiftK = parseShortcut('Ctrl+Shift+K')!
    expect(matchesShortcut({ key: 'K', altKey: false, ctrlKey: true, shiftKey: true, metaKey: false }, ctrlShiftK)).toBe(true)
    expect(matchesShortcut({ key: 'k', altKey: false, ctrlKey: true, shiftKey: false, metaKey: false }, ctrlShiftK)).toBe(false)
    expect(matchesShortcut({ key: 'K', altKey: false, ctrlKey: true, shiftKey: true, metaKey: false }, null)).toBe(false)
  })
})