import { act, fireEvent, render, screen, waitFor } from '@testing-library/react'
import { describe, expect, it, vi } from 'vitest'
import LibraryPage from './LibraryPage'
import type { NoteDto } from '../../bridge/types'

const state = vi.hoisted(() => ({
  requests: [] as Array<{ method: string; params?: Record<string, unknown> }>,
  listener: null as ((payload: { note: NoteDto }) => void) | null,
}))

const note: NoteDto = {
  id: 'n1',
  color: 0,
  customColor: '',
  fontFamily: '',
  pinned: true,
  hidden: false,
  inLibrary: false,
  location: '',
  dockEdge: '',
  dockScreen: '',
  x: 0,
  y: 0,
  width: 520,
  height: 620,
  createdAt: '2026-12-25T10:00:00.000',
  updatedAt: '2026-12-25T10:00:00.000',
  reminderAt: '',
  reminderFired: false,
  contentHtml: '',
  contentJson: '',
  plainText: '欢迎便签',
  opacity: 1,
  fontPointSize: 11,
  layoutVersion: 3,
  attachments: [],
  collapsedTodos: [],
}

vi.mock('../../bridge/client', () => ({
  getBridge: vi.fn(async () => ({
    request: async (method: string, params?: Record<string, unknown>) => {
      state.requests.push({ method, params })
      if (method === 'getState') return { notes: [note] }
      return {}
    },
    on: (event: string, handler: (payload: { note: NoteDto }) => void) => {
      if (event === 'noteUpdated') state.listener = handler
      return () => {}
    },
  })),
}))

describe('LibraryPage', () => {
  it('renders notes, forwards row actions and applies noteUpdated', async () => {
    render(<LibraryPage />)
    expect(await screen.findByText('欢迎便签')).toBeInTheDocument()
    fireEvent.click(screen.getByRole('button', { name: '查看' }))
    await waitFor(() => expect(state.requests).toContainEqual({ method: 'view', params: { id: 'n1' } }))

    act(() => state.listener?.({ note: { ...note, plainText: '更新后的标题' } }))
    expect(await screen.findByText('更新后的标题')).toBeInTheDocument()
  })
})