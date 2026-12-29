import type { Node as DocNode, Fragment } from '@tiptap/pm/model'
import type { EditorView } from '@tiptap/pm/view'
import type { Editor } from '@tiptap/core'
import { AllSelection } from '@tiptap/pm/state'
import { host } from '../bridge/host'
import { localImage } from './markdown'

// Only text blocks introduce lines. Nested list and quote wrappers add none.
export function plainText(content: Fragment): string {
  function text(node: DocNode): string {
    if (node.isText) return node.text!
    switch (node.type.name) {
      case 'hardBreak': return '\n'
      case 'horizontalRule': return '---'
      case 'image': return node.attrs.alt || '图片'
      case 'tableRow': return children(node.content, '\t')
      default: return children(node.content, node.isTextblock ? '' : '\n')
    }
  }
  function children(fragment: Fragment, separator: string) {
    const parts: string[] = []
    fragment.forEach(child => parts.push(text(child)))
    return parts.join(separator)
  }
  return children(content, '\n')
}

interface ImageData { file: string; data: string }
const images = new Map<string, ImageData>()

export function managedImage(src: string) {
  return images.has(src)
}

function picture(image: ImageData) {
  const bytes = Uint8Array.from(atob(image.data.split(',')[1]), ch => ch.charCodeAt(0))
  const src = URL.createObjectURL(new Blob([bytes], { type: image.data.slice(5, image.data.indexOf(';')) }))
  images.set(src, image)
  return src
}

export function clipboard(view: EditorView, event: ClipboardEvent) {
  const { selection } = view.state
  if (selection.empty || !event.clipboardData) return false
  const slice = selection.content()
  const { dom } = view.serializeForClipboard(slice)
  for (const block of dom.querySelectorAll<HTMLElement>('p,h1,h2,h3,h4,h5,h6,pre,blockquote,ul,ol')) {
    block.style.margin = '0'
  }
  for (const img of dom.querySelectorAll('img')) {
    const image = images.get(img.src)
    if (image) img.src = image.data
  }
  event.clipboardData.setData('text/plain', plainText(slice.content))
  event.clipboardData.setData('text/html', dom.innerHTML)
  event.preventDefault()
  if (event.type === 'cut' && view.editable) {
    const tr = view.state.tr
    // Browser Select All may leave the endpoints inside the first/last cell.
    const { doc } = view.state
    if (selection.from === selection.$from.depth && selection.to === doc.content.size - selection.$to.depth
      && selection.ranges.length === 1) tr.setSelection(new AllSelection(doc))
    view.dispatch(tr.deleteSelection().scrollIntoView().setMeta('uiEvent', 'cut'))
  }
  return true
}

export async function importPictures(html: string) {
  const template = document.createElement('template')
  template.innerHTML = html
  for (const img of template.content.querySelectorAll('img')) {
    if (localImage.test(img.src)) img.src = await saveImage(img.src)
  }
  return template.innerHTML
}

export async function saveImage(data: string) {
  if (data.length > 14 * 1024 * 1024) throw new Error('图片不能超过 10 MB')
  if (!localImage.test(data)) throw new Error('图片格式不支持')
  const { file } = await host.request<{ file: string }>('image', { data })
  return picture({ file, data })
}

export interface DocumentData {
  html: string
  images: ImageData[]
  folded: string[]
}

// Read Qt's previous rich text conventions without rewriting the saved HTML
// until the user actually edits the note.
export function openDocument({ html, images: files, folded }: DocumentData) {
  const template = document.createElement('template')
  template.innerHTML = html
  const root = template.content
  root.querySelectorAll('style,script,meta,link,object,iframe,svg').forEach(el => el.remove())
  for (const img of root.querySelectorAll('img')) {
    const file = files.find(item => new URL(item.file).href === img.src)
    if (file) img.src = picture(file)
    else if (!localImage.test(img.src)) {
      // Keep unresolved attachment references on disk even if the file is offline.
      const source = img.getAttribute('src') || ''
      img.src = picture({ file: source, data: 'data:image/png;base64,' })
    }
    if (img.parentElement?.tagName === 'P' && img.parentElement.childNodes.length === 1) img.parentElement.replaceWith(img)
  }
  const stack: HTMLUListElement[] = []
  for (const p of root.querySelectorAll('p')) {
    if (p.closest('li[data-type="taskItem"]')) continue
    const margin = parseFloat(p.style.marginLeft)
    const value = p.textContent ?? ''
    if (/^☐ |^☑ /.test(value)) {
      const depth = Math.min(stack.length, Math.max(0, Math.round(((margin || 12) - 12) / 30)))
      stack.length = Math.min(stack.length, depth + 1)
      if (!stack[depth]) {
        const list = document.createElement('ul')
        list.dataset.type = 'taskList'
        if (depth) stack[depth - 1].lastElementChild!.append(list)
        else p.before(list)
        stack.push(list)
      }
      const item = document.createElement('li')
      item.dataset.type = 'taskItem'
      item.dataset.checked = String(value.startsWith('☑'))
      const walker = document.createTreeWalker(p, NodeFilter.SHOW_TEXT)
      for (let left = 2, node = walker.nextNode(); left && node; node = walker.nextNode()) {
        const str = node.textContent!
        node.textContent = str.slice(left)
        left -= Math.min(left, str.length)
      }
      stack[depth].append(item)
      item.append(p)
      continue
    }
    stack.length = 0
    if (p.getAttribute('style')?.includes('-qt-paragraph-type:empty')
      || (p.childNodes.length === 1 && p.firstChild?.nodeName === 'BR')) p.replaceChildren()
    if (/^─{32}$/.test(value)) p.replaceWith(document.createElement('hr'))
    else if (p.style.backgroundColor) {
      const pre = document.createElement('pre')
      pre.textContent = value
      p.replaceWith(pre)
    } else if (margin === 10 || margin === 16) {
      const quote = document.createElement('blockquote')
      p.before(quote)
      quote.append(p)
    }
  }
  for (const span of root.querySelectorAll<HTMLSpanElement>('span[style]')) {
    if (span.style.backgroundColor) {
      const code = /^rgba\(.*?, 0\.0/.test(span.style.backgroundColor)
      const mark = document.createElement(code ? 'code' : 'mark')
      if (!code) mark.dataset.color = span.style.backgroundColor
      span.before(mark)
      mark.append(span)
    }
  }
  root.querySelectorAll('li[data-type="taskItem"]').forEach((li, i) => {
    li.querySelector(':scope > label')?.remove()
    if (folded.includes(String(i))) li.setAttribute('data-folded', 'true')
  })
  return template.innerHTML
}

export function snapshot(editor: Editor) {
  const html = editor.getHTML()
  const text = plainText(editor.state.doc.content)
  if (!/<img|data-type="taskList"/.test(html)) return { html, text, folded: [] }
  const template = document.createElement('template')
  template.innerHTML = html
  for (const img of template.content.querySelectorAll('img')) {
    const image = images.get(img.src)
    if (image) img.setAttribute('src', image.file)
  }
  const folded: string[] = []
  template.content.querySelectorAll('li[data-type="taskItem"]').forEach((li, i) => {
    if (li.getAttribute('data-folded') === 'true') folded.push(String(i))
  })
  // Keep single-paragraph tasks readable by the native Markdown exporter.
  // Complex items retain their full HTML instead of dropping additional blocks.
  for (const list of template.content.querySelectorAll('ul[data-type="taskList"]')) {
    if (list.closest('li')) continue
    const items = Array.from(list.querySelectorAll('li'))
    if (items.some(item => !item.matches('[data-type="taskItem"]')
      || item.querySelectorAll(':scope > div > p').length !== 1
      || item.querySelector(':scope > div > :not(p,ul)'))) continue
    const paragraphs = items.map(item => {
      let depth = 0
      for (let parent = item.parentElement; parent && parent !== list; parent = parent.parentElement) {
        if (parent.tagName === 'LI') depth++
      }
      const p = item.querySelector<HTMLParagraphElement>(':scope > div > p')!
      p.style.marginLeft = (12 + depth * 30) + 'px'
      p.dataset.checked = item.dataset.checked
      p.prepend(item.dataset.checked === 'true' ? '☑ ' : '☐ ')
      return p
    })
    list.replaceWith(...paragraphs)
  }
  return { html: template.innerHTML, text, folded }
}
