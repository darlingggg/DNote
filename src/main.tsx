import { useEffect, useState } from 'react'
import { createRoot } from 'react-dom/client'
import { invoke, isTauri } from '@tauri-apps/api/core'
import { getCurrentWindow } from '@tauri-apps/api/window'
import { errorText } from './api'
import type { Note } from './api'
import { DockPreview, DockRail } from './dock'
import { DeleteZone } from './delete-zone'
import { StickyNote } from './note'
import { AboutPanel, ArchivePanel, ErrorPanel, SettingsPanel, UndoPopup } from './panels'
import { TrayMenu } from './tray-menu'
import { SearchPanel } from './library'
import { TemplatePanel } from './templates'
import { TodayWall } from './wall'
import './style.css'
import { Tooltips } from './ui'

function NoteWindow({ id }: { id: string }) {
  const [note, setNote] = useState<Note>()
  const [error, setError] = useState('')
  useEffect(() => {
    void invoke<Note>('get_note', { id }).then(setNote).catch(error => {
      setError(errorText(error))
      void invoke('ready', { focus: true })
    })
  }, [id])
  return note ? <StickyNote initial={note} /> : error ? <ErrorPanel error={error} /> : null
}

function App() {
  if (!isTauri()) return <div className="browser-message">请通过「DNote 便签」Windows 应用打开便签。</div>
  const label = getCurrentWindow().label
  if (label === 'tray-menu') return <TrayMenu />
  if (label === 'delete-zone') return <DeleteZone />
  if (label.startsWith('note-')) return <NoteWindow id={label.slice(5)} />
  if (label === 'dock-preview') return <DockPreview />
  if (label.startsWith('dock-')) return <DockRail />
  if (label.startsWith('undo-')) return <UndoPopup id={label.slice(5)} />
  if (label === 'archive') return <ArchivePanel />
  if (label === 'search') return <SearchPanel />
  if (label === 'templates') return <TemplatePanel />
  if (label === 'today') return <TodayWall />
  if (label === 'settings') return <SettingsPanel />
  return <AboutPanel />
}

createRoot(document.getElementById('root')!).render(<><App /><Tooltips /></>)
