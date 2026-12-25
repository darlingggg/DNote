import type { ButtonHTMLAttributes, ReactNode } from 'react'

export function ToolButton({ label, active, className = '', children, ...props }:
  ButtonHTMLAttributes<HTMLButtonElement> & { label: string; active?: boolean; children: ReactNode }) {
  return (
    <button
      type="button"
      className={`tool ${className}`.trim()}
      title={label}
      aria-label={label}
      data-active={active || undefined}
      {...props}
    >
      {children}
    </button>
  )
}