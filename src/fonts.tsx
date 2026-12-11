import { useEffect, useState } from 'react'
import { invoke } from '@tauri-apps/api/core'
import { Check, Search } from 'lucide-react'
import { errorText } from './api'

type LocalFont = { name: string; family: string }

export function noteFontStack(family: string) {
  const quoted = family.replace(/[\\"]/g, '\\$&')
  return `"${quoted}", var(--default-font)`
}

export function FontPicker({ selected, select, defaultLabel = 'JetBrains Mono（内置）' }: {
  selected: string | null
  select: (font: string | null) => void
  defaultLabel?: string
}) {
  const [fonts, setFonts] = useState<LocalFont[]>()
  const [search, setSearch] = useState('')
  const [error, setError] = useState('')
  useEffect(() => {
    let active = true
    void invoke<LocalFont[]>('local_fonts').then(value => {
      if (active) setFonts(value)
    }).catch(value => {
      if (active) setError(errorText(value))
    })
    return () => { active = false }
  }, [])

  const query = search.trim().toLocaleLowerCase()
  const choices = fonts?.filter(font => [font.name, font.family].some(name => name.toLocaleLowerCase().includes(query)))
  return <section className="popover above font-picker" aria-label="便签字体">
    <label className="font-search"><Search />
      <input autoFocus type="search" aria-label="搜索本机字体" placeholder="搜索本机字体"
        value={search} onChange={event => setSearch(event.target.value)} />
    </label>
    <div className="font-options">
      {defaultLabel.toLocaleLowerCase().includes(query) && <button className="menu-row" data-current={!selected} onClick={() => select(null)}>
        <span>{defaultLabel}</span>{!selected && <Check />}
      </button>}
      {choices?.map(({ name, family }) => <button key={family} className="menu-row"
        data-current={selected === family} style={{ fontFamily: noteFontStack(family) }}
        data-tip={name === family ? name : `${name} (${family})`}
        onClick={() => select(family)}><span>{name}</span>{selected === family && <Check />}</button>)}
      {error && <p className="font-message error">{error}</p>}
      {!fonts && !error && <p className="font-message" role="status">正在读取字体…</p>}
      {choices?.length === 0 && !defaultLabel.toLocaleLowerCase().includes(query) && <p className="font-message" role="status">未找到匹配的字体</p>}
    </div>
  </section>
}
