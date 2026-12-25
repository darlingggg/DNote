import type { NoteDto } from '../../bridge/types'

export type FolderNode = {
  name: string
  path: string
  count: number
  children: FolderNode[]
}

export type LibrarySummary = {
  total: number
  unclassified: number
  folders: FolderNode[]
}

export type LibrarySelection =
  | { kind: 'all' }
  | { kind: 'unclassified' }
  | { kind: 'folder'; path: string }

type MutableFolder = {
  name: string
  path: string
  direct: number
  children: Map<string, MutableFolder>
}

/** Mirrors normalizeNoteLocation() in src/model/Note.cpp. */
export function normalizeLocation(raw: string): string {
  const text = raw.replace(/\\/g, '/').trim()
  if (!text) return ''
  const parts: string[] = []
  for (const segment of text.split('/')) {
    const part = segment.replace(/[\u0000-\u001f\u007f]/g, '').trim()
    if (!part || part === '.') continue
    if (part === '..') return ''
    parts.push(part)
  }
  let normalized = parts.join('/')
  if (normalized.length > 1024) {
    while (normalized.length > 1024 && normalized.includes('/')) {
      normalized = normalized.slice(0, normalized.lastIndexOf('/'))
    }
    if (normalized.length > 1024) normalized = normalized.slice(0, 1024)
  }
  return normalized
}

/** Mirrors Note::displayTitle(). */
export function displayTitle(plainText: string): string {
  for (const line of plainText.split('\n')) {
    const trimmed = line.trim()
    if (!trimmed) continue
    return trimmed.length > 80 ? `${trimmed.slice(0, 80)}…` : trimmed
  }
  return '空白便签'
}

/** Formats an ISO timestamp as the old library window's yyyy/M/d HH:mm. */
export function formatNoteTime(iso: string): string {
  if (!iso) return ''
  const date = new Date(iso)
  if (Number.isNaN(date.getTime())) return ''
  const pad = (value: number) => String(value).padStart(2, '0')
  return `${date.getFullYear()}/${date.getMonth() + 1}/${date.getDate()} ${pad(date.getHours())}:${pad(date.getMinutes())}`
}

export function noteTimeText(note: NoteDto): string {
  return formatNoteTime(note.updatedAt) || formatNoteTime(note.createdAt)
}

function mutableFolder(parent: MutableFolder, name: string, path: string): MutableFolder {
  let child = parent.children.get(name)
  if (!child) {
    child = { name, path, direct: 0, children: new Map() }
    parent.children.set(name, child)
  }
  return child
}

function finalizeFolders(parent: MutableFolder): FolderNode[] {
  const nodes = [...parent.children.values()]
    .sort((left, right) => left.name.localeCompare(right.name, 'zh-CN'))
    .map(child => {
      const children = finalizeFolders(child)
      const count = child.direct + children.reduce((sum, node) => sum + node.count, 0)
      return { name: child.name, path: child.path, count, children }
    })
  return nodes
}

/** Builds the folder tree and per-folder counts including descendant notes. */
export function buildFolderTree(notes: NoteDto[]): LibrarySummary {
  const root: MutableFolder = { name: '', path: '', direct: 0, children: new Map() }
  let unclassified = 0
  for (const note of notes) {
    const location = normalizeLocation(note.location)
    if (!location) {
      unclassified += 1
      continue
    }
    let node = root
    let path = ''
    for (const part of location.split('/')) {
      path = path ? `${path}/${part}` : part
      node = mutableFolder(node, part, path)
    }
    node.direct += 1
  }
  return { total: notes.length, unclassified, folders: finalizeFolders(root) }
}

export function hasFolder(folders: FolderNode[], path: string): boolean {
  for (const folder of folders) {
    if (folder.path === path || hasFolder(folder.children, path)) return true
  }
  return false
}

export function selectionKey(selection: LibrarySelection): string {
  return selection.kind === 'folder' ? `folder:${selection.path}` : selection.kind
}

/** Filters to a selection and sorts visible rows by title like the old window. */
export function filterNotes(notes: NoteDto[], selection: LibrarySelection): NoteDto[] {
  const prefix = selection.kind === 'folder' ? `${selection.path}/` : ''
  const visible = notes.filter(note => {
    const location = normalizeLocation(note.location)
    if (selection.kind === 'all') return true
    if (selection.kind === 'unclassified') return location === ''
    return location === selection.path || location.startsWith(prefix)
  })
  return visible.sort((left, right) => {
    const compared = displayTitle(left.plainText).localeCompare(displayTitle(right.plainText), 'zh-CN')
    if (compared !== 0) return compared
    return left.id < right.id ? -1 : left.id > right.id ? 1 : 0
  })
}
