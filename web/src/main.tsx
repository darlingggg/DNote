import { createRoot } from 'react-dom/client'
import './shared/base.css'
import { host } from './bridge/host'
import { Tooltips } from './shared/ui'
import { StickyNote, type NoteData } from './note/StickyNote'
import { Library, type LibraryData } from './library/Library'
import { Settings, type SettingsData } from './settings/Settings'

const root = createRoot(document.getElementById('root')!)
host.connect((name, data) => {
  if (name !== 'init') {
    window.dispatchEvent(new CustomEvent('hostmessage', { detail: { name, data } }))
    return
  }
  const initial = data as unknown as NoteData | LibraryData | SettingsData
  const page = initial.page === 'library' ? <Library initial={initial} />
    : initial.page === 'settings' ? <Settings initial={initial} /> : <StickyNote initial={initial} />
  root.render(<>{page}<Tooltips /></>)
})
