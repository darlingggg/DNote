import { fireEvent, render, screen, waitFor } from '@testing-library/react'
import { describe, expect, it, vi } from 'vitest'
import NotePage from './NotePage'
import type { NoteDto, NoteState } from '../../bridge/types'

const state = vi.hoisted(() => ({
  requests: [] as Array<{ method: string; params?: Record<string, unknown> }>,
  listeners: new Map<string, (payload: unknown) => void>(),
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
  contentHtml: '<p>便签正文</p>',
  contentJson: '',
  plainText: '便签正文',
  opacity: 1,
  fontPointSize: 11,
  layoutVersion: 2,
  attachments: [],
  collapsedTodos: [],
}

const initial: NoteState = {
  note,
  attachments: [],
  editing: true,
  defaultFontFamily: '',
  aiShortcuts: { translate: 'Alt+4', explain: 'Alt+5' },
  aiAvailable: true,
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

describe('NotePage', () => {
  it('renders the editor, forwards window actions and resize edges', async () => {
    const { container } = render(<NotePage />)
    await waitFor(() => expect(container.querySelector('.note-editor-content')).toBeTruthy())
    expect(await screen.findByText('便签正文')).toBeInTheDocument()

    fireEvent.pointerDown(container.querySelector('.note-resize-left')!, { button: 0 })
    await waitFor(() =>
      expect(state.requests).toContainEqual({ method: 'beginResize', params: { edges: 'left' } }),
    )

    fireEvent.click(screen.getByTitle('暂时收起'))
    await waitFor(() => expect(state.requests.some(call => call.method === 'hide')).toBe(true))
  })
})