import MarkdownIt from 'markdown-it'
import { DOMParser as SchemaParser, Slice } from '@tiptap/pm/model'
import type { EditorView } from '@tiptap/pm/view'

const markdown = new MarkdownIt({ html: false })
// Markdown image paths belong to the source document. Keep the reference as text.
markdown.renderer.rules.image = (tokens, index) => {
  const image = tokens[index]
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

export function pasteMarkdown(view: EditorView, event: ClipboardEvent) {
  const data = event.clipboardData
  const { selection, schema } = view.state
  if (!data || data.files.length || selection.$from.parent.type.spec.code) return false
  const source = data.getData('text/markdown')
  if (!source && data.types.includes('text/html') && !data.types.includes('vscode-editor-data')) return false
  const text = source || data.getData('text/plain')
  if (!text) return false

  const tokens = markdown.parse(text, {})
  const formatted = tokens.some(token => {
    if (token.type === 'inline') return token.children?.some(child => child.type !== 'text' && child.type !== 'softbreak')
    return token.type !== 'paragraph_open' && token.type !== 'paragraph_close'
  })
  if (!formatted) return false

  const template = document.createElement('template')
  template.innerHTML = markdown.renderer.render(tokens, markdown.options, {})
  const content = template.content
  convertTaskLists(content)
  // Match the three heading levels offered by the editor.
  for (const heading of content.querySelectorAll('h4,h5,h6')) {
    const h3 = document.createElement('h3')
    h3.append(...heading.childNodes)
    heading.replaceWith(h3)
  }
  const doc = SchemaParser.fromSchema(schema).parse(content)
  const openStart = doc.firstChild?.type === schema.nodes.paragraph ? 1 : 0
  const openEnd = doc.lastChild?.type === schema.nodes.paragraph ? 1 : 0
  const slice = new Slice(doc.content, openStart, openEnd)
  view.dispatch(view.state.tr.replaceSelection(slice).setMeta('paste', true).setMeta('uiEvent', 'paste').scrollIntoView())
  return true
}
