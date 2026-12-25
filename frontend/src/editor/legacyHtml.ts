import type { AttachmentDto } from '../bridge/types'
import { isSafeMediaUrl, safeExternalUrl } from './links'

const DANGEROUS_TAGS = 'script,style,iframe,object,embed,link,meta,form,base'
const CODE_FONT = /noto sans mono|consolas|cascadia mono/i
const LEGACY_TODO_GUTTER = 12
const LEGACY_TODO_STEP = 24
const CURRENT_TODO_STEP = 30
const MAX_TODO_LEVEL = 6

type TodoItem = { level: number; checked: boolean; html: string; children: TodoItem[] }

function decode(value: string): string {
  try {
    return decodeURIComponent(value)
  } catch {
    return value
  }
}

function rewriteImage(img: Element, noteId: string, attachments: AttachmentDto[]): void {
  const src = img.getAttribute('src') ?? ''
  if (isSafeMediaUrl(src)) return
  if (!/^file:/i.test(src)) {
    img.remove()
    return
  }
  const rawPath = decode(src.replace(/^file:\/\//i, '')).replace(/\\/g, '/')
  const filename = rawPath.split('/').pop() ?? ''
  const match = attachments.find(attachment => {
    if (attachment.path.replace(/\\/g, '/') === rawPath) return true
    return decode(attachment.filename) === decode(filename) && attachment.filename !== ''
  })
  if (match && isSafeMediaUrl(match.url)) {
    img.setAttribute('src', match.url)
    return
  }
  if (!filename) {
    img.remove()
    return
  }
  img.setAttribute('src', `dnote://media/${noteId}/${encodeURIComponent(filename)}`)
}

function colorAlpha(value: string): number {
  const trimmed = value.trim()
  if (!trimmed || trimmed === 'transparent') return 0
  const rgba = trimmed.match(/^rgba?\(([^)]+)\)$/i)
  if (rgba) {
    const parts = rgba[1].split(/[,/]/).map(part => part.trim())
    if (parts.length >= 4) {
      const raw = parts[3]
      const alpha = raw.endsWith('%') ? Number.parseFloat(raw) / 100 : Number.parseFloat(raw)
      return Number.isFinite(alpha) ? alpha : 1
    }
    return 1
  }
  if (/^#[0-9a-f]{4}$/i.test(trimmed)) return Number.parseInt(trimmed[4], 16) / 255
  if (/^#[0-9a-f]{8}$/i.test(trimmed)) return Number.parseInt(trimmed.slice(7), 16) / 255
  return 1
}

function transformSpans(root: Element): void {
  for (const span of Array.from(root.querySelectorAll('span'))) {
    if (span.closest('pre')) continue
    const doc = span.ownerDocument
    const style = span.style
    const background = style.backgroundColor
    const alpha = background ? colorAlpha(background) : 0
    const isCode = CODE_FONT.test(style.fontFamily) || (alpha > 0 && alpha <= 0.13)
    if (isCode) {
      const code = doc.createElement('code')
      while (span.firstChild) code.appendChild(span.firstChild)
      span.replaceWith(code)
      continue
    }
    if (background && alpha > 0.13) {
      const parent = span.parentNode
      if (!parent) continue
      const mark = doc.createElement('mark')
      mark.setAttribute('data-color', background)
      mark.setAttribute('style', `background-color: ${background}; color: inherit`)
      style.removeProperty('background-color')
      parent.replaceChild(mark, span)
      mark.appendChild(span)
    }
  }
}

function transformCodeBlocks(root: Element): void {
  for (const paragraph of Array.from(root.querySelectorAll('p'))) {
    if (paragraph.closest('td,th,li,blockquote,pre')) continue
    const background = paragraph.style.backgroundColor
    if (!background || colorAlpha(background) <= 0) continue
    const doc = paragraph.ownerDocument
    const pre = doc.createElement('pre')
    const code = doc.createElement('code')
    code.textContent = (paragraph.textContent ?? '').replace(/\u00a0/g, ' ')
    pre.appendChild(code)
    paragraph.replaceWith(pre)
  }
}

function todoLevel(element: HTMLElement): number {
  const margin = Number.parseFloat(element.style.marginLeft)
  if (!Number.isFinite(margin) || margin <= LEGACY_TODO_GUTTER) return 0
  const delta = margin - LEGACY_TODO_GUTTER
  let level: number
  if (delta % LEGACY_TODO_STEP === 0) level = delta / LEGACY_TODO_STEP
  else if (delta % CURRENT_TODO_STEP === 0) level = delta / CURRENT_TODO_STEP
  else level = Math.round(delta / LEGACY_TODO_STEP)
  return Math.min(MAX_TODO_LEVEL, Math.max(0, level))
}

function stripTodoGlyph(element: HTMLElement): void {
  const doc = element.ownerDocument
  const walker = doc.createTreeWalker(element, NodeFilter.SHOW_TEXT)
  const textNodes: Text[] = []
  for (let node = walker.nextNode(); node; node = walker.nextNode()) textNodes.push(node as Text)
  let phase: 0 | 1 | 2 = 0
  for (const textNode of textNodes) {
    if (phase === 2) break
    let data = textNode.data
    if (phase === 0) {
      if (!data) continue
      if (/^\s*$/.test(data)) {
        textNode.data = ''
        continue
      }
      const marker = data.search(/[☐☑]/)
      if (marker < 0) break
      data = data.slice(marker + 1)
      phase = 1
    }
    if (phase === 1) {
      if (!data) continue
      data = data.replace(/^ /, '')
      phase = 2
    }
    textNode.data = data
  }
  element.querySelectorAll('span').forEach(span => {
    if (!span.textContent && !span.querySelector('img')) span.remove()
  })
}

function parseTodoItem(element: Element): TodoItem | null {
  if (element.tagName !== 'P' && element.tagName !== 'DIV') return null
  const text = (element.textContent ?? '').replace(/\u00a0/g, ' ')
  if (!/^\s*[☐☑]/.test(text)) return null
  const clone = element.cloneNode(true) as HTMLElement
  stripTodoGlyph(clone)
  return {
    level: todoLevel(element as HTMLElement),
    checked: /^\s*☑/.test(text),
    html: clone.innerHTML,
    children: [],
  }
}

function renderTodoList(items: TodoItem[]): string {
  const body = items.map(item =>
    `<li data-type="taskItem" data-checked="${item.checked}"><p>${item.html}</p>${item.children.length ? renderTodoList(item.children) : ''}</li>`)
    .join('')
  return `<ul data-type="taskList">${body}</ul>`
}

function renderTodoForest(entries: TodoItem[]): string {
  const roots: TodoItem[] = []
  const stack: TodoItem[] = []
  for (const item of entries) {
    while (stack.length && stack[stack.length - 1].level >= item.level) stack.pop()
    const parent = stack[stack.length - 1]
    if (parent) parent.children.push(item)
    else roots.push(item)
    stack.push(item)
  }
  return renderTodoList(roots)
}

/**
 * Converts legacy Qt rich-text HTML (contentHtml without contentJson) into HTML
 * TipTap can parse: rewrites managed images, removes dangerous markup and turns
 * legacy checkbox paragraphs into nested task lists.
 */
export function legacyHtmlToTiptap(html: string, noteId: string, attachments: AttachmentDto[]): string {
  if (!html.trim()) return '<p></p>'
  const parsed = new DOMParser().parseFromString(html, 'text/html')
  const body = parsed.body

  body.querySelectorAll(DANGEROUS_TAGS).forEach(element => element.remove())
  body.querySelectorAll('*').forEach(element => {
    for (const attribute of Array.from(element.attributes)) {
      if (/^on/i.test(attribute.name)) element.removeAttribute(attribute.name)
    }
    if (element.hasAttribute('href')) {
      const href = safeExternalUrl(element.getAttribute('href') ?? '')
      if (href) element.setAttribute('href', href)
      else element.removeAttribute('href')
    }
  })
  for (const img of Array.from(body.querySelectorAll('img'))) rewriteImage(img, noteId, attachments)
  transformSpans(body)
  transformCodeBlocks(body)

  const output: string[] = []
  let todos: TodoItem[] = []
  const flushTodos = () => {
    if (!todos.length) return
    output.push(renderTodoForest(todos))
    todos = []
  }
  for (const element of Array.from(body.children)) {
    const todo = parseTodoItem(element)
    if (todo) {
      todos.push(todo)
      continue
    }
    flushTodos()
    output.push(element.outerHTML)
  }
  flushTodos()
  return output.join('') || '<p></p>'
}
