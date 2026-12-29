import { useEffect, useRef, useState } from 'react'
import { Archive, ChevronLeft, ChevronRight, Database, FolderOpen, Keyboard, PanelRightClose, RotateCcw,
  SlidersHorizontal, StickyNote, Type } from 'lucide-react'
import { useHorizontalDrag } from '../shared/gestures'
import { host } from '../bridge/host'
import { usePanel } from '../shared/panel'
import { ToolButton } from '../shared/ui'
import './settings.css'

export interface SettingsData { page: 'settings'; font: string; dock: boolean; counts: string; active: number; stored: number }

export function Settings({ initial }: { initial: SettingsData }) {
  const { font, dock, counts, active, stored } = usePanel(initial)
  const [page, setPage] = useState('通用')
  const [detail, setDetail] = useState(false)
  const [slide, setSlide] = useState<number | null>(null)
  const back = useRef<HTMLButtonElement>(null)
  const last = useRef<HTMLButtonElement | null>(null)
  const drag = useHorizontalDrag<HTMLDivElement>(
    e => e.clientX - e.currentTarget.getBoundingClientRect().left < 40 ? 0 : null,
    (x, e) => setSlide(Math.min(1, Math.max(0, x / e.currentTarget.clientWidth))),
    (x, e) => {
      setSlide(null)
      if (x !== null && x > e.currentTarget.clientWidth * .28) setDetail(false)
    },
  )
  useEffect(() => {
    if (detail) back.current?.focus({ preventScroll: true })
    else last.current?.focus({ preventScroll: true })
  }, [detail])
  const sections = [
    { name: '通用', icon: SlidersHorizontal, summary: '正文字体、边缘收纳' },
    { name: '快捷键', icon: Keyboard, summary: '新建、显示和隐藏便签' },
    { name: '本地数据', icon: Database, summary: counts },
  ]
  return <main className="panel settings" onKeyDown={e => { if (e.key === 'Escape') setDetail(false) }}>
    <nav className="settings-index" inert={detail} data-tracking={slide !== null}
      style={{ transform: 'translateX(' + (detail ? ((slide ?? 0) - 1) * 26 : 0) + '%)' }} aria-label="偏好设置">{sections.map(({ name, icon: Icon, summary }) =>
      <button key={name} onClick={event => {
        last.current = event.currentTarget
        if (name === '快捷键') host.command('keys')
        else { setPage(name); setDetail(true) }
      }}>
        <span className="settings-icon"><Icon /></span>
        <span><strong>{name}</strong><small>{summary}</small></span><ChevronRight />
      </button>)}</nav>
    <div className="settings-detail" inert={!detail} data-tracking={slide !== null}
      style={{ transform: 'translateX(' + (detail ? (slide ?? 0) * 100 : 101) + '%)' }} {...drag}>
      <div className="detail-title"><button className="back" ref={back} onClick={() => setDetail(false)}><ChevronLeft />返回</button>
        <strong>{page}</strong></div>
      {page === '通用' ? <>
        <section>
          <div><Type /><strong>默认正文字体</strong>
            {font && <ToolButton label="恢复内置字体" onClick={() => host.command('resetFont')}><RotateCcw /></ToolButton>}
            <button className="system-button" onClick={() => host.command('font')}>{font || 'JetBrains Mono（内置）'}</button>
          </div>
          <label><PanelRightClose /><strong>拖到屏幕边缘时收纳便签</strong>
            <input role="switch" type="checkbox" checked={dock} onChange={e => host.command('dock', String(e.target.checked))} /></label>
        </section>
        <p>点击屏幕边缘的标签即可重新展开便签。</p>
      </> : <>
        <section>
          <div><StickyNote /><strong>使用中</strong>{active} 张</div>
          <div><Archive /><strong>已入库</strong>{stored} 张</div>
        </section>
        <p>便签和附件只保存在这台电脑上。</p>
        <button className="system-button" onClick={() => host.command('data')}><FolderOpen />打开数据目录</button>
      </>}
    </div>
  </main>
}
