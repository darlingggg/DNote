import { useRef, useState } from 'react'
import { SlidersHorizontal } from 'lucide-react'
import {
  NOTE_COLOR_NAMES, NOTE_FONT_POINT_SIZE_MAX, NOTE_FONT_POINT_SIZE_MIN, NOTE_OPACITY_MIN, NOTE_PALETTES,
} from '../../theme'
import type { NoteDto } from '../../bridge/types'
import { NOTE_COLOR_LABELS, useOutsideDismiss } from './utils'

type AppearancePanelProps = {
  note: NoteDto
  defaultFontFamily: string
  editing: boolean
  onClose: () => void
  onColor: (color: number, customColor: string) => void
  onOpacity: (percent: number) => void
  onFontFamily: (family: string) => void
  onFontSize: (size: number) => void
  onToggleEditing: () => void
}

const FONT_SIZES = Array.from(
  { length: NOTE_FONT_POINT_SIZE_MAX - NOTE_FONT_POINT_SIZE_MIN + 1 },
  (_, index) => NOTE_FONT_POINT_SIZE_MIN + index,
)
const HEX_COLOR = /^#[0-9a-f]{6}$/i

export function AppearancePanel({
  note, defaultFontFamily, editing, onClose, onColor, onOpacity, onFontFamily, onFontSize, onToggleEditing,
}: AppearancePanelProps) {
  const panelRef = useRef<HTMLDivElement>(null)
  const [colorInput, setColorInput] = useState(note.customColor)
  const [fontInput, setFontInput] = useState(note.fontFamily)
  useOutsideDismiss(panelRef, true, onClose, '[data-trigger="appearance"]')

  const opacityPercent = Math.round(note.opacity * 100)
  const validColor = HEX_COLOR.test(colorInput.trim())

  function applyCustomColor() {
    if (!validColor) return
    const value = colorInput.trim().toUpperCase()
    setColorInput(value)
    onColor(note.color, value)
  }

  return (
    <div ref={panelRef} className="overlay-panel appearance-panel" role="dialog" aria-label="外观与编辑">
      <div className="overlay-section">
        <div className="overlay-label">便签颜色</div>
        <div className="appearance-swatches">
          {NOTE_COLOR_NAMES.map((name, index) => (
            <button
              key={name}
              type="button"
              className="color-dot"
              style={{ backgroundColor: NOTE_PALETTES[name].paper }}
              data-active={!note.customColor && note.color === index}
              title={NOTE_COLOR_LABELS[index]}
              aria-label={`便签颜色 · ${NOTE_COLOR_LABELS[index]}`}
              onClick={() => { setColorInput(''); onColor(index, '') }}
            />
          ))}
        </div>
        <form className="inline-form" onSubmit={event => { event.preventDefault(); applyCustomColor() }}>
          <input
            aria-label="自定义颜色"
            placeholder="#RRGGBB"
            maxLength={7}
            value={colorInput}
            onChange={event => setColorInput(event.target.value)}
          />
          <button type="submit" disabled={!validColor}>应用</button>
        </form>
      </div>

      <div className="overlay-section">
        <label className="overlay-label" htmlFor="note-opacity">
          <SlidersHorizontal />透明度 <output>{opacityPercent}%</output>
        </label>
        <input
          id="note-opacity"
          type="range"
          min={Math.round(NOTE_OPACITY_MIN * 100)}
          max={100}
          value={opacityPercent}
          aria-label="透明度"
          onChange={event => onOpacity(Number(event.target.value))}
        />
      </div>

      <div className="overlay-section">
        <label className="overlay-row" htmlFor="note-font-size">
          <span>字号</span>
          <select
            id="note-font-size"
            aria-label="字号"
            value={note.fontPointSize}
            onChange={event => onFontSize(Number(event.target.value))}
          >
            {FONT_SIZES.map(size => <option key={size} value={size}>{size} pt</option>)}
          </select>
        </label>
      </div>

      <div className="overlay-section">
        <div className="overlay-label">便签字体</div>
        <form className="inline-form" onSubmit={event => { event.preventDefault(); onFontFamily(fontInput) }}>
          <input
            aria-label="便签字体"
            placeholder={defaultFontFamily || '默认字体'}
            value={fontInput}
            onChange={event => setFontInput(event.target.value)}
          />
          <button type="submit">应用</button>
        </form>
        {note.fontFamily && (
          <button type="button" className="text-link" onClick={() => { setFontInput(''); onFontFamily('') }}>
            恢复默认字体
          </button>
        )}
      </div>

      <div className="overlay-section">
        <button
          type="button"
          className="edit-mode-button"
          onClick={() => { onToggleEditing(); onClose() }}
        >
          {editing ? '退出编辑' : '进入编辑'}
        </button>
      </div>
    </div>
  )
}