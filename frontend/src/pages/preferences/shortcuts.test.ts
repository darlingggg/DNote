import { describe, expect, it } from 'vitest'
import { formatShortcutEvent, isModifierKey, shortcutError } from './shortcuts'

function key(key: string, modifiers: Partial<Pick<KeyboardEvent, 'ctrlKey' | 'altKey' | 'shiftKey' | 'metaKey'>> = {}) {
  return formatShortcutEvent({
    key,
    ctrlKey: false,
    altKey: false,
    shiftKey: false,
    metaKey: false,
    ...modifiers,
  })
}

describe('preference shortcut helpers', () => {
  it('formats keys in Qt PortableText modifier order', () => {
    expect(key('k', { ctrlKey: true, shiftKey: true })).toBe('Ctrl+Shift+K')
    expect(key('4', { altKey: true })).toBe('Alt+4')
    expect(key('x', { metaKey: true, ctrlKey: true, altKey: true, shiftKey: true })).toBe('Meta+Ctrl+Alt+Shift+X')
  })

  it('maps named keys to Qt names and ignores modifiers', () => {
    expect(key('Enter')).toBe('Return')
    expect(key('Escape')).toBe('Esc')
    expect(key('Delete', { altKey: true })).toBe('Alt+Del')
    expect(key('ArrowUp', { altKey: true })).toBe('Alt+Up')
    expect(key('PageUp', { altKey: true })).toBe('Alt+PgUp')
    expect(key(' ', { altKey: true })).toBe('Alt+Space')
    expect(key('+', { altKey: true })).toBe('Alt++')
    expect(key('F5')).toBe('F5')
    expect(key('Control', { ctrlKey: true })).toBeNull()
    expect(key('Shift')).toBeNull()
    expect(isModifierKey('Alt')).toBe(true)
    expect(isModifierKey('A')).toBe(false)
  })

  it('requires Ctrl/Alt/Meta or F1–F12 unless cleared', () => {
    expect(shortcutError('', ['Alt+1'])).toBeNull()
    expect(shortcutError('Shift+K', [])).toContain('Ctrl/Alt/Meta')
    expect(shortcutError('Alt+1', ['Alt+1'])).toBe('该快捷键已被其他功能占用')
    expect(shortcutError('Ctrl+Shift+7', [])).toBe('该快捷键已被其他功能占用')
    expect(shortcutError('F5', ['Alt+1'])).toBeNull()
    expect(shortcutError('Ctrl+Alt+5', ['Ctrl+Alt+5'])).toBe('该快捷键已被其他功能占用')
  })
})
