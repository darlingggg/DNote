import { useRef } from 'react'
import type { Editor } from '@tiptap/core'
import { useEditorState } from '@tiptap/react'
import {
  AlignCenter, AlignLeft, AlignRight, Bold, Code, CodeXml, Ellipsis, Eraser,
  Highlighter, ImagePlus, Italic, Link2, List, ListChecks, Minus, Plus, Redo2,
  Strikethrough, Table as TableIcon, Type, Underline as UnderlineIcon, Undo2,
} from 'lucide-react'
import { HIGHLIGHT_COLORS } from '../../theme'
import { TEXT_COLORS, useOutsideDismiss } from './utils'
import { ToolButton } from './ui'

export type ToolbarMenu = 'table' | 'align' | 'highlight' | 'color' | 'more' | null

type EditorToolbarProps = {
  editor: Editor
  menu: ToolbarMenu
  saveState: '保存中' | '已保存' | '保存失败'
  onMenu: (menu: ToolbarMenu) => void
  onOpenInsert: () => void
  onPickImages: () => void
  onEditLink: () => void
}

const ALIGNMENTS = [
  { value: 'left', label: '左对齐', Icon: AlignLeft },
  { value: 'center', label: '居中', Icon: AlignCenter },
  { value: 'right', label: '右对齐', Icon: AlignRight },
] as const

export function EditorToolbar({
  editor, menu, saveState, onMenu, onOpenInsert, onPickImages, onEditLink,
}: EditorToolbarProps) {
  const popoverRef = useRef<HTMLDivElement>(null)
  useOutsideDismiss(popoverRef, menu !== null, () => onMenu(null), '[data-trigger="tb-menu"]')

  const state = useEditorState({
    editor,
    selector: ({ editor: current }) => ({
      bold: current.isActive('bold'),
      italic: current.isActive('italic'),
      underline: current.isActive('underline'),
      strike: current.isActive('strike'),
      bulletList: current.isActive('bulletList'),
      orderedList: current.isActive('orderedList'),
      taskList: current.isActive('taskList') || current.isActive('taskItem'),
      code: current.isActive('code'),
      codeBlock: current.isActive('codeBlock'),
      highlight: current.isActive('highlight'),
      link: current.isActive('link'),
      textColor: Boolean(current.getAttributes('textStyle').color),
      inTable: current.isActive('table'),
      align: (current.getAttributes('heading').textAlign as string | undefined)
        ?? (current.getAttributes('paragraph').textAlign as string | undefined)
        ?? 'left',
      canUndo: current.can().undo(),
      canRedo: current.can().redo(),
    }),
  })

  const chain = () => editor.chain().focus()
  const runMenu = (action: () => void) => {
    onMenu(null)
    action()
  }
  const toggleMenu = (next: Exclude<ToolbarMenu, null>) => onMenu(menu === next ? null : next)

  return (
    <footer
      className="format-toolbar"
      onMouseDown={event => {
        if ((event.target as Element | null)?.closest('button')) event.preventDefault()
      }}
    >
      <div className="tb-group">
        <ToolButton label="插入内容  Ctrl+/" onClick={() => { onMenu(null); onOpenInsert() }}><Plus /></ToolButton>
        <ToolButton label="加粗  Ctrl+B" active={state.bold} onClick={() => runMenu(() => chain().toggleBold().run())}><Bold /></ToolButton>
        <ToolButton label="斜体" active={state.italic} onClick={() => runMenu(() => chain().toggleItalic().run())}><Italic /></ToolButton>
        <ToolButton label="无序列表" active={state.bulletList} onClick={() => runMenu(() => chain().toggleBulletList().run())}><List /></ToolButton>
        <ToolButton
          label="待办清单  Ctrl+Shift+9"
          active={state.taskList}
          onClick={() => runMenu(() => chain().toggleTaskList().run())}
        >
          <ListChecks />
        </ToolButton>
        <ToolButton
          label="链接  Ctrl+K"
          active={state.link}
          className="tb-primary"
          onClick={() => { onMenu(null); onEditLink() }}
        >
          <Link2 />
        </ToolButton>
        <ToolButton
          label="插入图片"
          className="tb-primary"
          onClick={() => { onMenu(null); onPickImages() }}
        >
          <ImagePlus />
        </ToolButton>
        <ToolButton
          label="撤销  Ctrl+Z"
          className="tb-primary"
          disabled={!state.canUndo}
          onClick={() => runMenu(() => chain().undo().run())}
        >
          <Undo2 />
        </ToolButton>
        <ToolButton
          label="重做  Ctrl+Y"
          className="tb-primary"
          disabled={!state.canRedo}
          onClick={() => runMenu(() => chain().redo().run())}
        >
          <Redo2 />
        </ToolButton>
        <ToolButton
          label="下划线  Ctrl+U"
          className="tb-compact"
          active={state.underline}
          onClick={() => runMenu(() => chain().toggleUnderline().run())}
        >
          <UnderlineIcon />
        </ToolButton>
        <ToolButton
          label="删除线"
          className="tb-compact"
          active={state.strike}
          onClick={() => runMenu(() => chain().toggleStrike().run())}
        >
          <Strikethrough />
        </ToolButton>
        <ToolButton
          label="行内代码"
          className="tb-compact"
          active={state.code}
          onClick={() => runMenu(() => chain().toggleCode().run())}
        >
          <Code />
        </ToolButton>
        <ToolButton
          label="代码块"
          className="tb-compact"
          active={state.codeBlock}
          onClick={() => runMenu(() => chain().toggleCodeBlock().run())}
        >
          <CodeXml />
        </ToolButton>
        <ToolButton
          label="分隔线"
          className="tb-compact"
          onClick={() => runMenu(() => chain().setHorizontalRule().run())}
        >
          <Minus />
        </ToolButton>
        <ToolButton
          label="清除格式"
          className="tb-compact"
          onClick={() => runMenu(() => chain().unsetAllMarks().clearNodes().run())}
        >
          <Eraser />
        </ToolButton>
        <ToolButton
          label="高亮"
          className="tb-compact"
          active={state.highlight}
          data-trigger="tb-menu"
          onClick={() => toggleMenu('highlight')}
        >
          <Highlighter />
        </ToolButton>
        <ToolButton
          label="文字颜色"
          className="tb-compact"
          active={state.textColor}
          data-trigger="tb-menu"
          onClick={() => toggleMenu('color')}
        >
          <Type />
        </ToolButton>
        <ToolButton
          label={state.inTable ? '表格（编辑当前表格）' : '插入表格'}
          className="tb-compact"
          data-trigger="tb-menu"
          onClick={() => toggleMenu('table')}
        >
          <TableIcon />
        </ToolButton>
        <ToolButton
          label="对齐"
          className="tb-compact"
          data-trigger="tb-menu"
          onClick={() => toggleMenu('align')}
        >
          {state.align === 'center' ? <AlignCenter /> : state.align === 'right' ? <AlignRight /> : <AlignLeft />}
        </ToolButton>
        <ToolButton
          label="更多格式"
          active={menu === 'more'}
          data-trigger="tb-menu"
          onClick={() => toggleMenu('more')}
        >
          <Ellipsis />
        </ToolButton>
      </div>
      <span className="tb-spacer" />
      <span className="save-state" data-state={saveState}>{saveState}</span>

      {menu === 'more' && (
        <div ref={popoverRef} className="overlay-panel toolbar-popover more-popover" role="menu">
          <button type="button" className="menu-row" onClick={() => { onMenu(null); onOpenInsert() }}>
            <Plus />插入内容…
          </button>
          <button
            type="button"
            className="menu-row"
            onClick={() => runMenu(() => chain().toggleUnderline().run())}
          >
            <UnderlineIcon />下划线
          </button>
          <button
            type="button"
            className="menu-row"
            onClick={() => runMenu(() => chain().toggleStrike().run())}
          >
            <Strikethrough />删除线
          </button>
          <button
            type="button"
            className="menu-row"
            onClick={() => runMenu(() => chain().toggleCode().run())}
          >
            <Code />行内代码
          </button>
          <button
            type="button"
            className="menu-row"
            onClick={() => runMenu(() => chain().toggleCodeBlock().run())}
          >
            <CodeXml />代码块
          </button>
          <button
            type="button"
            className="menu-row"
            onClick={() => runMenu(() => chain().setHorizontalRule().run())}
          >
            <Minus />分隔线
          </button>
          <button
            type="button"
            className="menu-row"
            onClick={() => runMenu(() => chain().unsetAllMarks().clearNodes().run())}
          >
            <Eraser />清除格式
          </button>
          <button
            type="button"
            className="menu-row"
            onClick={() => { onMenu(null); onEditLink() }}
          >
            <Link2 />链接
          </button>
          <button
            type="button"
            className="menu-row"
            onClick={() => { onMenu(null); onPickImages() }}
          >
            <ImagePlus />插入图片
          </button>
          <button
            type="button"
            className="menu-row"
            disabled={!state.canUndo}
            onClick={() => runMenu(() => chain().undo().run())}
          >
            <Undo2 />撤销
          </button>
          <button
            type="button"
            className="menu-row"
            disabled={!state.canRedo}
            onClick={() => runMenu(() => chain().redo().run())}
          >
            <Redo2 />重做
          </button>
          <div className="menu-separator" />
          <button type="button" className="menu-row" onClick={() => onMenu('highlight')}>
            <Highlighter />高亮<span className="menu-arrow">›</span>
          </button>
          <button type="button" className="menu-row" onClick={() => onMenu('color')}>
            <Type />文字颜色<span className="menu-arrow">›</span>
          </button>
          <button type="button" className="menu-row" onClick={() => onMenu('table')}>
            <TableIcon />表格<span className="menu-arrow">›</span>
          </button>
          <button type="button" className="menu-row" onClick={() => onMenu('align')}>
            <AlignLeft />对齐<span className="menu-arrow">›</span>
          </button>
        </div>
      )}

      {menu === 'highlight' && (
        <div ref={popoverRef} className="overlay-panel toolbar-popover paint-popover" role="menu">
          {HIGHLIGHT_COLORS.map(entry => (
            <button
              key={entry.label}
              type="button"
              className="menu-row"
              onClick={() => runMenu(() => {
                if (entry.value === 'transparent') chain().unsetHighlight().run()
                else chain().setHighlight({ color: entry.value }).run()
              })}
            >
              <span
                className="swatch"
                data-transparent={entry.value === 'transparent' || undefined}
                style={{ backgroundColor: entry.value === 'transparent' ? 'transparent' : entry.value }}
              />
              {entry.label}
            </button>
          ))}
        </div>
      )}

      {menu === 'color' && (
        <div ref={popoverRef} className="overlay-panel toolbar-popover paint-popover" role="menu">
          <button type="button" className="menu-row" onClick={() => runMenu(() => chain().unsetColor().run())}>
            <span className="swatch swatch-default" />默认文字颜色
          </button>
          <div className="menu-separator" />
          {TEXT_COLORS.map(entry => (
            <button
              key={entry.value}
              type="button"
              className="menu-row"
              onClick={() => runMenu(() => chain().setColor(entry.value).run())}
            >
              <span className="swatch" style={{ backgroundColor: entry.value }} />{entry.label}
            </button>
          ))}
        </div>
      )}

      {menu === 'table' && (
        <div ref={popoverRef} className="overlay-panel toolbar-popover table-popover" role="menu">
          <button
            type="button"
            className="menu-row"
            onClick={() => runMenu(() => chain().insertTable({ rows: 3, cols: 3, withHeaderRow: true }).run())}
          >
            插入 3×3 表格
          </button>
          <div className="menu-separator" />
          <button
            type="button"
            className="menu-row"
            disabled={!state.inTable}
            onClick={() => runMenu(() => chain().addRowAfter().run())}
          >
            下方插入行
          </button>
          <button
            type="button"
            className="menu-row"
            disabled={!state.inTable}
            onClick={() => runMenu(() => chain().addColumnAfter().run())}
          >
            右侧插入列
          </button>
          <button
            type="button"
            className="menu-row"
            disabled={!state.inTable}
            onClick={() => runMenu(() => chain().toggleHeaderRow().run())}
          >
            切换表头
          </button>
          <div className="menu-separator" />
          <button
            type="button"
            className="menu-row"
            disabled={!state.inTable}
            onClick={() => runMenu(() => chain().deleteRow().run())}
          >
            删除当前行
          </button>
          <button
            type="button"
            className="menu-row"
            disabled={!state.inTable}
            onClick={() => runMenu(() => chain().deleteColumn().run())}
          >
            删除当前列
          </button>
          <button
            type="button"
            className="menu-row"
            disabled={!state.inTable}
            onClick={() => runMenu(() => chain().deleteTable().run())}
          >
            删除表格
          </button>
        </div>
      )}

      {menu === 'align' && (
        <div ref={popoverRef} className="overlay-panel toolbar-popover align-popover" role="menu">
          {ALIGNMENTS.map(({ value, label, Icon }) => (
            <button
              key={value}
              type="button"
              className="menu-row"
              data-current={state.align === value || undefined}
              onClick={() => runMenu(() => chain().setTextAlign(value).run())}
            >
              <Icon />{label}
            </button>
          ))}
        </div>
      )}
    </footer>
  )
}