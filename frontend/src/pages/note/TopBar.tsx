import type { MouseEvent as ReactMouseEvent, PointerEvent as ReactPointerEvent } from 'react'
import {
  Bell, CheckCircle2, ChevronDown, ClipboardCopy, EyeOff, Grip, Palette, Pin, PinOff, Plus,
} from 'lucide-react'
import {
  NOTE_COLOR_NAMES, NOTE_PALETTES,
} from '../../theme'
import type { NoteDto } from '../../bridge/types'
import { ToolButton } from './ui'
import { NOTE_COLOR_LABELS } from './utils'

type TopBarProps = {
  note: NoteDto
  appearanceOpen: boolean
  onMove: () => void
  onColor: (color: number) => void
  onToggleAppearance: () => void
  onCopyMarkdown: () => void
  onNewNote: () => void
  onTogglePin: () => void
  onToggleReminder: () => void
  onHide: () => void
  onStore: () => void
  onCollapse: () => void
}

export function TopBar({
  note, appearanceOpen, onMove, onColor, onToggleAppearance, onCopyMarkdown,
  onNewNote, onTogglePin, onToggleReminder, onHide, onStore, onCollapse,
}: TopBarProps) {
  function handlePointerDown(event: ReactPointerEvent<HTMLElement>) {
    if (event.button !== 0) return
    const target = event.target as Element | null
    if (target?.closest('button, input, select, a')) return
    event.preventDefault()
    onMove()
  }

  function keepEditorFocus(event: ReactMouseEvent<HTMLElement>) {
    if ((event.target as Element | null)?.closest('button')) event.preventDefault()
  }

  return (
    <header className="note-topbar" onPointerDown={handlePointerDown} onMouseDown={keepEditorFocus}>
      <div className="drag-handle" title="拖动便签"><Grip /></div>
      <div className="topbar-colors" role="group" aria-label="便签颜色">
        {NOTE_COLOR_NAMES.map((name, index) => (
          <button
            key={name}
            type="button"
            className="color-dot"
            style={{ backgroundColor: NOTE_PALETTES[name].paper }}
            data-active={!note.customColor && note.color === index}
            title={NOTE_COLOR_LABELS[index]}
            aria-label={`便签颜色 · ${NOTE_COLOR_LABELS[index]}`}
            onClick={() => onColor(index)}
          />
        ))}
      </div>
      <div className="topbar-spacer" />
      <ToolButton label="外观与编辑" active={appearanceOpen} data-trigger="appearance" onClick={onToggleAppearance}>
        <Palette />
      </ToolButton>
      <ToolButton label="复制为 Markdown" onClick={onCopyMarkdown}><ClipboardCopy /></ToolButton>
      <ToolButton label="新建便签" onClick={onNewNote}><Plus /></ToolButton>
      <ToolButton
        label={note.pinned ? '取消置顶' : '置顶'}
        active={note.pinned}
        onClick={onTogglePin}
      >
        {note.pinned ? <Pin /> : <PinOff />}
      </ToolButton>
      <ToolButton
        label={note.reminderAt ? '修改提醒' : '设置提醒'}
        active={!!note.reminderAt}
        data-trigger="reminder"
        onClick={onToggleReminder}
      >
        <Bell />
      </ToolButton>
      <ToolButton label="暂时收起" onClick={onHide}><EyeOff /></ToolButton>
      <ToolButton label="入库" onClick={onStore}><CheckCircle2 /></ToolButton>
      <ToolButton label="收起" onClick={onCollapse}><ChevronDown /></ToolButton>
    </header>
  )
}