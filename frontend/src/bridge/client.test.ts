import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest'

type Handler = (...args: any[]) => void

function installFakeQWebChannel() {
  const replyHandlers: Handler[] = []
  const notifyHandlers: Handler[] = []
  const request = vi.fn()
  const object = {
    request,
    reply: { connect: (handler: Handler) => replyHandlers.push(handler) },
    notify: { connect: (handler: Handler) => notifyHandlers.push(handler) },
  }
  const channel = { objects: { bridge: object } }
  class FakeQWebChannel {
    constructor(_transport: unknown, callback: (value: typeof channel) => void) {
      callback(channel)
    }
  }
  ;(window as any).qt = { webChannelTransport: {} }
  ;(window as any).QWebChannel = FakeQWebChannel
  return {
    request,
    reply: (id: string, ok: boolean, json: string) =>
      replyHandlers.forEach(handler => handler(id, ok, json)),
    notify: (event: string, json: string) =>
      notifyHandlers.forEach(handler => handler(event, json)),
  }
}

describe('bridge client', () => {
  beforeEach(() => vi.resetModules())
  afterEach(() => {
    delete (window as any).qt
    delete (window as any).QWebChannel
  })

  it('resolves and rejects requests through the QWebChannel envelope', async () => {
    const fake = installFakeQWebChannel()
    const { getBridge } = await import('./client')
    const bridge = await getBridge()

    const ok = bridge.request<{ value: number }>('getState', { id: 7 })
    expect(fake.request).toHaveBeenCalledWith('1', 'getState', '{"id":7}')
    fake.reply('1', true, '{"result":{"value":3}}')
    await expect(ok).resolves.toEqual({ value: 3 })

    const failed = bridge.request('saveNow')
    expect(fake.request).toHaveBeenLastCalledWith('2', 'saveNow', '{}')
    fake.reply('2', false, '{"error":"磁盘已满"}')
    await expect(failed).rejects.toThrow('磁盘已满')
  })

  it('delivers notifications and unsubscribes', async () => {
    const fake = installFakeQWebChannel()
    const { getBridge } = await import('./client')
    const bridge = await getBridge()

    const states: unknown[] = []
    const off = bridge.on('saveState', payload => states.push(payload))
    fake.notify('saveState', '{"state":"已保存"}')
    expect(states).toEqual([{ state: '已保存' }])

    off()
    fake.notify('saveState', '{"state":"保存失败"}')
    expect(states).toHaveLength(1)
  })

  it('falls back to the mock bridge without a Qt transport', async () => {
    const { getBridge } = await import('./client')
    const bridge = await getBridge()
    await expect(bridge.request('getState')).resolves.toMatchObject({ note: { color: 0 } })
  })
})
