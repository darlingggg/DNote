import { act, fireEvent, render, screen, waitFor } from '@testing-library/react'
import { describe, expect, it, vi } from 'vitest'
import RecallPage from './RecallPage'
import type { RecallAnswerPayload, RecallState } from '../../bridge/types'

const state = vi.hoisted(() => ({
  requests: [] as Array<{ method: string; params?: Record<string, unknown> }>,
  listeners: new Map<string, (payload: unknown) => void>(),
}))

const initial: RecallState = {
  loading: false,
  question: '',
  answer: '',
  sources: [],
  error: '',
}

vi.mock('../../bridge/client', () => ({
  getBridge: vi.fn(async () => ({
    request: async (method: string, params?: Record<string, unknown>) => {
      state.requests.push({ method, params })
      if (method === 'getState') return initial
      return {}
    },
    on: (event: string, handler: (payload: unknown) => void) => {
      state.listeners.set(event, handler)
      return () => state.listeners.delete(event)
    },
  })),
}))

describe('RecallPage', () => {
  it('asks a question and opens a source from the answer', async () => {
    render(<RecallPage />)
    const input = await screen.findByLabelText('回忆问题')
    fireEvent.change(input, { target: { value: '还记得 SQLite 吗' } })
    fireEvent.click(screen.getByRole('button', { name: '询问' }))
    await waitFor(() =>
      expect(state.requests).toContainEqual({
        method: 'ask',
        params: { question: '还记得 SQLite 吗' },
      }),
    )

    const answer: RecallAnswerPayload = {
      markdown: '是的，**SQLite** 相关',
      sources: [{ index: 1, noteId: 'n1', title: 'SQLite 笔记', date: '2026-12-21', location: '', snippet: '' }],
    }
    act(() => state.listeners.get('answer')?.(answer))
    expect(await screen.findByText('SQLite 笔记')).toBeInTheDocument()
    fireEvent.click(screen.getByRole('button', { name: '打开便签' }))
    await waitFor(() => expect(state.requests).toContainEqual({ method: 'openNote', params: { noteId: 'n1' } }))
  })
})