import { createMockBridge } from './mock'
import type { Bridge } from './types'

type Pending = {
  resolve: (value: unknown) => void
  reject: (error: Error) => void
}

let bridgePromise: Promise<Bridge> | undefined

export function getBridge(): Promise<Bridge> {
  bridgePromise ??= createBridge()
  return bridgePromise
}

async function createBridge(): Promise<Bridge> {
  const transport = (window as any).qt?.webChannelTransport
  if (!transport) return createMockBridge(window.location.pathname)
  await loadQWebChannel()
  const channel: any = await new Promise(resolve => {
    new (window as any).QWebChannel(transport, resolve)
  })
  return wrapChannel(channel.objects.bridge)
}

function loadQWebChannel(): Promise<void> {
  if ((window as any).QWebChannel) return Promise.resolve()
  return new Promise((resolve, reject) => {
    const script = document.createElement('script')
    script.src = new URL('./qwebchannel.js', document.baseURI).href
    script.onload = () => resolve()
    script.onerror = () => reject(new Error('无法加载 qwebchannel.js'))
    document.head.appendChild(script)
  })
}

function wrapChannel(object: any): Bridge {
  const pending = new Map<string, Pending>()
  const listeners = new Map<string, Set<(payload: any) => void>>()
  let nextId = 0

  object.reply.connect((id: string, ok: boolean, json: string) => {
    const entry = pending.get(id)
    if (!entry) return
    pending.delete(id)
    const data = JSON.parse(json) as { result?: unknown; error?: string }
    if (ok) entry.resolve(data.result)
    else entry.reject(new Error(data.error || '请求失败'))
  })

  object.notify.connect((event: string, payloadJson: string) => {
    const handlers = listeners.get(event)
    if (!handlers?.size) return
    const payload = JSON.parse(payloadJson)
    handlers.forEach(handler => handler(payload))
  })

  return {
    request<T>(method: string, params?: Record<string, unknown>): Promise<T> {
      const id = String(++nextId)
      return new Promise<T>((resolve, reject) => {
        pending.set(id, { resolve: resolve as (value: unknown) => void, reject })
        object.request(id, method, JSON.stringify(params ?? {}))
      })
    },
    on(event, handler) {
      let set = listeners.get(event)
      if (!set) listeners.set(event, set = new Set())
      set.add(handler)
      return () => {
        set.delete(handler)
        if (set.size === 0) listeners.delete(event)
      }
    },
  }
}
