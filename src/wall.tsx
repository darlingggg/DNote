import { useEffect, useState } from 'react'
import { invoke } from '@tauri-apps/api/core'
import { listen } from '@tauri-apps/api/event'
import { Archive, CircleCheck } from 'lucide-react'
import { customColorStyle, errorText } from './api'
import type { Note, TaskProgress } from './api'
import { ArchivedNote } from './library'
import { Panel } from './ui'

type WallNote = Pick<Note, 'id' | 'title' | 'color' | 'customColor'> & {
  archivedAt: number
  snippet: string
  tasks: TaskProgress
}

const dateLabel = new Intl.DateTimeFormat('zh-CN', { month: 'long', day: 'numeric', weekday: 'short' })
const timeLabel = new Intl.DateTimeFormat('zh-CN', { hour: '2-digit', minute: '2-digit' })

function midnight() {
  const day = new Date()
  return day.setHours(0, 0, 0, 0)
}

export function TodayWall() {
  const [start, setStart] = useState(midnight)
  const [notes, setNotes] = useState<WallNote[]>()
  const [error, setError] = useState('')
  const [openId, setOpenId] = useState<string>()
  useEffect(() => {
    const updateDay = () => setStart(midnight())
    const timer = setInterval(updateDay, 60_000)
    window.addEventListener('focus', updateDay)
    return () => { clearInterval(timer); window.removeEventListener('focus', updateDay) }
  }, [])

  useEffect(() => {
    let active = true
    let generation = 0
    const end = new Date(start)
    end.setDate(end.getDate() + 1)
    const load = () => {
      const request = ++generation
      void invoke<WallNote[]>('notes_archived_between', { start, end: end.getTime() }).then(notes => {
        if (active && request === generation) { setNotes(notes); setError('') }
      }).catch(error => { if (active) setError(errorText(error)) })
    }
    setNotes(undefined)
    const listener = listen('desktop-changed', load)
    void listener.then(load)
    return () => { active = false; void listener.then(stop => stop()) }
  }, [start])

  if (openId) return <ArchivedNote key={openId} id={openId} back={() => setOpenId(undefined)} />
  const tasksDone = notes?.reduce((count, note) => count + note.tasks.done, 0) ?? 0
  return <Panel title="今日便签墙">
    <div className="panel-body today-wall" aria-busy={!notes && !error}>
      <header className="wall-header">
        <span>{dateLabel.format(start)}</span>
        {notes && <span>已归档 {notes.length} 张{tasksDone > 0 ? ` · 完成 ${tasksDone} 项待办` : ''}</span>}
      </header>
      {error && <p className="error" role="alert">{error}</p>}
      {notes?.length === 0 && <div className="empty-archive"><Archive /><strong>今天还没有归档便签</strong><p>今天完成并归档的便签会出现在这里。</p></div>}
      {notes && notes.length > 0 && <div className="wall-grid">
        {notes.map(note => <button className="wall-card" key={note.id} data-color={note.color} style={customColorStyle(note.customColor)}
          onClick={() => setOpenId(note.id)}>
          <strong>{note.title || note.snippet || '空白便签'}</strong>
          {note.title && note.snippet && <span className="wall-snippet">{note.snippet}</span>}
          <span className="wall-card-footer">
            <time dateTime={new Date(note.archivedAt).toISOString()}>{timeLabel.format(note.archivedAt)}</time>
            {note.tasks.total > 0 && <span aria-label={`已完成 ${note.tasks.done}/${note.tasks.total}`}><CircleCheck />{note.tasks.done}/{note.tasks.total}</span>}
          </span>
        </button>)}
      </div>}
    </div>
  </Panel>
}
