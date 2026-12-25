import type { CSSProperties, MouseEvent as ReactMouseEvent } from 'react'
import type { Editor } from '@tiptap/core'
import { useEditorState } from '@tiptap/react'
import { getBridge } from '../../bridge/client'
import { safeExternalUrl } from '../../editor/links'
import { markdownToHtml } from '../../editor/markdown'
import { clamp, selectionMatches } from './utils'

export type AiAction = 'translate' | 'translateExplain'
export type AiSelection = { from: number; to: number; text: string }

export type AiPanelState = {
  mode: 'hint' | 'loading' | 'result' | 'error'
  action: AiAction
  message: string
  markdown: string
  anchor: { x: number; y: number } | null
  selection: AiSelection | null
}

type AiPanelProps = {
  panel: AiPanelState
  editor: Editor
  onClose: () => void
  onCopy: () => void
  onReplace: () => void
}

export function AiPanel({ panel, editor, onClose, onCopy, onReplace }: AiPanelProps) {
  const matchesSelection = useEditorState({
    editor,
    selector: ({ editor: current }) =>
      panel.selection ? selectionMatches(current, panel.selection) : false,
  })
  const canReplace = panel.mode === 'result' && panel.action === 'translate' && matchesSelection

  const title = panel.mode === 'hint'
    ? 'AI 助手'
    : panel.action === 'translate' ? 'AI 翻译' : 'AI 翻译讲解'

  let style: CSSProperties
  if (panel.anchor) {
    const width = 320
    const left = clamp(panel.anchor.x - width / 2, 8, Math.max(8, window.innerWidth - width - 8))
    const above = panel.anchor.y > window.innerHeight - 230
    style = above
      ? { left, top: Math.max(8, panel.anchor.y - 10), transform: 'translateY(-100%)' }
      : { left, top: panel.anchor.y + 10 }
  } else {
    style = { right: 12, bottom: 12 }
  }

  const preventBlur = (event: React.MouseEvent) => event.preventDefault()
  const isResult = panel.mode === 'result'
  const closeLabel = panel.mode === 'loading' || (isResult && panel.action === 'translate') ? '取消' : '关闭'

  function handleResultClick(event: ReactMouseEvent<HTMLDivElement>) {
    const target = event.target as Element | null
    const anchor = target?.closest('a[href]')
    if (!anchor) return
    event.preventDefault()
    const url = safeExternalUrl(anchor.getAttribute('href') ?? '')
    if (!url) return
    void getBridge().then(current => current.request('openExternal', { url })).catch(() => {})
  }

  return (
    <div className="overlay-panel ai-panel" role="dialog" aria-label={title} style={style}>
      <div className="ai-title">{title}</div>
      {isResult
        ? (
          <div
            className="ai-body ai-markdown"
            onClick={handleResultClick}
            dangerouslySetInnerHTML={{ __html: markdownToHtml(panel.markdown) }}
          />
        )
        : <div className="ai-body" data-loading={panel.mode === 'loading' || undefined}>{panel.message}</div>}
      <div className="ai-actions">
        {isResult && (
          <button type="button" onMouseDown={preventBlur} disabled={!panel.markdown.trim()} onClick={onCopy}>
            复制
          </button>
        )}
        {isResult && panel.action === 'translate' && (
          <button type="button" onMouseDown={preventBlur} disabled={!canReplace} onClick={onReplace}>
            替换
          </button>
        )}
        <button type="button" onMouseDown={preventBlur} onClick={onClose}>
          {closeLabel}
        </button>
      </div>
    </div>
  )
}