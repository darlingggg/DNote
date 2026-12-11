import { useEffect, useRef, useState } from 'react'
import { getVersion } from '@tauri-apps/api/app'
import { emit } from '@tauri-apps/api/event'
import { getAllWindows } from '@tauri-apps/api/window'
import { getCurrentWebviewWindow } from '@tauri-apps/api/webviewWindow'
import { check, type Update } from '@tauri-apps/plugin-updater'
import { errorText } from './api'

async function saveOpenNotes() {
  const windows = await getAllWindows()
  const pending = new Set(windows.map(win => win.label).filter(label => label.startsWith('note-')))
  if (!pending.size) return
  const request = crypto.randomUUID()
  type Reply = { request: string; label: string; error?: string }
  let confirmSaved!: () => void
  let failSave!: (reason: Error) => void
  const replies = new Promise<void>((resolve, reject) => {
    confirmSaved = resolve
    failSave = reject
  })
  const unlisten = await getCurrentWebviewWindow().listen<Reply>('update-save-result', ({ payload }) => {
    if (payload.request !== request || !pending.delete(payload.label)) return
    if (payload.error) failSave(new Error('便签保存失败：' + payload.error))
    else if (!pending.size) confirmSaved()
  })
  const timer = setTimeout(() => failSave(new Error('等待便签保存超时，请稍后重试。')), 10000)
  try {
    await Promise.all([replies, emit('save-before-update', request)])
  } finally {
    clearTimeout(timer)
    unlisten()
  }
}

export function SoftwareUpdate() {
  const [version, setVersion] = useState('')
  const [update, setUpdate] = useState<Update | null>(null)
  const [busy, setBusy] = useState(false)
  const [message, setMessage] = useState('')
  const held = useRef<Update | null>(null)
  useEffect(() => {
    void getVersion().then(setVersion).catch(error => setMessage(errorText(error)))
    return () => { void held.current?.close().catch(() => {}) }
  }, [])
  async function run() {
    if (busy) return
    setBusy(true)
    try {
      if (!update) {
        setMessage('正在检查更新…')
        const result = await check({ timeout: 15000 })
        held.current = result
        setUpdate(result)
        setMessage(result ? '发现新版本 ' + result.version : '已是最新版本')
      } else {
        setMessage('正在下载更新…')
        let bytes = 0
        await update.download(event => {
          if (event.event === 'Progress') {
            bytes += event.data.chunkLength
            setMessage('已下载 ' + (bytes / 1048576).toFixed(1) + ' MB')
          }
        }, { timeout: 120000 })
        setMessage('正在保存便签…')
        await saveOpenNotes()
        setMessage('正在启动安装程序…')
        await update.install({ restartAfterInstall: true })
      }
    } catch (error) {
      setMessage((update ? '更新失败：' : '检查失败，请确认网络及更新是否已发布。') + errorText(error))
    } finally { setBusy(false) }
  }
  return <>
    <p>Windows 版 · {version || '…'}</p>
    <button className="system-button" disabled={busy} onClick={() => void run()}>
      {update ? '更新并重启' : '检查更新'}
    </button>
    <small className="update-status" role="status">{message}</small>
  </>
}
