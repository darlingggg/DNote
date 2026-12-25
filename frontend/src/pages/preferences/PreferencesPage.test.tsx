import { fireEvent, render, screen, waitFor } from '@testing-library/react'
import { describe, expect, it, vi } from 'vitest'
import PreferencesPage from './PreferencesPage'
import type { PreferencesState } from '../../bridge/types'

const state = vi.hoisted(() => ({
  requests: [] as Array<{ method: string; params?: Record<string, unknown> }>,
}))

const initial: PreferencesState = {
  shortcuts: {
    new: 'Alt+1',
    showAll: 'Alt+2',
    hideAll: 'Alt+3',
    recall: 'Ctrl+I',
    aiTranslate: 'Alt+4',
    aiExplain: 'Alt+5',
  },
  counts: { active: 1, library: 0 },
  dockAtEdges: true,
  defaultFontFamily: '',
  ai: { providers: [], providerId: '', modelId: '', error: '', status: '' },
  memory: { enabled: true, extracted: 1, pending: 0, lastError: '', organizing: false },
  cloud: {
    serverUrl: '',
    username: '',
    loggedIn: false,
    status: '',
    busy: false,
    cancelEnabled: false,
  },
  dataPath: '/tmp/DNote',
}

vi.mock('../../bridge/client', () => ({
  getBridge: vi.fn(async () => ({
    request: async (method: string, params?: Record<string, unknown>) => {
      state.requests.push({ method, params })
      if (method === 'getState') return initial
      return {}
    },
    on: () => () => {},
  })),
}))

describe('PreferencesPage', () => {
  it('forwards general and data actions through the bridge', async () => {
    render(<PreferencesPage />)
    const general = await screen.findByRole('tab', { name: '通用' })
    fireEvent.click(general)
    const checkbox = await screen.findByLabelText('拖到屏幕边缘时收纳便签')
    fireEvent.click(checkbox)
    await waitFor(() =>
      expect(state.requests).toContainEqual({ method: 'setDockAtEdges', params: { enabled: false } }),
    )

    fireEvent.click(screen.getByRole('tab', { name: '数据' }))
    fireEvent.click(await screen.findByTitle('打开数据目录'))
    await waitFor(() => expect(state.requests).toContainEqual({ method: 'openDataDir', params: undefined }))
  })
})