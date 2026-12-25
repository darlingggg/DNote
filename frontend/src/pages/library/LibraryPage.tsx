import { useEffect, useMemo, useState } from 'react'
import type { PointerEvent as ReactPointerEvent } from 'react'
import { Folder, Inbox, Library, Trash2, X } from 'lucide-react'
import { getBridge } from '../../bridge/client'
import type {
  Bridge, LibraryState, NoteDto, NotesPayload, NoteUpdatedPayload,
} from '../../bridge/types'
import { notePalette } from '../../theme'
import {
  buildFolderTree,
  displayTitle,
  filterNotes,
  hasFolder,
  normalizeLocation,
  noteTimeText,
  type FolderNode,
  type LibrarySelection,
} from './libraryModel'
import './LibraryPage.css'

function FolderTree({
  folders,
  depth,
  selection,
  onSelect,
}: {
  folders: FolderNode[]
  depth: number
  selection: LibrarySelection
  onSelect: (selection: LibrarySelection) => void
}) {
  return (
    <>
      {folders.map(folder => {
        const active = selection.kind === 'folder' && selection.path === folder.path
        return (
          <div key={folder.path}>
            <button
              type="button"
              className={`library-folder-item${active ? ' active' : ''}`}
              style={{ paddingLeft: 12 + depth * 16 }}
              onClick={() => onSelect({ kind: 'folder', path: folder.path })}
            >
              <Folder className="library-folder-icon" />
              <span className="library-folder-name">{folder.name}</span>
              <span className="library-count">{folder.count}</span>
            </button>
            <FolderTree
              folders={folder.children}
              depth={depth + 1}
              selection={selection}
              onSelect={onSelect}
            />
          </div>
        )
      })}
    </>
  )
}

function NoteBadges({ note }: { note: NoteDto }) {
  return (
    <>
      {note.inLibrary && <span className="library-badge library-badge-stored">已入库</span>}
      {note.dockEdge && <span className="library-badge library-badge-docked">胶囊</span>}
      {note.hidden && <span className="library-badge library-badge-hidden">隐藏</span>}
    </>
  )
}

export default function LibraryPage() {
  const [bridge, setBridge] = useState<Bridge | null>(null)
  const [notes, setNotes] = useState<NoteDto[]>([])
  const [selection, setSelection] = useState<LibrarySelection>({ kind: 'all' })

  useEffect(() => {
    let active = true
    const subscriptions: (() => void)[] = []
    getBridge().then(async connected => {
      if (!active) return
      setBridge(connected)
      subscriptions.push(connected.on<NotesPayload>('notes', payload => {
        if (active) setNotes(payload.notes)
      }))
      subscriptions.push(connected.on<NoteUpdatedPayload>('noteUpdated', payload => {
        if (!active) return
        const updated = payload.note
        setNotes(current => {
          const index = current.findIndex(note => note.id === updated.id)
          if (index < 0) return [...current, updated]
          const next = current.slice()
          next[index] = updated
          return next
        })
      }))
      try {
        const state = await connected.request<LibraryState>('getState')
        if (active) setNotes(state.notes)
      } catch {
        // Keep the current notes if the initial state request fails.
      }
    })
    return () => {
      active = false
      subscriptions.forEach(unsubscribe => unsubscribe())
    }
  }, [])

  const summary = useMemo(() => buildFolderTree(notes), [notes])
  const effectiveSelection = useMemo<LibrarySelection>(() => {
    if (selection.kind === 'folder' && !hasFolder(summary.folders, selection.path)) {
      return { kind: 'all' }
    }
    return selection
  }, [selection, summary])
  const visibleNotes = useMemo(
    () => filterNotes(notes, effectiveSelection),
    [notes, effectiveSelection],
  )

  const send = (method: string, params?: Record<string, unknown>) => {
    if (!bridge) return
    void bridge.request(method, params).catch(() => {})
  }

  const beginMove = (event: ReactPointerEvent<HTMLElement>) => {
    if (event.button !== 0) return
    const target = event.target as Element | null
    if (target?.closest('button, input, select, textarea, a')) return
    event.preventDefault()
    send('beginMove')
  }

  const emptyText = notes.length === 0 ? '暂无便签' : '该文件夹暂无便签'

  return (
    <div className="library-page" data-page="library">
      <header className="library-header" onPointerDown={beginMove}>
        <div>
          <div className="library-title-row">
            <h1>便签库</h1>
            <span className="library-total">{notes.length} 张</span>
          </div>
          <p className="library-subtitle">所有便签按文件夹整理，收起仅临时挂入胶囊方便取用。</p>
        </div>
        <button
          type="button"
          className="library-close"
          aria-label="关闭"
          title="关闭"
          onClick={() => send('close')}
        >
          <X />
        </button>
      </header>

      <div className="library-content">
        <nav className="library-sidebar" aria-label="便签文件夹">
          <button
            type="button"
            className={`library-folder-item${effectiveSelection.kind === 'all' ? ' active' : ''}`}
            onClick={() => setSelection({ kind: 'all' })}
          >
            <Library className="library-folder-icon" />
            <span className="library-folder-name">全部便签</span>
            <span className="library-count">{summary.total}</span>
          </button>
          <FolderTree
            folders={summary.folders}
            depth={0}
            selection={effectiveSelection}
            onSelect={setSelection}
          />
          {summary.unclassified > 0 && (
            <button
              type="button"
              className={`library-folder-item${effectiveSelection.kind === 'unclassified' ? ' active' : ''}`}
              onClick={() => setSelection({ kind: 'unclassified' })}
            >
              <Inbox className="library-folder-icon" />
              <span className="library-folder-name">未分类</span>
              <span className="library-count">{summary.unclassified}</span>
            </button>
          )}
        </nav>

        <section className="library-list" aria-label="便签列表">
          {visibleNotes.length === 0 ? (
            <div className="library-empty">{emptyText}</div>
          ) : (
            visibleNotes.map(note => {
              const title = displayTitle(note.plainText)
              const time = noteTimeText(note)
              const location = normalizeLocation(note.location)
              const dotColor = notePalette(note.color, note.customColor).paper
              return (
                <article className="library-row" key={note.id}>
                  <span
                    className="library-dot"
                    style={{ backgroundColor: dotColor }}
                    aria-hidden="true"
                  />
                  <div className="library-row-text">
                    <div className="library-row-title" title={title}>{title}</div>
                    <div className="library-row-meta">
                      <span className={`library-location${location ? '' : ' unclassified'}`}>
                        {location || '未分类'}
                      </span>
                      {time && <span className="library-time">{time}</span>}
                      <NoteBadges note={note} />
                    </div>
                  </div>
                  <button
                    type="button"
                    className="library-view"
                    title="查看便签（仍保存在便签库）"
                    onClick={() => send('view', { id: note.id })}
                  >
                    查看
                  </button>
                  <button
                    type="button"
                    className="library-delete"
                    aria-label="永久删除"
                    title="永久删除"
                    onClick={() => send('delete', { id: note.id })}
                  >
                    <Trash2 />
                  </button>
                </article>
              )
            })
          )}
        </section>
      </div>
    </div>
  )
}
