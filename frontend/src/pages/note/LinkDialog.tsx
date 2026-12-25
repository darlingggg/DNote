import { useState } from 'react'
import type { FormEvent } from 'react'
import { normalizeLinkInput } from '../../editor/links'

export type LinkDialogState = {
  from: number
  to: number
  href: string
  label: string
  hasSelection: boolean
  editingLink: boolean
}

type LinkDialogProps = {
  dialog: LinkDialogState
  onClose: () => void
  onSubmit: (url: string, label: string) => void
  onRemove: () => void
}

export function LinkDialog({ dialog, onClose, onSubmit, onRemove }: LinkDialogProps) {
  const [href, setHref] = useState(dialog.href)
  const [label, setLabel] = useState(dialog.label)
  const [error, setError] = useState('')

  function submit(event: FormEvent) {
    event.preventDefault()
    const url = normalizeLinkInput(href)
    if (!url) {
      setError('请输入有效的网址或邮箱地址')
      return
    }
    onSubmit(url, label)
  }

  return (
    <div
      className="modal-shade"
      onPointerDown={event => { if (event.target === event.currentTarget) onClose() }}
    >
      <form className="overlay-panel link-dialog" onSubmit={submit} role="dialog" aria-label="链接">
        <strong className="dialog-title">链接</strong>
        <input
          autoFocus
          aria-label="链接地址"
          placeholder="https:// 或邮箱地址"
          value={href}
          onChange={event => { setHref(event.target.value); setError('') }}
        />
        {!dialog.hasSelection && (
          <input
            aria-label="显示文字"
            placeholder="显示文字"
            value={label}
            onChange={event => setLabel(event.target.value)}
          />
        )}
        {error && <small className="error" role="alert">{error}</small>}
        <div className="dialog-actions">
          {dialog.editingLink && (
            <button type="button" onClick={onRemove}>移除链接</button>
          )}
          <button type="button" onClick={onClose}>取消</button>
          <button type="submit" className="primary-button">保存</button>
        </div>
      </form>
    </div>
  )
}