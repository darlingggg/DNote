import { useEffect, useMemo, useRef, useState } from 'react'
import type { Editor } from '@tiptap/core'
import { useEditorState } from '@tiptap/react'
import { Search, X } from 'lucide-react'
import { findMatches } from '../../editor/find'

type FindBarProps = {
  editor: Editor
  focusKey: number
  onClose: () => void
}

export function FindBar({ editor, focusKey, onClose }: FindBarProps) {
  const inputRef = useRef<HTMLInputElement>(null)
  const [query, setQuery] = useState('')
  const [index, setIndex] = useState(0)
  const doc = useEditorState({
    editor,
    selector: ({ editor: current }) => current.state.doc,
    equalityFn: (left, right) => left === right,
  })
  const matches = useMemo(() => findMatches(doc, query), [doc, query])
  const current = matches.length ? Math.min(index, matches.length - 1) : -1

  useEffect(() => {
    inputRef.current?.focus()
    inputRef.current?.select()
  }, [focusKey])

  useEffect(() => {
    if (!query || current < 0) return
    const match = matches[current]
    if (!match) return
    editor.commands.setTextSelection({ from: match.from, to: match.to })
    editor.commands.scrollIntoView()
  }, [editor, query, doc, current])

  function changeQuery(value: string) {
    setQuery(value)
    setIndex(0)
  }

  function cycle(delta: number) {
    if (!matches.length) return
    setIndex((current + delta + matches.length) % matches.length)
  }

  function handleKeyDown(event: React.KeyboardEvent<HTMLInputElement>) {
    if (event.key === 'Enter') {
      event.preventDefault()
      cycle(event.shiftKey ? -1 : 1)
    } else if (event.key === 'Escape') {
      event.preventDefault()
      event.stopPropagation()
      onClose()
    }
  }

  const count = query ? (matches.length ? `${current + 1}/${matches.length}` : '无匹配') : ''

  return (
    <div className="find-bar" role="search">
      <Search />
      <input
        ref={inputRef}
        aria-label="查找便签内容"
        placeholder="查找便签内容"
        value={query}
        onChange={event => changeQuery(event.target.value)}
        onKeyDown={handleKeyDown}
      />
      <span className="find-count" aria-live="polite">{count}</span>
      <button type="button" className="icon-plain" title="关闭查找" aria-label="关闭查找" onClick={onClose}>
        <X />
      </button>
    </div>
  )
}