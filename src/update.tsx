import { useEffect, useLayoutEffect, useRef, useState } from 'react'
import { getVersion } from '@tauri-apps/api/app'
import { emit } from '@tauri-apps/api/event'
import { getAllWindows, LogicalSize } from '@tauri-apps/api/window'
import { getCurrentWebviewWindow } from '@tauri-apps/api/webviewWindow'
import { check, type Update } from '@tauri-apps/plugin-updater'
import { errorText } from './api'
import { ArrowDownToLine, RefreshCw } from 'lucide-react'
import releases from '../release-notes.json'
import icon from '../src-tauri/icons/icon.png?no-inline'
import { animateSurface } from './motion'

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
  const [progress, setProgress] = useState<number | undefined>()
  const [expanded, setExpanded] = useState(false)
  const notesPanel = useRef<HTMLElement>(null)
  const mounted = useRef(false)
  const held = useRef<Update | null>(null)
  useEffect(() => {
    mounted.current = true
    void getVersion().then(setVersion).catch(error => setMessage(errorText(error)))
    void findUpdate()
    return () => {
      mounted.current = false
      void held.current?.close().catch(() => {})
    }
  }, [])
  async function findUpdate() {
    setBusy(true)
    setMessage('正在检查更新…')
    try {
      const result = await check({ timeout: 15000 })
      if (!mounted.current) {
        await result?.close()
        return
      }
      held.current = result
      setUpdate(result)
      if (result) setExpanded(Boolean(result.body?.trim()))
      setMessage(result ? `发现新版本 v${result.version}` : '已是最新版本')
    } catch (error) {
      if (mounted.current) setMessage('检查失败，请确认网络及更新是否已发布。' + errorText(error))
    } finally {
      if (mounted.current) setBusy(false)
    }
  }
  async function run() {
    if (busy) return
    if (!update) return findUpdate()
    setBusy(true)
    try {
      setMessage('正在下载更新…')
      let bytes = 0
      let total = 0
      await update.download(event => {
        if (event.event === 'Started') total = event.data.contentLength || 0
        if (event.event === 'Progress') {
          bytes += event.data.chunkLength
          if (total) setProgress(Math.min(100, Math.round(bytes * 100 / total)))
          setMessage('已下载 ' + (bytes / 1048576).toFixed(1) + ' MB')
        }
      }, { timeout: 120000 })
      setMessage('正在保存便签…')
      await saveOpenNotes()
      setMessage('正在启动安装程序…')
      await update.install({ restartAfterInstall: true })
    } catch (error) {
      setMessage('更新失败：' + errorText(error))
    } finally { setBusy(false) }
    setProgress(undefined)
  }
  const localChanges: Record<string, string[]> = releases
  const changes = update
    ? (update.body || '').split(/\r?\n/).map(line => line.trim().replace(/^[-*] +/, '')).filter(Boolean)
    : localChanges[version] || []
  const showNotes = changes.length > 0 && expanded
  useLayoutEffect(() => {
    const panel = notesPanel.current
    if (!panel) return
    const resize = (height: number) => getCurrentWebviewWindow()
      .setSize(new LogicalSize(window.innerWidth, height)).catch(console.error)
    if (showNotes) {
      panel.hidden = false
      void resize(Math.min(460, 192 + panel.scrollHeight))
    }
    const animation = panel.hidden ? undefined : animateSurface(panel, showNotes)
    if (!showNotes) {
      const collapse = () => { panel.hidden = true; void resize(200) }
      if (animation) animation.onfinish = collapse
      else collapse()
    }
    return () => { animation?.cancel() }
  }, [showNotes, update])
  return <div className="update-panel">
    <header className="update-brand">
      <img src={icon} alt="" width="52" height="52" />
      <div><strong>DNote 便签</strong><small>Windows 版 · 当前版本 {version || '…'}</small></div>
      {changes.length > 0 && <button className="notes-toggle" aria-controls="release-notes" aria-expanded={showNotes}
        onClick={() => setExpanded(value => !value)}>{showNotes ? '收起日志' : update ? '查看新版日志' : '查看本版日志'}</button>}
    </header>
    <section hidden inert={!showNotes} id="release-notes" ref={notesPanel} className="release-notes" aria-label="更新日志" tabIndex={0}>
      <h2>{update ? '新版更新日志' : '本版更新日志'} <span>v{update?.version || version || '…'}</span></h2>
      <ul>{changes.map((line, index) => <li key={index}>{line}</li>)}</ul>
    </section>
    <footer className="update-actions">
      {progress !== undefined && <progress aria-label="更新下载进度" value={progress} max={100} />}
      <small role="status">{message}</small>
      <button disabled={busy} onClick={() => void run()}>
        {update ? <ArrowDownToLine size={16} /> : <RefreshCw size={15} />}
        {update ? '更新并重启' : '检查更新'}
      </button>
    </footer>
  </div>
}
