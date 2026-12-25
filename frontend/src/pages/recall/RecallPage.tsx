import { useEffect, useRef, useState } from 'react'
import type { PointerEvent as ReactPointerEvent } from 'react'
import { getBridge } from '../../bridge/client'
import type {
  Bridge,
  RecallAnswerPayload,
  RecallErrorPayload,
  RecallSourceDto,
  RecallState,
} from '../../bridge/types'
import { MarkdownAnswer } from './markdown'
import './RecallPage.css'

const DEFAULT_HINT = '输入问题，按 Enter 回忆；问题与命中的便签片段会发送到 OpenCode 所选模型。'

function SourceCard({
  source,
  fallbackIndex,
  onOpen,
}: {
  source: RecallSourceDto
  fallbackIndex: number
  onOpen: (noteId: string) => void
}) {
  const number = source.index > 0 ? source.index : fallbackIndex + 1
  const meta = [source.location, source.date].filter(Boolean).join(' · ')
  return (
    <article className="recall-source-card">
      <div className="recall-source-main">
        <div className="recall-source-head">
          <span className="recall-source-index">[{number}]</span>
          <span className="recall-source-title">{source.title}</span>
        </div>
        {meta && <div className="recall-source-meta">{meta}</div>}
        {source.snippet && <div className="recall-source-snippet">{source.snippet}</div>}
      </div>
      <button
        type="button"
        className="recall-open-note"
        onClick={() => onOpen(source.noteId)}
      >
        打开便签
      </button>
    </article>
  )
}

export default function RecallPage() {
  const [bridge, setBridge] = useState<Bridge | null>(null)
  const [question, setQuestion] = useState('')
  const [answer, setAnswer] = useState('')
  const [sources, setSources] = useState<RecallSourceDto[]>([])
  const [error, setError] = useState('')
  const [loading, setLoading] = useState(false)
  const [status, setStatus] = useState(DEFAULT_HINT)
  const inputRef = useRef<HTMLInputElement>(null)

  useEffect(() => {
    let active = true
    const subscriptions: (() => void)[] = []
    getBridge().then(async connected => {
      if (!active) return
      setBridge(connected)
      subscriptions.push(connected.on('loading', () => {
        if (!active) return
        setLoading(true)
        setAnswer('')
        setSources([])
        setError('')
        setStatus('正在回忆…')
      }))
      subscriptions.push(connected.on<RecallAnswerPayload>('answer', payload => {
        if (!active) return
        setLoading(false)
        setAnswer(payload.markdown)
        setSources(payload.sources)
        setError('')
        setStatus(DEFAULT_HINT)
      }))
      subscriptions.push(connected.on<RecallErrorPayload>('error', payload => {
        if (!active) return
        setLoading(false)
        setAnswer('')
        setSources([])
        setError(payload.message)
        setStatus(`回忆失败：${payload.message}`)
      }))
      subscriptions.push(connected.on('focus', () => {
        if (!active) return
        const input = inputRef.current
        if (input) {
          input.focus()
          input.select()
        }
      }))
      try {
        const initial = await connected.request<RecallState>('getState')
        if (!active) return
        setLoading(initial.loading)
        setQuestion(initial.question)
        setAnswer(initial.answer)
        setSources(initial.sources)
        setError(initial.error)
        if (initial.loading) setStatus('正在回忆…')
        else if (initial.error) setStatus(`回忆失败：${initial.error}`)
      } catch {
        // Keep the default hint if the initial state request fails.
      }
    })
    return () => {
      active = false
      subscriptions.forEach(unsubscribe => unsubscribe())
    }
  }, [])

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

  const cancel = () => {
    setLoading(false)
    setError('')
    setStatus('已取消。')
    send('cancel')
  }

  const submit = () => {
    if (loading || !bridge) return
    const trimmed = question.trim()
    if (!trimmed) {
      setStatus('请输入要回忆的问题。')
      inputRef.current?.focus()
      return
    }
    setLoading(true)
    setAnswer('')
    setSources([])
    setError('')
    setStatus('正在回忆…')
    send('ask', { question: trimmed.slice(0, 1000) })
  }

  useEffect(() => {
    const handleKeyDown = (event: KeyboardEvent) => {
      if (event.key !== 'Escape') return
      event.preventDefault()
      if (loading) {
        setLoading(false)
        setError('')
        setStatus('已取消。')
      }
      if (!bridge) return
      void bridge.request(loading ? 'cancel' : 'close').catch(() => {})
    }
    window.addEventListener('keydown', handleKeyDown)
    return () => window.removeEventListener('keydown', handleKeyDown)
  }, [bridge, loading])

  return (
    <div className="recall-page" data-page="recall">
      <header className="recall-header" onPointerDown={beginMove}>
        <h1>回忆便签</h1>
        <button
          type="button"
          className="recall-close"
          onClick={() => send('close')}
        >
          关闭
        </button>
      </header>

      <div className="recall-input-row">
        <input
          ref={inputRef}
          className="recall-input"
          aria-label="回忆问题"
          placeholder="例如：还记得 12 月 21 号那篇讲 SQLite 的文章吗？"
          maxLength={1000}
          value={question}
          disabled={loading}
          onChange={event => setQuestion(event.target.value)}
          onKeyDown={event => {
            if (event.key === 'Enter' && !event.nativeEvent.isComposing) {
              event.preventDefault()
              submit()
            }
          }}
        />
        <button
          type="button"
          className="recall-ask"
          disabled={loading}
          onClick={submit}
        >
          {loading ? '回忆中…' : '询问'}
        </button>
        {loading && (
          <button type="button" className="recall-cancel" onClick={cancel}>
            取消
          </button>
        )}
      </div>

      <div className={`recall-status${error ? ' error' : ''}`} role="status">
        {status}
      </div>

      <div className="recall-result">
        {answer && !loading && (
          <>
            <div className="recall-answer">
              <MarkdownAnswer markdown={answer} />
            </div>
            {sources.length > 0 && (
              <section className="recall-sources">
                <h2>来源便签</h2>
                <div className="recall-source-list">
                  {sources.map((source, index) => (
                    <SourceCard
                      key={`${source.noteId}:${source.index}:${index}`}
                      source={source}
                      fallbackIndex={index}
                      onOpen={noteId => send('openNote', { noteId })}
                    />
                  ))}
                </div>
              </section>
            )}
          </>
        )}
      </div>
    </div>
  )
}
