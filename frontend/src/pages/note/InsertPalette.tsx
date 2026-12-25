import { useEffect, useRef } from 'react'
import { filterSlashCommands, type SlashCommand } from './slashCommands'
import { clamp, useOutsideDismiss } from './utils'

export type PaletteAnchor = { left: number; right: number; top: number; bottom: number }

export type PaletteState = {
  mode: 'slash' | 'manual'
  start: number
  end: number
  filter: string
  anchor: PaletteAnchor
  active: number
}

type InsertPaletteProps = {
  palette: PaletteState
  onFilter: (value: string) => void
  onActive: (index: number) => void
  onSelect: (command: SlashCommand) => void
  onClose: () => void
}

const MENU_WIDTH = 268
const ROW_HEIGHT = 34
const MAX_VISIBLE_ROWS = 8

export function InsertPalette({ palette, onFilter, onActive, onSelect, onClose }: InsertPaletteProps) {
  const panelRef = useRef<HTMLDivElement>(null)
  const inputRef = useRef<HTMLInputElement>(null)
  const rowRefs = useRef<(HTMLButtonElement | null)[]>([])
  useOutsideDismiss(panelRef, true, onClose)

  const matches = filterSlashCommands(palette.filter)
  const active = matches.length ? clamp(palette.active, 0, matches.length - 1) : 0

  useEffect(() => {
    if (palette.mode === 'manual') inputRef.current?.focus()
  }, [palette.mode])

  useEffect(() => {
    rowRefs.current[active]?.scrollIntoView?.({ block: 'nearest' })
  }, [active])

  const rows = Math.min(matches.length || 1, MAX_VISIBLE_ROWS)
  const height = rows * ROW_HEIGHT + 12 + (palette.mode === 'manual' ? 42 : 0)
  const viewportWidth = window.innerWidth
  const viewportHeight = window.innerHeight
  const left = clamp(
    palette.anchor.left + MENU_WIDTH > viewportWidth - 8 ? viewportWidth - MENU_WIDTH - 8 : palette.anchor.left,
    8,
    Math.max(8, viewportWidth - MENU_WIDTH - 8),
  )
  let top = palette.anchor.bottom + 4
  if (top + height > viewportHeight - 8) top = palette.anchor.top - height - 4
  top = Math.max(8, top)

  function handleInputKeyDown(event: React.KeyboardEvent<HTMLInputElement>) {
    if (event.key === 'ArrowDown' || event.key === 'ArrowUp') {
      event.preventDefault()
      if (!matches.length) return
      const delta = event.key === 'ArrowDown' ? 1 : -1
      onActive((active + delta + matches.length) % matches.length)
    } else if (event.key === 'Enter') {
      event.preventDefault()
      if (matches[active]) onSelect(matches[active])
    } else if (event.key === 'Escape') {
      event.preventDefault()
      event.stopPropagation()
      onClose()
    }
  }

  return (
    <div
      ref={panelRef}
      className="insert-palette"
      style={{ left, top, width: MENU_WIDTH }}
      role="listbox"
      aria-label="插入内容"
    >
      {palette.mode === 'manual' && (
        <input
          ref={inputRef}
          className="palette-search"
          type="search"
          aria-label="搜索插入内容"
          placeholder="搜索插入内容"
          value={palette.filter}
          onChange={event => onFilter(event.target.value)}
          onKeyDown={handleInputKeyDown}
        />
      )}
      <div className="palette-list">
        {matches.map((command, index) => (
          <button
            key={command.id}
            ref={element => { rowRefs.current[index] = element }}
            type="button"
            className="palette-row"
            role="option"
            aria-selected={index === active}
            data-active={index === active}
            onMouseEnter={() => onActive(index)}
            onMouseDown={event => event.preventDefault()}
            onClick={() => onSelect(command)}
          >
            <span>{command.title}</span>
            {command.hint && <span className="palette-hint">/{command.hint}</span>}
          </button>
        ))}
        {!matches.length && (
          <div className="palette-empty">{palette.mode === 'manual' ? '没有匹配的命令' : ''}</div>
        )}
      </div>
    </div>
  )
}