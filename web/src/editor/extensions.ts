import { Extension, InputRule, markInputRule } from '@tiptap/core'
import type { Editor } from '@tiptap/core'
import StarterKit from '@tiptap/starter-kit'
import Image from '@tiptap/extension-image'
import Highlight from '@tiptap/extension-highlight'
import CodeBlock from '@tiptap/extension-code-block'
import Placeholder from '@tiptap/extension-placeholder'
import Subscript from '@tiptap/extension-subscript'
import Superscript from '@tiptap/extension-superscript'
import { Markdown } from '@tiptap/markdown'
import TaskItem from '@tiptap/extension-task-item'
import TaskList from '@tiptap/extension-task-list'
import { Color, FontSize, TextStyle } from '@tiptap/extension-text-style'
import { NodeSelection, PluginKey } from '@tiptap/pm/state'
import { Suggestion } from '@tiptap/suggestion'
import { TableKit } from '@tiptap/extension-table'
import TextAlign from '@tiptap/extension-text-align'
import { Find } from './find'
import { host } from '../bridge/host'
import { managedImage } from './document'

export const headingLevels = [1, 2, 3, 4, 5, 6] as const

const LocalImage = Image.extend({
  parseHTML() {
    return [{ tag: 'img[src]', getAttrs: node => {
      const src = node.getAttribute('src') || ''
      return managedImage(src) ? null : false
    } }]
  },
  renderMarkdown(node) {
    const alt = String(node.attrs?.alt || '图片').replace(/[\\`*_\[\]~<>]/g, '\\$&')
    return `[本地图片：${alt}]`
  },
}).configure({
  HTMLAttributes: { referrerpolicy: 'no-referrer' },
  resize: { enabled: true, directions: ['top-left', 'top-right', 'bottom-left', 'bottom-right'], minWidth: 36, minHeight: 24, alwaysPreserveAspectRatio: true },
})

const FencedCode = CodeBlock.extend({
  renderMarkdown(node) {
    const code = node.content?.map(child => child.text ?? '').join('') ?? ''
    const longest = Math.max(2, ...(code.match(/`+/g) ?? []).map(run => run.length))
    const fence = '`'.repeat(longest + 1)
    const language = String(node.attrs?.language ?? '').replace(/[^\w+#.-]/g, '')
    return `${fence}${language}\n${code}\n${fence}`
  },
}).configure({ enableTabIndentation: true, tabSize: 2 })

export function linkHref(input: string) {
  const value = input.trim()
  if (!value) return null
  const candidate = /^[a-z][a-z\d+.-]*:/i.test(value) && !/^[^/]+:\d+(?:\/|$)/.test(value)
    ? value
    : /^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(value) ? `mailto:${value}` : `https://${value}`
  try {
    const url = new URL(candidate)
    return ['https:', 'http:', 'mailto:'].includes(url.protocol) ? url.href : null
  } catch {
    return null
  }
}

export function clearStyle(editor: Editor) {
  return editor.chain().focus().unsetAllMarks().clearNodes().run()
}

export const slashKey = new PluginKey<{ active: boolean; query: string; range: { from: number; to: number } }>('insertBlock')

export function extensions(editLink: () => void, openInsert: () => void) {
  return [
    Find,
    StarterKit.configure({
      heading: { levels: [...headingLevels] },
      codeBlock: false,
      link: {
        autolink: true, defaultProtocol: 'https', openOnClick: false,
        isAllowedUri: value => !!linkHref(value),
        HTMLAttributes: { rel: 'noopener noreferrer', target: null },
      },
    }),
    Markdown.configure({ indentation: { style: 'space', size: 4 } }),
    LocalImage, FencedCode, Highlight.configure({ multicolor: true }),
    Subscript.extend({ renderMarkdown: (node, helpers) => `~${helpers.renderChildren(node)}~` }),
    Superscript.extend({ renderMarkdown: (node, helpers) => `^${helpers.renderChildren(node)}^` }),
    Placeholder.configure({ placeholder: '写点什么，或输入 / 插入内容' }),
    TaskList, TaskItem.extend({
      addAttributes() {
        return {
          ...this.parent?.(),
          folded: {
            default: false,
            parseHTML: el => el.dataset.folded === 'true',
            renderHTML: attrs => ({ 'data-folded': String(!!attrs.folded) }),
          },
        }
      },
      addKeyboardShortcuts() {
        return {
          ...this.parent?.(),
          'Mod-Enter': () => this.editor.commands.updateAttributes('taskItem', {
            checked: !this.editor.getAttributes('taskItem').checked,
          }),
          'Alt-ArrowLeft': () => this.editor.commands.updateAttributes('taskItem', { folded: true }),
          'Alt-ArrowRight': () => this.editor.commands.updateAttributes('taskItem', { folded: false }),
        }
      },
    }).configure({ nested: true, HTMLAttributes: { 'data-type': 'taskItem' } }),
    TextStyle, Color, FontSize,
    TableKit, TextAlign.configure({ types: ['heading', 'paragraph'] }),
    Extension.create({
      name: 'stickyKeys',
      priority: 1000,
      addInputRules() {
        const { marks, nodes } = this.editor.schema
        return [
          markInputRule({ find: /(?<!\\)\^([^\s^]+)\^$/, type: marks.superscript }),
          markInputRule({ find: /(?<![~\\])~([^\s~]+)~$/, type: marks.subscript }),
          new InputRule({
            find: /(?<![!\\])\[([^\[\]\n]+)\]\(((?:https?:\/\/|mailto:)[^\s()]+)\)$/i,
            handler: ({ state, range, match }) => {
              const href = linkHref(match[2])
              if (!href) return null
              const link = marks.link.create({ href })
              state.tr.replaceWith(range.from, range.to, state.schema.text(match[1], [link])).removeStoredMark(link)
            },
          }),
          new InputRule({
            find: /^\|((?:[^|\n]+\|)*[^|\n]+\|?)\n$/,
            handler: ({ state, match }) => {
              const { $from } = state.selection
              if ($from.depth !== 1 || $from.parent.type !== nodes.paragraph || $from.parentOffset !== $from.parent.content.size) return null
              const cells = match[1].replace(/\|$/, '').split('|').map(cell => cell.trim())
              if (cells.length < 2 || cells.length > 20 || cells.some(cell => !cell)) return null
              const row = nodes.tableRow.create(null, cells.map(cell => nodes.tableHeader.create(null,
                nodes.paragraph.create(null, state.schema.text(cell)),
              )))
              const empty = nodes.tableRow.create(null, cells.map(() => nodes.tableCell.createAndFill()!))
              state.tr.replaceWith($from.before(), $from.after(), nodes.table.create(null, [row, empty]))
            },
          }),
        ]
      },
      addProseMirrorPlugins() {
        return [Suggestion({
          editor: this.editor, pluginKey: slashKey, char: '/', startOfLine: false,
          allow: ({ state }) => state.selection.$from.parent.type.name === 'paragraph',
        })]
      },
      addKeyboardShortcuts() {
        return {
          'Mod-/': () => { openInsert(); return true },
          'Mod-k': () => { editLink(); return true },
          'Mod-\\': () => clearStyle(this.editor),
          'Shift-Mod-s': () => this.editor.commands.toggleStrike(),
          'Mod-y': () => this.editor.commands.redo(),
        }
      },
    }),
  ]
}

export function stripPastedMarkup(html: string) {
  const parsed = new DOMParser().parseFromString(html, 'text/html')
  parsed.querySelectorAll('script,style,iframe,object,embed,link,video,audio,svg,form').forEach(element => element.remove())
  parsed.querySelectorAll('img').forEach(element => {
    const src = element.getAttribute('src') || ''
    if (!managedImage(src)) element.replaceWith(element.alt)
  })
  parsed.querySelectorAll('p').forEach(p => {
    if (p.childNodes.length === 1 && p.firstChild?.nodeName === 'BR') p.replaceChildren()
  })
  return parsed.body.innerHTML
}

export function followLink(event: MouseEvent) {
  if (!event.ctrlKey && !event.metaKey) return false
  const link = (event.target as Element | null)?.closest('a')
  const href = link ? linkHref(link.getAttribute('href') || '') : null
  if (!href) return false
  event.preventDefault()
  host.command('link', href)
  return true
}

export function selectedImage(editor: Editor) {
  const selection = editor.state.selection
  return selection instanceof NodeSelection && selection.node.type.name === 'image' ? selection : null
}
