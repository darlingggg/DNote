import { useLayoutEffect, useRef, useState } from 'react'
import type { ReactNode } from 'react'
import { posToDOMRect, type Editor } from '@tiptap/core'
import { autoUpdate, computePosition, flip, hide, offset, shift, size } from '@floating-ui/dom'
import { CodeXml, Heading1, Heading2, Heading3, Heading4, Heading5, Heading6, ImagePlus, Link2, List, ListChecks, ListOrdered, Minus, Quote, Search, Table2, Text } from 'lucide-react'
import { headingLevels, slashKey } from './editor'

export function AtSelection({ editor, from, to, below, children }: {
  editor: Editor; from: number; to: number; below?: boolean; children: ReactNode
}) {
  const ref = useRef<HTMLDivElement>(null)
  useLayoutEffect(() => {
    const panel = ref.current!
    const reference = {
      contextElement: editor.view.dom,
      getBoundingClientRect: () => posToDOMRect(editor.view, from, to),
    }
    let live = true
    const stop = autoUpdate(reference, panel, () => {
      void computePosition(reference, panel, {
        placement: below ? 'bottom-start' : 'top',
        middleware: [offset(5), flip({ padding: 5 }), shift({ padding: 5 }),
          size({ padding: 5, apply: ({ availableHeight }) => {
            panel.style.maxHeight = Math.max(0, availableHeight) + 'px'
          } }), hide()],
      }).then(({ x, y, middlewareData }) => {
        if (live) Object.assign(panel.style, { left: x + 'px', top: y + 'px', visibility: middlewareData.hide?.referenceHidden ? 'hidden' : 'visible' })
      })
    })
    return () => { live = false; stop() }
  }, [editor, from, to, below])
  return <div ref={ref} className="editor-float">{children}</div>
}

export function InsertMenu({ editor, manual, query, close, editLink, selectImage }: {
  editor: Editor; manual: boolean; query: string; close: () => void; editLink: () => void; selectImage: () => void
}) {
  const [search, setSearch] = useState('')
  const [cursor, setCursor] = useState(0)
  const panel = useRef<HTMLDivElement>(null)
  const chain = () => {
    const cmd = editor.chain().focus()
    const slash = slashKey.getState(editor.state)
    return slash?.active ? cmd.deleteRange(slash.range) : cmd
  }
  const items = [
    { name: '待办清单', keywords: 'todo task checkbox', Icon: ListChecks, run: () => chain().toggleTaskList().run() },
    { name: '图片', keywords: 'image photo', Icon: ImagePlus, run: () => { chain().run(); selectImage() } },
    { name: '表格', keywords: 'table', Icon: Table2, run: () => chain().insertTable({ rows: 3, cols: 3, withHeaderRow: true }).run() },
    { name: '链接', keywords: 'link url', Icon: Link2, run: () => { chain().run(); editLink() } },
    ...headingLevels.map(level => ({
      name: ['一级标题', '二级标题', '三级标题', '四级标题', '五级标题', '六级标题'][level - 1], keywords: 'heading h' + level,
      Icon: [Heading1, Heading2, Heading3, Heading4, Heading5, Heading6][level - 1], run: () => chain().setHeading({ level }).run(),
    })),
    { name: '正文', keywords: 'paragraph text', Icon: Text, run: () => chain().clearNodes().run() },
    { name: '无序列表', keywords: 'bullet list', Icon: List, run: () => chain().toggleBulletList().run() },
    { name: '编号列表', keywords: 'ordered list 有序列表', Icon: ListOrdered, run: () => chain().toggleOrderedList().run() },
    { name: '引用', keywords: 'quote', Icon: Quote, run: () => chain().toggleBlockquote().run() },
    { name: '代码块', keywords: 'code', Icon: CodeXml, run: () => chain().toggleCodeBlock().run() },
    { name: '分隔线', keywords: 'divider hr', Icon: Minus, run: () => chain().setHorizontalRule().run() },
  ].filter(item => (item.name + ' ' + item.keywords).includes((manual ? search : query).trim().toLowerCase()))
  const index = Math.min(cursor, items.length - 1)
  function choose(item: typeof items[number]) {
    close()
    item.run()
  }
  useLayoutEffect(() => { setCursor(0) }, [search, query])
  useLayoutEffect(() => {
    const list = panel.current?.querySelector('.insert-options')
    const active = list?.children[index] as HTMLElement | undefined
    if (list && active) {
      const delta = active.getBoundingClientRect().bottom - list.getBoundingClientRect().bottom
      if (delta > 0) list.scrollTop += delta
      else if (active.getBoundingClientRect().top < list.getBoundingClientRect().top) list.scrollTop += active.getBoundingClientRect().top - list.getBoundingClientRect().top
    }
  }, [index])
  useLayoutEffect(() => {
    const target = manual ? panel.current! : editor.view.dom
    function keydown(event: KeyboardEvent) {
      if (event.isComposing || event.keyCode === 229 || editor.view.composing) return
      if (event.key === 'Escape' && manual) {
        close()
        editor.commands.focus()
      } else if (items.length && (event.key === 'ArrowDown' || event.key === 'ArrowUp')) {
        setCursor((index + (event.key === 'ArrowDown' ? 1 : -1) + items.length) % items.length)
      } else if (index >= 0 && event.key === 'Enter' && !event.shiftKey) {
        choose(items[index])
      } else return
      event.preventDefault()
      event.stopImmediatePropagation()
    }
    target.addEventListener('keydown', keydown, true)
    return () => target.removeEventListener('keydown', keydown, true)
  })
  return <div ref={panel} className={'insert-menu' + (manual ? ' insert-manual' : '')}>
    {manual && <label><Search /><input autoFocus aria-label="搜索插入内容" placeholder="搜索插入内容" value={search}
      onChange={event => setSearch(event.target.value)} /></label>}
    <div className="insert-options" role="listbox" aria-label="插入内容" onMouseDown={event => event.preventDefault()}>
      {items.map((item, i) => <button key={item.name} className="menu-row" role="option" aria-selected={i === index}
        onPointerMove={() => setCursor(i)} onClick={() => choose(item)}><item.Icon />{item.name}</button>)}
      {!items.length && <div className="font-message">没有匹配的内容</div>}
    </div>
  </div>
}
