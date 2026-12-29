type Message = Record<string, unknown>
interface Channel {
  request(name: string, args: Message, callback: (response: Message) => void): void
  message: { connect(handler: (event: string, data: Message) => void): void }
}
declare const qt: { webChannelTransport: unknown }
declare class QWebChannel {
  constructor(transport: unknown, ready: (channel: { objects: { host: Channel } }) => void)
}

let channel: Channel
export const host = {
  connect(receive: (event: string, data: Message) => void) {
    new QWebChannel(qt.webChannelTransport, ({ objects }) => {
      channel = objects.host
      channel.message.connect(receive)
      channel.request('ready', {}, initial => receive('init', initial))
    })
  },
  request<T>(name: string, args: Message = {}) {
    return new Promise<T>((resolve, reject) => {
      channel.request(name, args, data => {
        if (data.error) reject(new Error(String(data.error)))
        else resolve(data as T)
      })
    })
  },
  command(name: string, value = '') {
    channel.request(name, { value }, () => {})
  },
}
