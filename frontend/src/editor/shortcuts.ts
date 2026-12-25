export type Shortcut = {
  alt: boolean
  ctrl: boolean
  shift: boolean
  meta: boolean
  key: string
}

const MODIFIERS = new Set(['alt', 'ctrl', 'control', 'shift', 'meta', 'super', 'win'])

/** Parses Qt PortableText shortcuts such as "Alt+4" or "Ctrl+Shift+K". */
export function parseShortcut(sequence: string): Shortcut | null {
  const parts = sequence.split('+').map(part => part.trim()).filter(Boolean)
  if (parts.length < 2) return null
  const key = parts.pop()!
  const shortcut: Shortcut = { alt: false, ctrl: false, shift: false, meta: false, key: normalizeKey(key) }
  for (const part of parts) {
    const modifier = part.toLowerCase()
    if (!MODIFIERS.has(modifier)) return null
    if (modifier === 'alt') shortcut.alt = true
    else if (modifier === 'ctrl' || modifier === 'control') shortcut.ctrl = true
    else if (modifier === 'shift') shortcut.shift = true
    else shortcut.meta = true
  }
  return shortcut
}

function normalizeKey(key: string): string {
  if (key === ' ') return 'space'
  if (key.toLowerCase() === 'return') return 'enter'
  return key.toLowerCase()
}

export function matchesShortcut(
  event: Pick<KeyboardEvent, 'key' | 'altKey' | 'ctrlKey' | 'shiftKey' | 'metaKey'>,
  shortcut: Shortcut | null,
): boolean {
  if (!shortcut) return false
  if (normalizeKey(event.key) !== shortcut.key) return false
  return event.altKey === shortcut.alt
    && event.ctrlKey === shortcut.ctrl
    && event.shiftKey === shortcut.shift
    && event.metaKey === shortcut.meta
}
