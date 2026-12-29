import { createRoot } from 'react-dom/client'
import { useEffect, useMemo, useRef, useState, type CSSProperties } from 'react'
import { EditorContent, useEditor } from '@tiptap/react'
import { exitSuggestion } from '@tiptap/suggestion'
import { Bell, ChevronDown, ChevronUp, X } from 'lucide-react'
import { extensions, followLink, linkHref, selectedImage, slashKey, stripPastedMarkup } from './editor'
import { clipboardTextParser } from './markdown'
import { FormatBar } from './format'
import { ToolButton, Tooltips } from './shared/ui'
import { MotionLayer } from './shared/motion'
import { clipboard, importPictures, openDocument, saveImage, snapshot, type DocumentData } from './document'
import { findInNote } from './find'
import { host } from './bridge/host'
import { Library, type LibraryData } from './library'
import { Settings, type SettingsData } from './settings'
import { NoteActions, type NoteState } from './note-actions'
import './style.css'
import './note-actions.css'
import './shared/panel.css'
import './library.css'
import './settings.css'

type Note = DocumentData & NoteState
type LinkForm = { href: string; text: string; from: number; to: number }

function fileData(file: File): Promise<string> {
  return new Promise((resolve, reject) => {
    const reader = new FileReader()
    reader.onload = () => resolve(String(reader.result).split(',')[1])
    reader.onerror = () => reject(reader.error)
    reader.readAsDataURL(file)
  })
}

function StickyNote({ initial }: { initial: Note }) {
  const [note, setNote] = useState<NoteState>(initial)
  const [menu, setMenu] = useState<string | null>(null)
  const [link, setLink] = useState<LinkForm | null>(null)
  const [error, setError] = useState('')
  const [status, setStatus] = useState('已保存')
  const [find, setFind] = useState<string | null>(null)
  const file = useRef<HTMLInputElement>(null)
  const replaceImage = useRef(false)
  const editLinkRef = useRef(() => {})
  const content = useMemo(() => openDocument(initial), [initial])
  const editor = useEditor({
    content,
    extensions: extensions(() => editLinkRef.current(), () => setMenu('insert')),
    editable: initial.editing,
    autofocus: initial.editing ? 'end' : false,
    editorProps: {
      attributes: { 'aria-label': '便签内容', role: 'textbox', 'aria-multiline': 'true', spellcheck: 'false' },
      transformPastedHTML: stripPastedMarkup,
      clipboardTextParser,
      handleDOMEvents: {
        copy: clipboard,
        cut: clipboard,
        paste: (view, event) => {
          const html = event.clipboardData?.getData('text/html') || ''
          if (/<img\b[^>]*\bsrc=["']data:image\//i.test(html)) {
            event.preventDefault()
            void importPictures(html).then(markup => {
              if (!view.isDestroyed) view.pasteHTML(markup)
            }).catch(report)
            return true
          }
          const files = Array.from(event.clipboardData?.files || []).filter(item => item.type.startsWith('image/'))
          if (files.length === 0) return false
          event.preventDefault()
          void insertImages(files)
          return true
        },
        dragover: (_view, event) => {
          if (!event.dataTransfer?.types.includes('Files')) return false
          event.preventDefault()
          return true
        },
        drop: (view, event) => {
          const files = Array.from(event.dataTransfer?.files || [])
          if (files.length === 0) return false
          event.preventDefault()
          const position = view.posAtCoords({ left: event.clientX, top: event.clientY })
          void insertImages(files, false, position?.pos)
          return true
        },
      },
      handleClick: (_view, _position, event) => followLink(event),
    },
    enablePasteRules: false,
    onUpdate: ({ editor, transaction }) => {
      if (transaction.docChanged) void host.request('changed', snapshot(editor)).catch(report)
    },
  })
  editLinkRef.current = showLinkForm
  function report(value: unknown) { setError(value instanceof Error ? value.message : String(value)) }
  function toggle(name: string) { setMenu(menu === name ? null : name) }

  function copyMarkdown() {
    if (!editor) return
    const { selection, doc } = editor.state
    const content = selection.empty ? doc.content : selection.content().content
    host.command('markdown', editor.markdown!.serialize({ type: 'doc', content: content.toJSON() ?? [] }))
  }

  useEffect(() => {
    if (!editor) return
    const receive = (event: Event) => {
      const { name, data } = (event as CustomEvent).detail
      if (name === 'state') {
        setNote(data)
        if (editor.isEditable !== data.editing) {
          editor.setEditable(data.editing, false)
          if (data.editing) editor.commands.focus()
          else setMenu(null)
        }
      } else if (name === 'status') setStatus(data.value)
      else if (name === 'find') setFind('')
      else if (name === 'dismiss') setMenu(null)
      else if (name === 'actions') setMenu(current => current === 'actions' ? null : 'actions')
    }
    window.addEventListener('hostmessage', receive)
    host.command('mounted')
    return () => window.removeEventListener('hostmessage', receive)
  }, [editor])

  useEffect(() => {
    const key = (e: KeyboardEvent) => {
      if (e.isComposing || e.keyCode === 229 || editor?.view.composing || e.defaultPrevented) return
      if (e.ctrlKey && !e.shiftKey && e.key.toLowerCase() === 's') host.command('save')
      else if (e.ctrlKey && e.key.toLowerCase() === 'f') setFind('')
      else if (e.key === 'Escape') {
        if (link) setLink(null)
        else if (menu) { setMenu(null); if (editor?.isEditable) editor.commands.focus() }
        else if (find !== null) { setFind(null); findInNote(editor, '') }
        else if (editor && slashKey.getState(editor.state)?.active) exitSuggestion(editor.view, slashKey)
        else host.command('collapse')
      } else return
      e.preventDefault()
      e.stopPropagation()
    }
    // ProseMirror consumes Escape even without a suggestion. Handle the
    // window shortcuts before the editor, leaving IME composition alone.
    window.addEventListener('keydown', key, true)
    return () => window.removeEventListener('keydown', key, true)
  })

  function showLinkForm() {
    if (!editor) return
    setMenu(null)
    if (editor.isActive('link')) editor.commands.extendMarkRange('link')
    const { from, to } = editor.state.selection
    setLink({ from, to, text: editor.state.doc.textBetween(from, to), href: editor.getAttributes('link').href || '' })
  }

  async function insertImages(files: File[], replace = false, position?: number) {
    if (!editor) return
    const selected = replace ? selectedImage(editor) : null
    try {
      const images = []
      for (const file of files) {
        if (file.size > 10 * 1024 * 1024) throw new Error('图片不能超过 10 MB')
        const src = await saveImage('data:' + file.type + ';base64,' + await fileData(file))
        images.push({ type: 'image', attrs: { src, alt: file.name } })
      }
      const chain = editor.chain().focus()
      if (selected && editor.state.doc.nodeAt(selected.from) === selected.node) {
        chain.insertContentAt({ from: selected.from, to: selected.to }, images).run()
      } else if (position !== undefined) {
        chain.insertContentAt(Math.min(position, editor.state.doc.content.size), images).run()
      } else {
        chain.insertContent(images).run()
      }
      setMenu(null)
    } catch (error) { report(error) }
  }

  function selectImage(replace = false) {
    replaceImage.current = replace
    file.current?.click()
  }

  const family = note.font ? JSON.stringify(note.font) + ', var(--default-font)' : undefined
  function beginEditing() {
    if (editor && !editor.isEditable) {
      editor.setEditable(true, false)
      host.command('edit')
    }
  }
  return <main className="sticky" data-editing={note.editing} style={{ '--paper': note.paper, '--ink': note.ink, '--size': note.size + 'pt' } as CSSProperties}>
    {editor && <FormatBar editor={editor} beginEditing={beginEditing} menu={menu} toggle={toggle} close={() => setMenu(null)}
      overlaysEnabled={!link && !error} editLink={showLinkForm} selectImage={selectImage} status={status}
      reminder={note.reminder && <button className="reminder-status" data-tip={note.reminder}
        onClick={() => host.command('reminder')}><Bell /><span>{note.reminder}</span></button>} />}
    <MotionLayer>{menu === 'actions' && <NoteActions note={note} close={() => setMenu(null)} copy={copyMarkdown} />}</MotionLayer>
    {find !== null && <div className="find">
      <input autoFocus placeholder="查找当前便签" aria-label="查找当前便签" value={find}
        onChange={e => { setFind(e.target.value); findInNote(editor, e.target.value) }}
        onKeyDown={e => { if (e.key === 'Enter') findInNote(editor, find, e.shiftKey ? -1 : 1) }} />
      <ToolButton label="上一处" onClick={() => findInNote(editor, find, -1)}><ChevronUp /></ToolButton>
      <ToolButton label="下一处" onClick={() => findInNote(editor, find, 1)}><ChevronDown /></ToolButton>
      <ToolButton label="关闭查找" onClick={() => { setFind(null); findInNote(editor, '') }}><X /></ToolButton>
    </div>}
    <div className="note-body" style={{ fontFamily: family }}
      onPointerDown={() => {
        setMenu(null)
        beginEditing()
      }} onContextMenu={event => {
      if (!editor || !(event.target instanceof HTMLImageElement)) return
      const pos = editor.view.posAtDOM(event.target, 0)
      const imagePos = editor.state.doc.nodeAt(pos)?.type.name === 'image' ? pos : pos - 1
      if (editor.state.doc.nodeAt(imagePos)?.type.name !== 'image') return
      event.preventDefault()
      editor.commands.setNodeSelection(imagePos)
      toggle('more')
    }}>
      <EditorContent editor={editor} />
    </div>
    <MotionLayer>{link && editor ? <div className="modal-shade"><form className="dialog" onSubmit={event => {
      event.preventDefault()
      const href = linkHref(link.href)
      if (!href) { report('请输入有效的网址或邮箱地址'); return }
      const chain = editor.chain().focus().setTextSelection({ from: link.from, to: link.to })
      if (link.from === link.to) chain.insertContent({
        type: 'text', text: link.text.trim() || href, marks: [{ type: 'link', attrs: { href } }],
      }).run()
      else chain.setLink({ href }).run()
      setLink(null)
    }}>
      <strong>链接</strong>
      <input autoFocus required aria-label="链接地址" placeholder="https:// 或邮箱地址" value={link.href}
        onChange={event => setLink({ ...link, href: event.target.value })} />
      {link.from === link.to && <input aria-label="显示文字" placeholder="显示文字" value={link.text}
        onChange={event => setLink({ ...link, text: event.target.value })} />}
      <div className="dialog-actions">
        {editor.isActive('link') && <button type="button" onClick={() => {
          editor.chain().focus().unsetLink().run()
          setLink(null)
        }}>移除链接</button>}
        <button type="button" onClick={() => setLink(null)}>取消</button><button className="primary">保存</button>
      </div>
    </form></div> : null}</MotionLayer>
    <MotionLayer>{error ? <button className="error-toast" onClick={() => setError('')} data-tip="关闭提示">{error} <span>×</span></button> : null}</MotionLayer>
    <input ref={file} type="file" accept="image/png,image/jpeg,image/webp,image/gif" multiple hidden onChange={event => {
      const files = Array.from(event.target.files || [])
      if (files.length) void insertImages(replaceImage.current ? files.slice(0, 1) : files, replaceImage.current)
      event.target.value = ''
    }} />
  </main>
}

const root = createRoot(document.getElementById('root')!)
host.connect((name, data) => {
  if (name !== 'init') {
    window.dispatchEvent(new CustomEvent('hostmessage', { detail: { name, data } }))
    return
  }
  const initial = data as unknown as LibraryData | SettingsData | (Note & { page?: 'note' })
  const page = initial.page === 'library' ? <Library initial={initial} />
    : initial.page === 'settings' ? <Settings initial={initial} /> : <StickyNote initial={initial} />
  root.render(<>{page}<Tooltips /></>)
})
