import { useEffect, useRef, useState } from 'react'
import { invoke } from '@tauri-apps/api/core'
import { listen } from '@tauri-apps/api/event'
import { getCurrentWindow } from '@tauri-apps/api/window'
import { EditorContent, useEditor } from '@tiptap/react'
import { Archive, ChevronRight, RotateCcw, Search, X } from 'lucide-react'
import { customColorStyle, errorText, formatDate, noteAction, openLink } from './api'
import type { Note } from './api'
import { extensions, linkHref } from './editor'
import { Panel, ToolButton } from './ui'

type Scope = 'all' | 'active' | 'archived'
type SearchResult = Pick<Note, 'id' | 'title' | 'color' | 'customColor' | 'archivedAt'> & { snippet: string }
const scopes: [Scope, string][] = [['all', '全部'], ['active', '使用中'], ['archived', '已归档']]
const readerExtensions = extensions(() => {}, () => {})

export function ArchivedNote({ id, back }: { id: string; back: () => void }) {
  const [note, setNote] = useState<Note>()
  const [error, setError] = useState('')
  const [restoring, setRestoring] = useState(false)
  useEffect(() => {
    let active = true
    void invoke<Note>('get_note', { id }).then(note => { if (active) setNote(note) }).catch(error => {
      if (active) setError(errorText(error))
    })
    return () => { active = false }
  }, [id])

  const editor = useEditor({
    extensions: readerExtensions,
    content: note?.doc,
    editable: false,
    editorProps: {
      attributes: { 'aria-label': '便签正文', role: 'document' },
      handleClick: (_view, _pos, event) => {
        const element = (event.target as Element | null)?.closest('a[href]')
        if (!element) return false
        event.preventDefault()
        const href = linkHref(element.getAttribute('href') || '')
        if (href) void openLink(href).catch(error => setError(errorText(error)))
        return true
      },
    },
  }, [note])

  async function restore() {
    setRestoring(true)
    try {
      await noteAction(id, 'restore')
      await getCurrentWindow().close()
    } catch (error) { setError(errorText(error)); setRestoring(false) }
  }

  return <Panel title="归档便签" back={back}>
    <div className="panel-body library-body">
      {note && <article className="archive-reader" data-color={note.color} style={customColorStyle(note.customColor)}>
        <header><strong>{note.title || '便签'}</strong>{note.archivedAt && <small>{formatDate(note.archivedAt)}</small>}</header>
        <EditorContent editor={editor} />
      </article>}
      {error && <p className="error" role="alert">{error}</p>}
    </div>
    {note && <footer className="library-footer"><button className="primary library-action" disabled={restoring} onClick={() => void restore()}>
      <RotateCcw />恢复到桌面
    </button></footer>}
  </Panel>
}

export function SearchPanel() {
  const [query, setQuery] = useState('')
  const [scope, setScope] = useState<Scope>('all')
  const [snapshot, setSnapshot] = useState<{ query: string; scope: Scope; items: SearchResult[] }>()
  const [cursor, setCursor] = useState(0)
  const [openId, setOpenId] = useState<string>()
  const [error, setError] = useState('')
  const [revision, setRevision] = useState(0)
  const opening = useRef(false)
  const input = useRef<HTMLInputElement>(null)
  const list = useRef<HTMLDivElement>(null)
  const results = snapshot?.items
  const pending = snapshot?.query !== query || snapshot?.scope !== scope
  useEffect(() => {
    const refresh = () => setRevision(value => value + 1)
    const listeners = [listen('desktop-changed', refresh), listen('note-document-changed', refresh),
      listen('search-presented', () => { setOpenId(undefined); input.current?.focus() })]
    return () => { for (const listener of listeners) void listener.then(stop => stop()) }
  }, [])
  useEffect(() => {
    let current = true
    const pending = setTimeout(() => {
      void invoke<SearchResult[]>('search_notes', { query, scope }).then(items => {
        if (!current) return
        setSnapshot({ query, scope, items })
        setCursor(value => Math.min(value, Math.max(0, items.length - 1)))
        setError('')
      }).catch(error => { if (current) setError(errorText(error)) })
    }, query ? 90 : 0)
    return () => { current = false; clearTimeout(pending) }
  }, [query, scope, revision])

  useEffect(() => {
    if (!pending) list.current?.querySelector('[data-selected=true]')?.scrollIntoView({ block: 'nearest' })
  }, [cursor, pending])

  function changeQuery(value: string) {
    setQuery(value)
    setCursor(0)
    setError('')
  }

  async function open(note: SearchResult) {
    if (pending || opening.current) return
    if (note.archivedAt !== null) { setOpenId(note.id); return }
    opening.current = true
    try {
      await invoke('open_tray_note', { id: note.id })
      await getCurrentWindow().close()
    } catch (error) { setError(errorText(error)) }
    finally { opening.current = false }
  }

  if (openId) return <ArchivedNote key={openId} id={openId} back={() => setOpenId(undefined)} />
  return <Panel title="搜索便签">
    <div className="library-controls">
      <div className="library-search"><Search aria-hidden="true" />
        <input ref={input} type="search" autoFocus aria-label="搜索标题或正文" placeholder="搜索标题或正文" maxLength={200}
          value={query} onChange={event => changeQuery(event.target.value)}
          onKeyDown={event => {
            if (event.nativeEvent.isComposing || event.keyCode === 229) return
            if (event.key === 'Escape' && query) {
              event.preventDefault(); changeQuery('')
            } else if (!pending && results?.length && (event.key === 'ArrowDown' || event.key === 'ArrowUp')) {
              event.preventDefault()
              setCursor(value => Math.max(0, Math.min(results.length - 1, value + (event.key === 'ArrowDown' ? 1 : -1))))
            } else if (event.key === 'Enter' && results?.[cursor]) {
              event.preventDefault(); void open(results[cursor])
            }
          }} />
        {query && <ToolButton label="清空搜索" onClick={() => { changeQuery(''); input.current?.focus() }}><X /></ToolButton>}
      </div>
      <div className="library-segment" role="group" aria-label="便签范围">
        {scopes.map(([key, label]) => <button key={key} aria-pressed={scope === key}
          onMouseDown={event => { if (document.activeElement === input.current) event.preventDefault() }} onClick={() => {
          if (scope !== key) { setScope(key); setCursor(0); setError('') }
        }}>{label}</button>)}
      </div>
    </div>
    <div className="panel-body library-body" ref={list} aria-busy={pending && !error}>
      {error && <p className="error" role="alert">{error}</p>}
      {snapshot?.items.length === 0 && <div className="empty-archive"><Search /><strong>{snapshot.query.trim() ? '没有匹配的便签' : '暂无便签'}</strong></div>}
      {snapshot && snapshot.items.length > 0 && <div className="library-list">
        {snapshot.items.map((note, index) => <button className="library-row" key={note.id} data-selected={cursor === index} aria-disabled={pending || undefined}
          onPointerMove={() => { if (!pending) setCursor(index) }} onClick={() => void open(note)}>
          <span className="library-color" data-color={note.color} style={customColorStyle(note.customColor)} />
          <span className="library-row-text"><strong>{note.title || (!snapshot.query ? note.snippet : '') || '无标题便签'}</strong>
            {note.snippet && (note.title || snapshot.query) && <small>{note.snippet}</small>}</span>
          {note.archivedAt !== null ? <Archive aria-label="已归档" /> : <ChevronRight aria-hidden="true" />}
        </button>)}
      </div>}
    </div>
  </Panel>
}
