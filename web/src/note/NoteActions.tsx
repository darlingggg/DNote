import type { CSSProperties } from 'react'
import { Bell, Check, ClipboardCopy, EyeOff, Minus, Palette, PanelRightClose, Pencil, Plus, RotateCcw, Type } from 'lucide-react'
import { host } from '../bridge/host'
import { ToolButton } from '../shared/ui'
import './note-actions.css'

export type NoteState = { colors: string[]; opacity: number; ownFont: boolean; paper: string; ink: string; font: string; size: number; editing: boolean; reminder: string }

export function NoteActions({ note, close, copy }: { note: NoteState; close: () => void; copy: () => void }) {
  function action(name: string) {
    close()
    host.command(name)
  }
  return <div className="sheet-shade" onPointerDown={e => { if (e.target === e.currentTarget) close() }}>
    <div className="note-sheet" role="dialog" aria-label="便签操作" onMouseDown={e => {
      if (e.target instanceof Element && e.target.closest('button')) e.preventDefault()
    }}>
      <div className="sheet-quick">
        <button onClick={() => action('reminder')}><Bell />{note.reminder || '提醒'}</button>
        <button onClick={() => action('collapse')}><PanelRightClose />收纳</button>
        <button onClick={() => action('hide')}><EyeOff />暂时隐藏</button>
      </div>
      <div className="sheet-group">
        <div className="sheet-line"><span>纸张颜色</span>
          {note.colors.map((color, i) => <button key={color} className="paper-dot"
            aria-label={['奶油黄', '薄荷绿', '晴空蓝', '樱花粉'][i]} aria-pressed={note.paper === color}
            style={{ backgroundColor: color }} onClick={() => host.command('paper', String(i))}>
            {note.paper === color && <Check />}</button>)}
          <ToolButton label="自定义颜色" onClick={() => action('customPaper')}><Palette /></ToolButton>
        </div>
        <label className="sheet-line"><span>不透明度</span>
          <input type="range" min="35" max="100" value={note.opacity}
            style={{ '--progress': (note.opacity - 35) / 65 * 100 + '%' } as CSSProperties}
            onChange={e => host.command('opacity', e.target.value)} /><output>{note.opacity}%</output>
        </label>
        <div className="sheet-line">
          <button className="font-name" onClick={() => action('font')}><Type />{note.font || '默认字体'}</button>
          {note.ownFont && <ToolButton label="恢复默认字体" onClick={() => host.command('resetFont')}><RotateCcw /></ToolButton>}
          <div className="stepper">
            <ToolButton label="减小字号" disabled={note.size <= 10} onClick={() => host.command('size', String(note.size - 1))}><Minus /></ToolButton>
            <output>{note.size} pt</output>
            <ToolButton label="增大字号" disabled={note.size >= 22} onClick={() => host.command('size', String(note.size + 1))}><Plus /></ToolButton>
          </div>
        </div>
      </div>
      <div className="sheet-group">
        <button onClick={() => { close(); copy() }}><ClipboardCopy />复制为 Markdown</button>
        <button onClick={() => action(note.editing ? 'finish' : 'edit')}><Pencil />{note.editing ? '退出编辑' : '进入编辑'}</button>
      </div>
    </div>
  </div>
}
