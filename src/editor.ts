import { Extension } from '@tiptap/core'
import type { Editor } from '@tiptap/core'
import StarterKit from '@tiptap/starter-kit'
import Image from '@tiptap/extension-image'
import Highlight from '@tiptap/extension-highlight'
import Placeholder from '@tiptap/extension-placeholder'
import TaskItem from '@tiptap/extension-task-item'
import TaskList from '@tiptap/extension-task-list'
import { Color, FontSize, TextStyle } from '@tiptap/extension-text-style'
import { NodeSelection } from '@tiptap/pm/state'
import { openLink } from './api'

const localImage = /^http:\/\/attachment\.localhost\/[a-f0-9-]+\/[a-f0-9-]+\.(?:png|jpg|webp|gif)$/

const LocalImage = Image.extend({
  parseHTML() {
    return [{ tag: 'img[src]', getAttrs: node => localImage.test(node.getAttribute('src') || '') ? null : false }]
  },
}).configure({
  resize: { enabled: true, directions: ['top-left', 'top-right', 'bottom-left', 'bottom-right'], minWidth: 36, minHeight: 24, alwaysPreserveAspectRatio: true },
})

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

export function extensions(editLink: () => void) {
  return [
    StarterKit.configure({
      heading: { levels: [1, 2, 3] },
      link: {
        autolink: true, defaultProtocol: 'https', openOnClick: false,
        isAllowedUri: value => !!linkHref(value),
        HTMLAttributes: { rel: 'noopener noreferrer', target: null },
      },
    }),
    LocalImage, Highlight.configure({ multicolor: true }),
    Placeholder.configure({ placeholder: '写下就好…' }),
    TaskList, TaskItem.configure({ nested: true, HTMLAttributes: { 'data-type': 'taskItem' } }),
    TextStyle, Color, FontSize,
    Extension.create({
      name: 'stickyKeys',
      priority: 1000,
      addKeyboardShortcuts() {
        return {
          'Mod-k': () => { editLink(); return true },
          'Mod-\\': () => clearStyle(this.editor),
          'Shift-Mod-s': () => this.editor.commands.toggleStrike(),
          'Tab': () => this.editor.isActive('codeBlock') && this.editor.commands.insertContent('  '),
        }
      },
    }),
  ]
}

export function stripPastedMarkup(html: string) {
  const parsed = new DOMParser().parseFromString(html, 'text/html')
  parsed.querySelectorAll('script,style,iframe,object,embed,link,video,audio,svg,form').forEach(element => element.remove())
  parsed.querySelectorAll('img').forEach(element => {
    if (!localImage.test(element.getAttribute('src') || '')) element.remove()
  })
  return parsed.body.innerHTML
}

export function followLink(event: MouseEvent, onError: (error: unknown) => void) {
  if (!event.ctrlKey && !event.metaKey) return false
  const link = (event.target as Element | null)?.closest('a')
  const href = link ? linkHref(link.getAttribute('href') || '') : null
  if (!href) return false
  event.preventDefault()
  void openLink(href).catch(onError)
  return true
}

export function selectedImage(editor: Editor) {
  const selection = editor.state.selection
  return selection instanceof NodeSelection && selection.node.type.name === 'image' ? selection : null
}
