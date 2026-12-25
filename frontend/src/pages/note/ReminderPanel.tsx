import { useRef, useState } from 'react'
import { X } from 'lucide-react'
import type { NoteDto } from '../../bridge/types'
import { toLocalDateTimeInput, useOutsideDismiss } from './utils'

type ReminderPanelProps = {
  note: NoteDto
  onSet: (iso: string) => void
  onClear: () => void
  onClose: () => void
}

function defaultTarget(reminderAt: string): Date {
  const parsed = new Date(reminderAt)
  if (!Number.isNaN(parsed.getTime()) && parsed.getTime() > Date.now()) return parsed
  return new Date(Date.now() + 15 * 60_000)
}

function tomorrowMorning(): Date {
  const date = new Date()
  date.setDate(date.getDate() + 1)
  date.setHours(9, 0, 0, 0)
  return date
}

export function ReminderPanel({ note, onSet, onClear, onClose }: ReminderPanelProps) {
  const panelRef = useRef<HTMLDivElement>(null)
  const [value, setValue] = useState(() => toLocalDateTimeInput(defaultTarget(note.reminderAt)))
  useOutsideDismiss(panelRef, true, onClose, '[data-trigger="reminder"]')

  const presets = [
    { label: '15 分钟后', create: () => new Date(Date.now() + 15 * 60_000) },
    { label: '1 小时后', create: () => new Date(Date.now() + 60 * 60_000) },
    { label: '明天 9 点', create: tomorrowMorning },
  ]

  function submit(event: React.FormEvent) {
    event.preventDefault()
    const target = new Date(value)
    if (Number.isNaN(target.getTime())) return
    // A past time would fire immediately; keep at least one minute.
    const effective = target.getTime() <= Date.now() ? new Date(Date.now() + 60_000) : target
    onSet(effective.toISOString())
  }

  return (
    <div ref={panelRef} className="overlay-panel reminder-panel" role="dialog" aria-label="设置提醒">
      <div className="reminder-presets">
        {presets.map(preset => (
          <button
            key={preset.label}
            type="button"
            onClick={() => setValue(toLocalDateTimeInput(preset.create()))}
          >
            {preset.label}
          </button>
        ))}
        <button type="button" className="icon-plain" title="关闭" aria-label="关闭" onClick={onClose}><X /></button>
      </div>
      <form className="reminder-input-row" onSubmit={submit}>
        <input
          type="datetime-local"
          aria-label="提醒时间"
          value={value}
          min={toLocalDateTimeInput(new Date())}
          onChange={event => setValue(event.target.value)}
        />
        <button type="submit" className="primary-button">设置</button>
      </form>
      <div className="reminder-footer">
        <button type="button" className="text-link" onClick={onClear}>清除提醒</button>
        <button type="button" className="plain-button" onClick={onClose}>关闭</button>
      </div>
    </div>
  )
}