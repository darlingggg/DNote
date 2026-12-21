import MarkdownIt from 'markdown-it'
import mark from 'markdown-it-mark'
import sub from 'markdown-it-sub'
import sup from 'markdown-it-sup'
import type { Editor } from '@tiptap/core'
import { DOMParser as SchemaParser, Fragment, Slice } from '@tiptap/pm/model'
import type { ResolvedPos, Schema } from '@tiptap/pm/model'
import type { EditorView } from '@tiptap/pm/view'
import { invoke } from '@tauri-apps/api/core'

const markdown = new MarkdownIt({ html: false }).use(mark).use(sub).use(sup)
export const remoteImage = /^https:\/\//i
export const localImage = /^http:\/\/attachment\.localhost\/[a-f0-9-]+\/[a-f0-9-]+\.(?:png|jpg|webp|gif)$/

const renderImage = markdown.renderer.rules.image!
markdown.renderer.rules.image = (tokens, index, options, env, self) => {
  const image = tokens[index]
  if (remoteImage.test(String(image.attrGet('src') || ''))) {
    return renderImage(tokens, index, options, env, self)
  }
  return markdown.utils.escapeHtml(`![${image.content}](${image.attrGet('src') || ''})`)
}

function convertTaskLists(fragment: DocumentFragment) {
  for (const list of fragment.querySelectorAll('ul')) {
    let group: HTMLUListElement | undefined
    for (const item of Array.from(list.children)) {
      const first = item.querySelector(':scope > p:first-child')?.firstChild ?? item.firstChild
      const marker = first?.nodeType === Node.TEXT_NODE && first.textContent?.match(/^\[([ xX])\](?:[ \t]+|$)/)
      if (marker && first) {
        first.textContent = first.textContent!.slice(marker[0].length)
        item.setAttribute('data-type', 'taskItem')
        item.setAttribute('data-checked', String(marker[1] !== ' '))
      }
      const task = Boolean(marker)
      if (!group || group.hasAttribute('data-type') !== task) {
        group = document.createElement('ul')
        if (task) group.dataset.type = 'taskList'
        list.before(group)
      }
      group.append(item)
    }
    list.remove()
  }
}

export function clipboardTextParser(text: string, context: ResolvedPos, plain: boolean) {
  const { schema } = context.parent.type
  if (!plain) {
    const doc = parseMarkdownDocument(text, schema, context)
    if (doc) {
      const openStart = doc.firstChild?.type === schema.nodes.paragraph ? 1 : 0
      const openEnd = doc.lastChild?.type === schema.nodes.paragraph ? 1 : 0
      return new Slice(doc.content, openStart, openEnd)
    }
  }
  const marks = context.marks()
  const paragraphs = text.split(/\r\n?|\n/).map(line => schema.nodes.paragraph.create(null, line ? schema.text(line, marks) : null))
  return new Slice(Fragment.fromArray(paragraphs), 1, 1)
}

export function parseMarkdownDocument(text: string, schema: Schema, context?: ResolvedPos) {
  const tokens = markdown.parse(text, {})
  const formatted = tokens.some(token => {
    if (token.type === 'inline') return token.children?.some(child => child.type !== 'text' && child.type !== 'softbreak')
    return token.type !== 'paragraph_open' && token.type !== 'paragraph_close'
  })
  if (!formatted) return null

  const template = document.createElement('template')
  template.innerHTML = markdown.renderer.render(tokens, markdown.options, {})
  const content = template.content
  convertTaskLists(content)
  for (const code of content.querySelectorAll('pre > code')) {
    code.textContent = code.textContent?.replace(/\n$/, '') ?? ''
  }
  return SchemaParser.fromSchema(schema).parse(content, { context })
}

export function copyMarkdown(editor: Editor) {
  const { doc, selection } = editor.state
  const content = selection.empty ? doc.content : selection.content().content
  const source = editor.markdown!.serialize({ type: 'doc', content: content.toJSON() ?? [] })
  return navigator.clipboard.writeText(source)
}

export function copyWithAttachments(view: EditorView, event: ClipboardEvent, report: (error: unknown) => void) {
  const { selection } = view.state
  if (selection.empty || !navigator.clipboard?.write || !globalThis.ClipboardItem) return false
  const { dom, text } = view.serializeForClipboard(selection.content())
  const attachments = Array.from(dom.querySelectorAll<HTMLImageElement>('img[src]')).filter(image => localImage.test(image.getAttribute('src') || ''))
  if (attachments.length === 0) return false

  const html = Promise.all(attachments.map(async image => {
    const src = image.getAttribute('src')!
    const path = new URL(src).pathname
    image.dataset.dnoteSrc = src
    image.src = await invoke<string>('clipboard_image', { path })
  })).then(() => new Blob([dom.innerHTML], { type: 'text/html' }))
  event.preventDefault()
  void navigator.clipboard.write([new ClipboardItem({
    'text/html': html,
    'text/plain': new Blob([text || attachments.map(image => image.alt || '图片').join('\n')], { type: 'text/plain' }),
  })]).catch(report)
  return true
}
