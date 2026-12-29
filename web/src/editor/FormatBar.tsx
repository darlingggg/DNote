import { useLayoutEffect, useRef } from 'react'
import { useEditorState } from '@tiptap/react'
import type { Editor } from '@tiptap/core'
import { TextSelection } from '@tiptap/pm/state'
import {
  AlignCenter, AlignLeft, AlignRight, Bold, Check, CircleAlert, ChevronDown, Code, CodeXml, Ellipsis, Eraser, Highlighter, ImagePlus, Italic, Plus, Table2,
  Link2, List, ListChecks, ListOrdered, Minus, Palette, Redo2, Strikethrough, Subscript, Superscript, Type, Underline, Undo2, CaseSensitive,
} from 'lucide-react'
import { clearStyle, headingLevels, selectedImage, slashKey } from './extensions'
import { AtSelection, InsertMenu } from './menus'
import { host } from '../bridge/host'
import { ToolButton } from '../shared/ui'
import { MotionLayer } from '../shared/motion'
import './format.css'

export type FormatMenu = 'paragraph' | 'highlight' | 'more' | 'ink' | 'size' | 'font' | 'insert' | 'table'

export function FormatBar({ editor, beginEditing, menu, toggle, close, editLink, selectImage, status, reminder, overlaysEnabled }: {
  editor: Editor
  beginEditing: () => void
  menu: string | null
  toggle: (menu: FormatMenu) => void
  close: () => void
  editLink: () => void
  selectImage: (replace?: boolean) => void
  status: string
  reminder: React.ReactNode
  overlaysEnabled: boolean
}) {
  const state = useEditorState({
    editor,
    selector: ({ editor }) => ({
      from: editor.state.selection.from,
      to: editor.state.selection.to,
      selectedText: editor.isFocused && editor.state.selection instanceof TextSelection && !editor.state.selection.empty,
      slash: editor.isFocused && slashKey.getState(editor.state)?.active ? slashKey.getState(editor.state) : null,
      table: editor.isActive('table'),
      heading: headingLevels.find(level => editor.isActive('heading', { level })),
      active: ['bold', 'italic', 'underline', 'strike', 'taskList', 'bulletList', 'orderedList', 'code', 'codeBlock', 'highlight', 'link', 'subscript', 'superscript']
        .filter(name => editor.isActive(name)),
      image: !!selectedImage(editor),
      undo: editor.can().undo(),
      redo: editor.can().redo(),
    }),
  })
  const bar = useRef<HTMLElement>(null)
  useLayoutEffect(() => {
    if (!bar.current) return
    const observer = new ResizeObserver(([entry]) => {
      entry.target.setAttribute('data-width', entry.contentRect.width > 440 ? 'wide' : entry.contentRect.width > 302 ? 'medium' : 'small')
    })
    observer.observe(bar.current)
    return () => observer.disconnect()
  }, [])

  const chain = () => editor.chain().focus()
  const items = [
    { id: 'bold', name: '加粗 (Ctrl+B / **文字**)', Icon: Bold, run: () => chain().toggleBold().run() },
    { id: 'italic', name: '斜体 (Ctrl+I / *文字*)', Icon: Italic, run: () => chain().toggleItalic().run() },
    { id: 'underline', name: '下划线 (Ctrl+U)', Icon: Underline, run: () => chain().toggleUnderline().run() },
    { id: 'strike', name: '删除线 (Ctrl+Shift+S)', Icon: Strikethrough, run: () => chain().toggleStrike().run() },
    { id: 'superscript', name: '上标 (Ctrl+.)', Icon: Superscript, run: () => chain().unsetSubscript().toggleSuperscript().run() },
    { id: 'subscript', name: '下标 (Ctrl+,)', Icon: Subscript, run: () => chain().unsetSuperscript().toggleSubscript().run() },
    { id: 'taskList', name: '待办清单 (Ctrl+Shift+9 / [ ])', Icon: ListChecks, run: () => chain().toggleTaskList().run() },
    { id: 'bulletList', name: '无序列表 (Ctrl+Shift+8)', Icon: List, run: () => chain().toggleBulletList().run() },
    { id: 'orderedList', name: '编号列表 (Ctrl+Shift+7)', Icon: ListOrdered, run: () => chain().toggleOrderedList().run() },
    { id: 'highlight', name: '文字高亮', Icon: Highlighter, run: () => toggle('highlight'), menu: true },
    { id: 'ink', name: '文字颜色', Icon: Palette, run: () => toggle('ink'), menu: true },
    { id: 'size', name: '字号', Icon: Type, run: () => toggle('size'), menu: true },
    { id: 'font', name: '便签字体', Icon: CaseSensitive, run: () => host.command('font') },
    { id: 'link', name: '添加链接 (Ctrl+K)', Icon: Link2, run: editLink, menu: true },
    { id: 'image', name: '插入图片', Icon: ImagePlus, run: () => selectImage(), menu: true },
    { id: 'code', name: '行内代码 (Ctrl+E)', Icon: Code, run: () => chain().toggleCode().run() },
    { id: 'codeBlock', name: '代码块 (Ctrl+Alt+C)', Icon: CodeXml, run: () => chain().toggleCodeBlock().run() },
    { id: 'separator', name: '分隔线', Icon: Minus, run: () => chain().setHorizontalRule().run() },
    { id: 'left', name: '左对齐', Icon: AlignLeft, run: () => chain().setTextAlign('left').run() },
    { id: 'center', name: '居中', Icon: AlignCenter, run: () => chain().setTextAlign('center').run() },
    { id: 'right', name: '右对齐', Icon: AlignRight, run: () => chain().setTextAlign('right').run() },
    { id: 'undo', name: '撤销 (Ctrl+Z)', Icon: Undo2, run: () => chain().undo().run(), disabled: !state.undo },
    { id: 'redo', name: '重做 (Ctrl+Y)', Icon: Redo2, run: () => chain().redo().run(), disabled: !state.redo },
    { id: 'clear', name: '清除格式', Icon: Eraser, run: () => clearStyle(editor) },
  ]
  const direct = ['bold', 'italic', 'underline', 'strike', 'taskList', 'highlight', 'link', 'image']
  const run = (item: typeof items[number]) => {
    if (!item.menu) close()
    item.run()
  }

  return <section ref={bar} className="format-bar" data-reminder={!!reminder} data-table={state.table} aria-label="编辑工具栏">
    <div className="format-buttons" onPointerDownCapture={beginEditing} onMouseDown={event => event.preventDefault()}>
      <ToolButton label="插入内容 (Ctrl+/)" active={menu === 'insert'} onClick={() => toggle('insert')}><Plus /></ToolButton>
      {state.table && <ToolButton label="编辑表格" active={menu === 'table'} onClick={() => toggle('table')}><Table2 /></ToolButton>}
      <ToolButton label="段落样式" data-format="paragraph" onClick={() => toggle('paragraph')}>
        {state.heading ? `H${state.heading}` : '正文'} <ChevronDown />
      </ToolButton>
      <i className="divider" />
      {items.filter(item => direct.includes(item.id)).map(item =>
        <ToolButton key={item.id} label={item.name} active={state.active.includes(item.id)}
          data-format={item.id} onClick={() => run(item)}><item.Icon /></ToolButton>)}
      <ToolButton label="更多格式" active={menu === 'more'} onClick={() => toggle('more')}><Ellipsis /></ToolButton>
    </div>
    <div className="status"><i className="divider" />{reminder}<span key={status} data-save-status={status} role="status">
      {status === '已保存' ? <Check /> : status === '保存失败' ? <CircleAlert /> : null}{status}
    </span></div>
    {menu === 'insert' && <InsertMenu editor={editor} manual query="" close={close} editLink={editLink} selectImage={selectImage} />}
    {overlaysEnabled && !menu && state.slash && <AtSelection editor={editor} from={state.from} to={state.to} below>
      <InsertMenu editor={editor} manual={false} query={state.slash.query} close={close} editLink={editLink} selectImage={selectImage} />
    </AtSelection>}
    {overlaysEnabled && !menu && state.selectedText && <AtSelection editor={editor} from={state.from} to={state.to}>
      <div className="selection-tools" role="toolbar" aria-label="选区格式" onMouseDown={event => event.preventDefault()}>
        {items.filter(item => ['bold', 'italic', 'underline', 'highlight', 'ink', 'link', 'code'].includes(item.id)).map(item =>
          <ToolButton key={item.id} label={item.name} active={state.active.includes(item.id)} onClick={() => run(item)}><item.Icon /></ToolButton>)}
      </div>
    </AtSelection>}
    <MotionLayer>{state.table && menu === 'table' && <div className="popover above paragraph-menu" onMouseDown={event => event.preventDefault()}>
      {([
        ['下方插入行', 'addRowAfter'], ['右侧插入列', 'addColumnAfter'], ['切换表头', 'toggleHeaderRow'],
        ['删除当前行', 'deleteRow'], ['删除当前列', 'deleteColumn'], ['删除表格', 'deleteTable'],
      ] as const).map(([label, command]) => <button className="menu-row" key={command} onClick={() => {
        chain()[command]().run()
        close()
      }}>{label}</button>)}
    </div>}</MotionLayer>
    <MotionLayer>{menu === 'paragraph' && <div className="popover above paragraph-menu" onMouseDown={event => event.preventDefault()}>
      {([0, ...headingLevels] as const).map(level => <button key={level} className="menu-row" data-current={(state.heading ?? 0) === level}
        onClick={() => {
          if (level === 0) chain().setParagraph().run()
          else chain().setHeading({ level }).run()
          close()
        }}>{['正文', '一级标题', '二级标题', '三级标题', '四级标题', '五级标题', '六级标题'][level]}</button>)}
    </div>}</MotionLayer>
    <MotionLayer>{menu === 'more' && <div className="popover above more-menu" onMouseDown={event => event.preventDefault()}>
      {items.map(item => <button key={item.id} data-format-option={item.id} className="menu-row" disabled={item.disabled}
        data-current={state.active.includes(item.id)} data-tip={item.name} onClick={() => run(item)}>
        <item.Icon />{item.name.split(' (')[0]}
      </button>)}
      {state.image && <button className="menu-row menu-danger" onClick={() => { chain().deleteSelection().run(); close() }}>删除图片</button>}
      {state.image && <button className="menu-row" onClick={() => selectImage(true)}><ImagePlus />替换图片</button>}
    </div>}</MotionLayer>
    <MotionLayer>{(menu === 'highlight' || menu === 'ink' || menu === 'size') &&
      <div key={menu} className="popover above paint-menu" onMouseDown={event => event.preventDefault()}>
        {menu === 'size' ? <>
          <div className="palette">{[12, 14, 16, 18, 20, 24, 30, 36].map(size =>
            <button key={size} onClick={() => { chain().setFontSize(`${size}px`).run(); close() }}>{size}</button>)}</div>
          <button className="menu-row" onClick={() => { chain().unsetFontSize().run(); close() }}>默认字号</button>
        </> : <>
          <div className="palette">
            {(menu === 'highlight'
              ? [['黄色', '#ffdb5d'], ['绿色', '#89d8a3'], ['蓝色', '#91c9f5'], ['粉色', '#f6a9c4']]
              : [['深灰', '#242429'], ['红色', '#a3273a'], ['橙色', '#855100'], ['绿色', '#146648'], ['蓝色', '#1657ad'], ['紫色', '#753797']]
            ).map(([label, color]) => <button className="swatch" key={color} data-tip={label} aria-label={label}
              style={{ backgroundColor: color }} onClick={() => {
                if (menu === 'highlight') chain().setHighlight({ color }).run()
                else chain().setColor(color).run()
                close()
              }} />)}
          </div>
          <button className="menu-row" onClick={() => {
            if (menu === 'highlight') chain().unsetHighlight().run()
            else chain().unsetColor().run()
            close()
          }}>{menu === 'highlight' ? '清除高亮' : '默认颜色'}</button>
        </>}
      </div>}</MotionLayer>
  </section>
}
