import { useLayoutEffect, useState } from 'react'
import type { RefObject } from 'react'
import type { Editor } from '@tiptap/core'
import { useEditorState } from '@tiptap/react'
import { selectedImageInfo } from '../../editor/extensions'
import { clamp, editorContentWidth } from './utils'

type ImageToolbarProps = {
  editor: Editor
  scrollRef: RefObject<HTMLDivElement | null>
  onSetWidth: (pos: number, percent: number) => void
  onReplace: (pos: number) => void
  onDelete: (pos: number) => void
}

type ImageRect = { left: number; top: number; bottom: number; width: number }
const WIDTH_PRESETS = [25, 50, 75, 100] as const
const TOOLBAR_WIDTH = 236

export function ImageToolbar({ editor, scrollRef, onSetWidth, onReplace, onDelete }: ImageToolbarProps) {
  const selected = useEditorState({
    editor,
    selector: ({ editor: current }) => {
      const info = selectedImageInfo(current)
      if (!info) return null
      return {
        pos: info.pos,
        src: String(info.node.attrs.src ?? ''),
        width: info.node.attrs.width ? Number(info.node.attrs.width) : null,
        height: info.node.attrs.height ? Number(info.node.attrs.height) : null,
      }
    },
  })
  const [rect, setRect] = useState<ImageRect | null>(null)
  const pos = selected?.pos
  const widthAttr = selected?.width
  const heightAttr = selected?.height
  const srcAttr = selected?.src

  useLayoutEffect(() => {
    if (pos === undefined) {
      setRect(null)
      return
    }
    const update = () => {
      const dom = editor.view.nodeDOM(pos) as HTMLElement | null
      if (!dom) {
        setRect(null)
        return
      }
      const target = dom.tagName === 'IMG' ? dom : dom.querySelector('img') ?? dom
      const bounds = target.getBoundingClientRect()
      setRect({ left: bounds.left, top: bounds.top, bottom: bounds.bottom, width: bounds.width })
    }
    update()
    window.addEventListener('resize', update)
    const scrollElement = scrollRef.current
    scrollElement?.addEventListener('scroll', update, { passive: true })
    return () => {
      window.removeEventListener('resize', update)
      scrollElement?.removeEventListener('scroll', update)
    }
  }, [editor, pos, widthAttr, heightAttr, srcAttr, scrollRef])

  if (pos === undefined || !selected || !rect) return null
  const contentWidth = editorContentWidth(editor)
  const left = clamp(rect.left, 8, Math.max(8, window.innerWidth - TOOLBAR_WIDTH - 8))
  const top = rect.top < 112 ? rect.bottom + 8 : rect.top - 38

  return (
    <div
      className="image-toolbar"
      role="toolbar"
      aria-label="图片操作"
      style={{ left, top }}
      onMouseDown={event => event.preventDefault()}
    >
      {WIDTH_PRESETS.map(percent => {
        const expected = Math.round(contentWidth * percent / 100)
        const active = selected.width !== null && Math.abs(selected.width - expected) <= 2
        return (
          <button
            key={percent}
            type="button"
            title={`图片宽度 ${percent}%`}
            aria-label={`图片宽度 ${percent}%`}
            data-active={active || undefined}
            onClick={() => onSetWidth(pos, percent)}
          >
            {percent}%
          </button>
        )
      })}
      <span className="image-toolbar-separator" />
      <button type="button" onClick={() => onReplace(pos)}>替换</button>
      <button type="button" className="danger" onClick={() => onDelete(pos)}>删除</button>
    </div>
  )
}