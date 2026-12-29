import { useEffect, useMemo, useRef, useState } from 'react'
import { Archive, ChevronDown, ChevronRight, Folder, FolderOpen, Inbox, Layers, Search, StickyNote, Trash2, X } from 'lucide-react'
import { usePanel } from '../shared/panel'
import { host } from '../bridge/host'
import { useHorizontalDrag } from '../shared/gestures'
import { ToolButton } from '../shared/ui'
import './library.css'

type Row = { id: string; title: string; text: string; color: string; folder: string; updated: number; stored: boolean }
export interface LibraryData { page: 'library'; rows: Row[] }

type FolderNode = { title: string; path: string; count: number; children: Map<string, FolderNode> }
function folders(rows: Row[]) {
  const root: FolderNode = { title: '全部便签', path: '', count: rows.length, children: new Map() }
  for (const { folder } of rows) {
    let parent = root
    if (!folder) continue
    for (const title of folder.split('/')) {
      const path = parent.path ? parent.path + '/' + title : title
      const node: FolderNode = parent.children.get(title) || { title, path, count: 0, children: new Map() }
      node.count++
      parent.children.set(title, node)
      parent = node
    }
  }
  return root
}

function FolderList({ node, selected, select, depth = 0 }: {
  node: FolderNode; selected: string | null; select: (path: string) => void; depth?: number
}) {
  const [open, setOpen] = useState(depth < 1)
  const nested = node.children.size > 0
  return <>
    <div className="folder-row" data-current={node.path === selected} style={{ paddingLeft: Math.min(depth, 4) * 12 }}>
      {nested && <button aria-label={open ? '折叠文件夹' : '展开文件夹'} aria-expanded={open} onClick={() => setOpen(!open)}>
        {open ? <ChevronDown /> : <ChevronRight />}</button>}
      <button className="folder" data-tip={node.path} aria-pressed={node.path === selected}
        onClick={() => { select(node.path); setOpen(true) }}>
        {node.path === selected ? <FolderOpen /> : <Folder />}<span>{node.title}</span><small>{node.count}</small>
      </button>
    </div>
    {open && [...node.children.values()].map(child =>
      <FolderList key={child.path} node={child} selected={selected} select={select} depth={depth + 1} />)}
  </>
}

function modified(time: number) {
  if (!time) return ''
  const date = new Date(time)
  const today = new Date()
  if (date.toDateString() === today.toDateString()) return date.toTimeString().slice(0, 5)
  return (date.getFullYear() === today.getFullYear() ? '' : date.getFullYear() + '/') +
    (date.getMonth() + 1) + '月' + date.getDate() + '日'
}

function match(text: string, term: string) {
  const at = term ? text.toLowerCase().indexOf(term) : -1
  if (at < 0) return text
  return <>{text.slice(0, at)}<mark>{text.slice(at, at + term.length)}</mark>{text.slice(at + term.length)}</>
}

const scopes = ['全部', '使用中', '已入库']
function ScopePicker({ scope, select }: { scope: number; select: (value: number) => void }) {
  const [position, setPosition] = useState<number | null>(null)
  const clamp = (x: number, bar: HTMLElement) =>
    Math.max(0, Math.min(scopes.length - 1, (x - 3) / ((bar.clientWidth - 6) / scopes.length) - .5))
  const drag = useHorizontalDrag<HTMLDivElement>(
    e => e.clientX - e.currentTarget.getBoundingClientRect().left,
    (x, e) => setPosition(clamp(x, e.currentTarget)),
    (x, e) => {
      setPosition(null)
      if (x !== null) select(Math.round(clamp(x, e.currentTarget)))
    },
  )
  return <div className="library-segment" role="group" aria-label="便签范围" {...drag}>
    <i aria-hidden="true" data-tracking={position !== null}
      style={{ transform: 'translateX(' + (position ?? scope) * 100 + '%)' }} />
    {scopes.map((label, index) => <button key={label} aria-pressed={scope === index}
      onKeyDown={e => {
        if (!['ArrowRight', 'ArrowLeft'].includes(e.key)) return
        e.preventDefault()
        const target = (index + (e.key === 'ArrowRight' ? 1 : -1) + scopes.length) % scopes.length
        select(target)
        e.currentTarget.parentElement?.querySelectorAll('button')[target].focus()
      }}
      onClick={() => select(index)}>{label}</button>)}
  </div>
}

function LibraryEntry({ row, term, selected, open, reveal }: {
  row: Row; term: string; selected: boolean; open: boolean; reveal: (id: string) => void
}) {
  const [offset, setOffset] = useState<number | null>(null)
  const drag = useHorizontalDrag<HTMLDivElement>(
    e => (e.target as Element).closest('.library-row') ? (open ? -76 : 0) : null,
    x => setOffset(Math.max(-76, Math.min(0, x))),
    x => {
      setOffset(null)
      if (x !== null) reveal(x < -36 ? row.id : '')
    },
  )
  const text = row.text.startsWith(row.title) ? row.text.slice(row.title.length).trim() : row.text
  const start = Math.max(0, text.toLowerCase().indexOf(term) - 10)
  function remove() {
    reveal('')
    host.command('delete', row.id)
  }
  return <div className="entry" data-selected={selected} data-open={open} {...drag}>
    <button className="swipe-delete" data-revealing={open || offset !== null} disabled={!open} onClick={remove}><Trash2 />删除</button>
    <div className="entry-front" data-tracking={offset !== null}
      style={{ transform: 'translateX(' + (offset ?? (open ? -76 : 0)) + 'px)' }}>
      <button className="library-row" onClick={() => open ? reveal('') : host.command('view', row.id)}>
        <i className="library-color" style={{ backgroundColor: row.color }} />
        <span className="library-row-text"><strong>{match(row.title, term)}</strong>
          {text && <span>{start > 0 && '…'}{match(text.slice(start, start + 100), term)}</span>}
          <small>{row.stored ? <Archive /> : <StickyNote />}{row.stored ? '已入库' : '使用中'}
            <b>·</b>{match(row.folder || '未分类', term)}</small>
        </span>
        <time>{modified(row.updated)}</time>
      </button>
      {!open && <ToolButton label="永久删除" onClick={remove}><Trash2 /></ToolButton>}
    </div>
  </div>
}

export function Library({ initial }: { initial: LibraryData }) {
  const { rows } = usePanel(initial)
  const [query, setQuery] = useState('')
  const [scope, setScope] = useState(0)
  const [folder, select] = useState<string | null>(null)
  const [revealed, reveal] = useState('')
  const [cursor, move] = useState(-1)
  const input = useRef<HTMLInputElement>(null)
  const list = useRef<HTMLDivElement>(null)
  const tree = useMemo(() => folders(rows), [rows])
  const term = query.toLowerCase().trim()
  const results = useMemo(() => rows.filter(row =>
    (folder === null || row.folder === folder || (folder && row.folder.startsWith(folder + '/')))
    && (!scope || row.stored === (scope === 2))
    && (!term || [row.title, row.text, row.folder].some(value => value.toLowerCase().includes(term))))
    .sort((a, b) => b.updated - a.updated || a.title.localeCompare(b.title)), [rows, folder, scope, term])
  useEffect(() => { move(-1); reveal(''); list.current?.scrollTo(0, 0) }, [term, folder, scope])
  useEffect(() => {
    if (cursor >= 0) list.current?.querySelector('[data-selected="true"]')?.scrollIntoView({ block: 'nearest' })
  }, [cursor])
  useEffect(() => {
    if (folder && !rows.some(row => row.folder === folder || row.folder.startsWith(folder + '/'))) select(null)
  }, [rows, folder])
  return <main className="panel library" onPointerDownCapture={event => {
    if (revealed && !(event.target as Element).closest('.entry[data-open="true"]')) reveal('')
  }} onKeyDown={event => { if (event.key === 'Escape') reveal('') }}>
    <nav className="folders" aria-label="便签文件夹">
      <button className="folder" aria-pressed={folder === null} onClick={() => select(null)}>
        <Layers /><span>全部便签</span><small>{tree.count}</small></button>
      <button className="folder" aria-pressed={folder === ''} onClick={() => select('')}>
        <Inbox /><span>未分类</span><small>{rows.filter(row => !row.folder).length}</small></button>
      {tree.children.size > 0 && <h3>文件夹</h3>}
      {[...tree.children.values()].map(node => <FolderList key={node.path} node={node} selected={folder} select={select} />)}
    </nav>
    <div className="library-main">
      <div className="library-search"><Search /><input ref={input} autoFocus type="search" aria-label="搜索便签"
        placeholder="搜索标题、正文或文件夹" value={query} onChange={e => setQuery(e.target.value)}
        onKeyDown={e => {
          if (e.nativeEvent.isComposing) return
          if (e.key === 'Escape') setQuery('')
          if (e.key === 'Enter' && results.length) host.command('view', (results[cursor] || results[0]).id)
          if (e.key === 'ArrowDown' || e.key === 'ArrowUp') {
            e.preventDefault()
            move(Math.min(results.length - 1, Math.max(0, cursor + (e.key === 'ArrowDown' ? 1 : -1))))
          }
        }} />
        {query && <ToolButton label="清空搜索" onClick={() => { setQuery(''); input.current?.focus() }}><X /></ToolButton>}
      </div>
      <div className="library-controls">
        <ScopePicker scope={scope} select={setScope} />
        <small aria-live="polite">{results.length} 张便签</small>
      </div>
      <div ref={list} className="results">
        {!results.length ? <div className="empty">{term ? <Search /> : <StickyNote />}
          <strong>{term ? '没有匹配的便签' : '暂无便签'}</strong>
          {term && <button onClick={() => { setQuery(''); input.current?.focus() }}>清空搜索</button>}
        </div> : <div className="library-list" key={JSON.stringify([scope, folder])}>{results.map((row, index) =>
          <LibraryEntry key={row.id} row={row} term={term} selected={index === cursor} open={revealed === row.id} reveal={reveal} />
        )}</div>}
      </div>
    </div>
  </main>
}
