import { useEffect, useState } from 'react'
import { invoke } from '@tauri-apps/api/core'
import { getCurrentWebviewWindow } from '@tauri-apps/api/webviewWindow'
import { ChevronRight, LayoutTemplate, ListChecks, Trash2 } from 'lucide-react'
import { errorText } from './api'
import { MotionLayer } from './motion'
import { Confirm, Panel, ToolButton } from './ui'

type Template = { id: string; name: string; description: string; builtIn: boolean }

export function TemplatePanel() {
  const [items, setItems] = useState<Template[]>([])
  const [custom, setCustom] = useState(false)
  const [confirm, setConfirm] = useState<Template>()
  const [busy, setBusy] = useState(false)
  const [error, setError] = useState('')
  useEffect(() => {
    const window = getCurrentWebviewWindow()
    let active = true
    let generation = 0
    const load = () => {
      const request = ++generation
      void invoke<Template[]>('list_templates').then(items => {
        if (active && request === generation) setItems(items)
      }).catch(value => { if (active) setError(errorText(value)) })
    }
    const listener = window.listen('templates-changed', load)
    void listener.then(load)
    return () => { active = false; void listener.then(stop => stop()) }
  }, [])

  async function useTemplate(id: string) {
    if (busy) return
    setBusy(true)
    try {
      await invoke('create_from_template', { id })
      await getCurrentWebviewWindow().close()
    } catch (error) { setError(errorText(error)) }
    finally { setBusy(false) }
  }

  async function removeTemplate(item: Template) {
    if (busy) return
    setBusy(true)
    setConfirm(undefined)
    try {
      await invoke('delete_template', { id: item.id })
      setItems(items => items.filter(template => template.id !== item.id))
    } catch (error) { setError(errorText(error)) }
    finally { setBusy(false) }
  }

  const filtered = items.filter(item => item.builtIn !== custom)
  return <Panel title="从模板新建">
    <div className="library-controls"><div className="library-segment" role="group" aria-label="模板类型">
      <button autoFocus aria-pressed={!custom} onClick={() => setCustom(false)}>内置模板</button>
      <button aria-pressed={custom} onClick={() => setCustom(true)}>我的模板</button>
    </div></div>
    <div className="panel-body library-body" inert={!!confirm}>
      {error && <p className="error" role="alert">{error}</p>}
      {custom && filtered.length === 0 && <div className="empty-archive"><LayoutTemplate /><strong>暂无自定义模板</strong><p>从便签的更多操作选择「存为模板」。</p></div>}
      {filtered.length > 0 && <div className="library-list">{filtered.map(item => <div className="template-row" key={item.id}>
        <button className="library-row" disabled={busy} onClick={() => void useTemplate(item.id)}>
          <span className="template-icon">{item.builtIn ? <ListChecks /> : <LayoutTemplate />}</span>
          <span className="library-row-text"><strong>{item.name}</strong>{item.description && <small>{item.description}</small>}</span>
          {item.builtIn && <ChevronRight aria-hidden="true" />}
        </button>
        {!item.builtIn && <ToolButton label={`删除模板 ${item.name}`} disabled={busy} onClick={() => setConfirm(item)}><Trash2 /></ToolButton>}
      </div>)}</div>}
    </div>
    <MotionLayer>{confirm ? <Confirm title="永久删除这份模板？" confirm={() => void removeTemplate(confirm)} cancel={() => setConfirm(undefined)}>
      已用这份模板创建的便签可以继续使用。
    </Confirm> : null}</MotionLayer>
  </Panel>
}
