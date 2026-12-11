import { useState } from 'react'
import { AlarmClock, BellOff, CalendarDays, Clock3, Sunrise } from 'lucide-react'
import { formatDate } from './api'

function tomorrow() {
  const date = new Date()
  date.setDate(date.getDate() + 1)
  date.setHours(9, 0, 0, 0)
  return date.getTime()
}

function localInput(timestamp: number) {
  const date = new Date(timestamp)
  return new Date(timestamp - date.getTimezoneOffset() * 60_000).toISOString().slice(0, 16)
}

export function Reminder({ at, fired, apply, close }: {
  at: number | null
  fired: boolean
  apply: (value: number | null) => void
  close: () => void
}) {
  const [custom, setCustom] = useState(false)
  const [value, setValue] = useState(localInput(at && at > Date.now() ? at : tomorrow()))
  const [error, setError] = useState('')
  return <div className="popover reminder-menu">
    <div className="popover-title"><AlarmClock />{fired ? '提醒已到' : at ? '编辑提醒' : '设置提醒'}</div>
    {at && <p className="reminder-current">{formatDate(at)}</p>}
    {custom ? <form className="reminder-form surface-content" onSubmit={event => {
      event.preventDefault()
      const at = new Date(value).getTime()
      if (!Number.isFinite(at) || at <= Date.now()) { setError('请选择未来的时间'); return }
      apply(at)
    }}>
      <input autoFocus type="datetime-local" aria-label="提醒日期和时间" required value={value}
        min={localInput(Date.now())} onChange={event => { setValue(event.target.value); setError('') }} />
      {error && <small className="error">{error}</small>}
      <div className="dialog-actions"><button type="button" onClick={close}>取消</button><button className="primary" type="submit">保存</button></div>
    </form> : <>
      <button className="menu-row" onClick={() => apply(Date.now() + 15 * 60_000)}><Clock3 />15 分钟后</button>
      <button className="menu-row" onClick={() => apply(Date.now() + 60 * 60_000)}><Clock3 />1 小时后</button>
      <button className="menu-row" onClick={() => apply(tomorrow())}><Sunrise />明天上午 9 点</button>
      <button className="menu-row" onClick={() => setCustom(true)}><CalendarDays />自定义时间…</button>
      {at && <button className="menu-row menu-danger" onClick={() => apply(null)}><BellOff />清除提醒</button>}
    </>}
  </div>
}
