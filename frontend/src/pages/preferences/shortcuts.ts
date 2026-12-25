export const DEFAULT_SHORTCUTS = {
  new: 'Alt+1',
  showAll: 'Alt+2',
  hideAll: 'Alt+3',
  recall: 'Ctrl+I',
  aiTranslate: 'Alt+4',
  aiExplain: 'Alt+5',
} as const

/** Keys reserved by the note editor; mirrored from the old Qt preferences window. */
export const RESERVED_LOCAL_SHORTCUTS = new Set([
  'Ctrl+C', 'Ctrl+V', 'Ctrl+X', 'Ctrl+Z', 'Ctrl+Y', 'Ctrl+A', 'Ctrl+B', 'Ctrl+U',
  'Ctrl+K', 'Ctrl+F', 'Ctrl+E', 'Ctrl+S', 'Ctrl+/', 'Ctrl+Return', 'Ctrl+Enter',
  'Ctrl+Shift+7', 'Ctrl+Shift+8', 'Ctrl+Shift+9', 'Ctrl+Shift+Z',
  'Ctrl+Backspace', 'Ctrl+Del', 'Ctrl+Left', 'Ctrl+Right', 'Ctrl+Up', 'Ctrl+Down',
  'Ctrl+Home', 'Ctrl+End', 'Ctrl+Ins', 'Shift+Ins', 'Shift+Del',
  'Ctrl+Shift+Left', 'Ctrl+Shift+Right', 'Ctrl+Shift+Up', 'Ctrl+Shift+Down',
  'Ctrl+Shift+Home', 'Ctrl+Shift+End', 'Esc',
])

const MODIFIER_KEYS = new Set(['Shift', 'Control', 'Alt', 'Meta', 'AltGraph', 'CapsLock', 'Fn', 'FnLock'])

const KEY_NAMES: Record<string, string> = {
  Enter: 'Return',
  Escape: 'Esc',
  Backspace: 'Backspace',
  Delete: 'Del',
  Tab: 'Tab',
  ' ': 'Space',
  ArrowUp: 'Up',
  ArrowDown: 'Down',
  ArrowLeft: 'Left',
  ArrowRight: 'Right',
  Home: 'Home',
  End: 'End',
  PageUp: 'PgUp',
  PageDown: 'PgDown',
  Insert: 'Ins',
  '+': '+',
  '-': '-',
  ',': ',',
  '.': '.',
  '/': '/',
  ';': ';',
  '=': '=',
  '[': '[',
  ']': ']',
  '\\': '\\',
  '`': '`',
  "'": "'",
}

export function isModifierKey(key: string): boolean {
  return MODIFIER_KEYS.has(key)
}

export function keyToPortable(key: string): string | null {
  if (/^F([1-9]|1[0-2])$/.test(key)) return key
  if (/^[a-zA-Z0-9]$/.test(key)) return key.toUpperCase()
  return KEY_NAMES[key] ?? null
}

type KeyEventLike = {
  key: string
  metaKey: boolean
  ctrlKey: boolean
  altKey: boolean
  shiftKey: boolean
}

/** Formats a keydown as Qt QKeySequence::PortableText (Meta+Ctrl+Alt+Shift+Key). */
export function formatShortcutEvent(event: KeyEventLike): string | null {
  if (isModifierKey(event.key)) return null
  const key = keyToPortable(event.key)
  if (!key) return null
  const parts: string[] = []
  if (event.metaKey) parts.push('Meta')
  if (event.ctrlKey) parts.push('Ctrl')
  if (event.altKey) parts.push('Alt')
  if (event.shiftKey) parts.push('Shift')
  parts.push(key)
  return parts.join('+')
}

function splitSequence(sequence: string): { modifiers: string[]; key: string } {
  const modifiers: string[] = []
  let rest = sequence
  while (true) {
    const match = rest.match(/^(Meta|Ctrl|Alt|Shift)\+/)
    if (!match) break
    modifiers.push(match[1])
    rest = rest.slice(match[0].length)
  }
  return { modifiers, key: rest }
}

function hasRequiredShortcutModifier(sequence: string): boolean {
  const { modifiers, key } = splitSequence(sequence)
  return modifiers.some(name => name === 'Ctrl' || name === 'Alt' || name === 'Meta')
    || /^F([1-9]|1[0-2])$/.test(key)
}

/**
 * Validates one shortcut candidate. Empty clears the shortcut; non-empty needs
 * Ctrl/Alt/Meta or F1–F12 and must not collide with another action or editor key.
 */
export function shortcutError(sequence: string, others: string[]): string | null {
  const candidate = sequence.trim()
  if (!candidate) return null
  if (!hasRequiredShortcutModifier(candidate)) {
    return '快捷键至少需要 Ctrl/Alt/Meta 修饰键，或使用 F1–F12'
  }
  if (RESERVED_LOCAL_SHORTCUTS.has(candidate) || others.includes(candidate)) {
    return '该快捷键已被其他功能占用'
  }
  return null
}
