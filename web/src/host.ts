type Message = Record<string, unknown>
type Endpoint = { postMessage(message: string): void }
type Reply = { event?: string; id?: number; data: Message }

declare global {
  interface Window {
    chrome?: { webview?: Endpoint }
    webkit?: { messageHandlers?: { dnote?: Endpoint } }
    dnoteReceive?: (reply: Reply) => void
  }
}

const pending = new Map<number, (data: Message) => void>()
let serial = 0
function post(command: string, args: Message, id?: number) {
  const endpoint = window.chrome?.webview ?? window.webkit?.messageHandlers?.dnote
  if (!endpoint) throw new Error('未连接到本地便签窗口')
  endpoint.postMessage(JSON.stringify({ command, args, id }))
}

export const host = {
  connect(receive: (event: string, data: Message) => void) {
    window.dnoteReceive = ({ event, id, data }) => {
      if (event) receive(event, data)
      else if (id !== undefined) {
        const done = pending.get(id)
        pending.delete(id)
        done?.(data)
      }
    }
    void host.request<Message>('ready').then(initial => receive('init', initial))
  },
  request<T>(command: string, args: Message = {}) {
    return new Promise<T>((resolve, reject) => {
      const id = ++serial
      pending.set(id, data => data.error ? reject(new Error(String(data.error))) : resolve(data as T))
      try { post(command, args, id) } catch (error) { pending.delete(id); reject(error) }
    })
  },
  command(command: string, value = '') {
    post(command, { value })
  },
}
