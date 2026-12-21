import { getSchema } from '@tiptap/core'
import { DOMParser as DocumentParser } from '@tiptap/pm/model'
import { invoke } from '@tauri-apps/api/core'
import { hasNoteContent } from './api'
import { extensions, linkHref, stripPastedMarkup } from './editor'
import { parseMarkdownDocument } from './markdown'

export async function createClipboardNote({ text, html }: { text: string; html: string }) {
  const schema = getSchema(extensions(() => {}, () => {}))
  const template = document.createElement('template')
  template.innerHTML = stripPastedMarkup(html)
  const rich = DocumentParser.fromSchema(schema).parse(template.content)
  const links = template.content.querySelectorAll('a[href]')
  const anchor = links.length === 1 ? links[0] : undefined
  const label = anchor?.textContent?.trim()
  const source = text.trim()
  const address = /^https?:\/\/\S+$/i.test(source) ? source
    : label && label === (source || template.content.textContent?.trim()) ? anchor?.getAttribute('href') : null
  const href = address && /^https?:\/\//i.test(address) ? linkHref(address) : null
  if (href && (!anchor || rich.childCount === 1)) {
    const pageLabel = anchor?.getAttribute('title')?.trim() || (label && !/^https?:\/\//i.test(label) ? label : '')
    const title = pageLabel || new URL(href).hostname
    const link = schema.text(pageLabel || href, [schema.marks.link.create({ href })])
    const doc = schema.nodes.doc.create(null, schema.nodes.paragraph.create(null, link)).toJSON()
    await invoke('create_clipboard_note', { doc, title })
    return
  }

  const hasFormatting = !!template.content.querySelector('a, b, strong, i, em, u, s, mark, pre, code, img, table, ul, ol, blockquote, h1, h2, h3, h4, h5, h6, hr')
  const markdown = source && !hasFormatting ? parseMarkdownDocument(text, schema) : null
  const doc = markdown?.toJSON() ?? (hasNoteContent(rich.toJSON()) ? rich.toJSON()
    : schema.nodes.doc.create(null, text.split(/\r\n?|\n/).map(line => schema.nodes.paragraph.create(null, line ? schema.text(line) : null))).toJSON())
  if (!hasNoteContent(doc)) throw new Error('剪贴板没有可用的文字或图片')
  await invoke('create_clipboard_note', { doc, title: '' })
}
