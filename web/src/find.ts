import { Extension, type Editor } from '@tiptap/core'
import { Plugin, PluginKey } from '@tiptap/pm/state'
import { Decoration, DecorationSet } from '@tiptap/pm/view'

type Results = { term: string; current: number; decorations: DecorationSet }
const key = new PluginKey<Results>('dnote-find')
const empty: Results = { term: '', current: 0, decorations: DecorationSet.empty }

// Decorations leave the selection, saved HTML and undo history alone.
export const Find = Extension.create({
  name: 'dnoteFind',
  addProseMirrorPlugins() {
    return [new Plugin<Results>({
      key,
      state: {
        init: () => empty,
        apply(tr, previous) {
          const request = tr.getMeta(key)
          if (!request && !tr.docChanged) return previous
          const term = request?.term ?? previous.term
          if (!term) return empty
          const ranges: Array<[number, number]> = []
          const pattern = new RegExp(term.replace(/[.*+?^${}()|[\]\\]/g, '\\$&'), 'gi')
          tr.doc.descendants((block, pos) => {
            if (!block.isTextblock) return true
            const text = block.textBetween(0, block.content.size, '', '\uFFFC')
            for (const match of text.matchAll(pattern)) {
              const start = pos + 1 + match.index!
              ranges.push([start, start + term.length])
            }
            return false
          })
          const step = request?.step ?? 0
          const current = ranges.length && term === previous.term
            ? (previous.current + step + ranges.length) % ranges.length : 0
          const marks = ranges.map(([from, to], index) => Decoration.inline(from, to, {
            class: index === current ? 'find-result current' : 'find-result',
          }))
          return { term, current, decorations: DecorationSet.create(tr.doc, marks) }
        },
      },
      props: { decorations: state => key.getState(state)?.decorations },
    })]
  },
})

export function findInNote(editor: Editor | null, term: string, step = 0) {
  if (!editor) return
  editor.view.dispatch(editor.state.tr.setMeta(key, { term, step }))
  editor.view.dom.querySelector('.find-result.current')?.scrollIntoView({ block: 'nearest' })
}
