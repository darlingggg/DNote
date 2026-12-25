import type { Node as PMNode } from '@tiptap/pm/model'

export type FindMatch = { from: number; to: number }

/** Finds case-insensitive occurrences of query inside text blocks with document positions. */
export function findMatches(doc: PMNode, query: string): FindMatch[] {
  if (!query) return []
  const chars: { ch: string; pos: number }[] = []
  doc.descendants((node, pos) => {
    if (node.isTextblock) {
      if (chars.length) chars.push({ ch: '\u0000', pos: -1 })
      return true
    }
    if (node.type.name === 'hardBreak') {
      chars.push({ ch: '\u0000', pos: -1 })
      return false
    }
    if (node.isText && node.text) {
      for (let index = 0; index < node.text.length; index += 1) {
        chars.push({ ch: node.text[index], pos: pos + index })
      }
      return false
    }
    return true
  })
  const haystack = chars.map(item => item.ch).join('')
  const pattern = new RegExp(query.replace(/[.*+?^${}()|[\]\\]/g, '\\$&'), 'gi')
  const matches: FindMatch[] = []
  for (const match of haystack.matchAll(pattern)) {
    if (!match[0] || match.index === undefined) continue
    const start = chars[match.index]
    const end = chars[match.index + match[0].length - 1]
    if (!start || !end || start.pos < 0 || end.pos < 0) continue
    matches.push({ from: start.pos, to: end.pos + 1 })
  }
  return matches
}
