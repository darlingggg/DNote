import { useEffect, useRef, useState } from 'react'
import { formatShortcutEvent, isModifierKey } from './shortcuts'

type Props = {
  value: string
  ariaLabel: string
  onChange: (value: string) => void
  onEditStart?: () => void
}

export default function ShortcutInput({ value, ariaLabel, onChange, onEditStart }: Props) {
  const [capturing, setCapturing] = useState(false)
  const buttonRef = useRef<HTMLButtonElement>(null)

  useEffect(() => {
    if (capturing) buttonRef.current?.focus()
  }, [capturing])

  const startCapture = () => {
    onEditStart?.()
    setCapturing(true)
  }

  const handleKeyDown = (event: React.KeyboardEvent<HTMLButtonElement>) => {
    if (!capturing) return
    if (isModifierKey(event.key)) {
      event.preventDefault()
      return
    }
    event.preventDefault()
    event.stopPropagation()
    if (event.key === 'Escape') {
      setCapturing(false)
      return
    }
    if (event.key === 'Backspace' && !event.ctrlKey && !event.altKey && !event.metaKey) {
      onChange('')
      setCapturing(false)
      return
    }
    const formatted = formatShortcutEvent(event)
    if (!formatted) return
    onChange(formatted)
    setCapturing(false)
  }

  return (
    <button
      ref={buttonRef}
      type="button"
      className={`prefs-shortcut-input${capturing ? ' capturing' : ''}`}
      aria-label={ariaLabel}
      onClick={startCapture}
      onKeyDown={handleKeyDown}
      onBlur={() => setCapturing(false)}
    >
      {capturing ? '按下快捷键…' : value || '未设置'}
    </button>
  )
}
