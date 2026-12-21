import { useEffect, useMemo, useRef, useState } from 'react'
import { invoke } from '@tauri-apps/api/core'
import { emitTo, listen } from '@tauri-apps/api/event'
import { getCurrentWindow } from '@tauri-apps/api/window'
import { getCurrentWebviewWindow } from '@tauri-apps/api/webviewWindow'
import { EditorContent, useEditor } from '@tiptap/react'
import type { Node as EditorNode } from '@tiptap/pm/model'
import { Bell, ChevronLeft, ChevronRight, CircleCheck, ClipboardCopy, ClipboardPlus, Ellipsis, EyeOff, Grip, LayoutTemplate, Palette, Pin, PinOff, Plus, SlidersHorizontal, Trash2 } from 'lucide-react'
import { appAction, colors, completionStamps, customColorStyle, errorText, formatDate, hasNoteContent, noteAction } from './api'
import type { Change, CompletionStamp, Note } from './api'
import { extensions, followLink, linkHref, selectedImage, stripPastedMarkup } from './editor'
import { clipboardTextParser, copyMarkdown, copyWithAttachments } from './markdown'
import { FormatBar } from './format'
import { FontPicker, noteFontStack } from './fonts'
import { Reminder } from './reminder'
import { Confirm, NoteActions, ResizeHandles, ToolButton } from './ui'
import { animateSurface, dissolveSurface, MotionLayer } from './motion'

type LinkForm = { href: string; text: string; from: number; to: number }
const focusOnReady = (globalThis as { dstickyFocus?: boolean }).dstickyFocus ?? true
const extraColors = ['#F7C8A8', '#E5D8FA', '#CBCBFA', '#B7E3E4', '#DCECBC', '#F5C0D8', '#E9DED4', '#DFE1E8', '#FFFFFF', '#3E4254']

function fileData(file: File): Promise<string> {
  return new Promise((resolve, reject) => {
    const reader = new FileReader()
    reader.onload = () => resolve(String(reader.result).split(',')[1])
    reader.onerror = () => reject(reader.error)
    reader.readAsDataURL(file)
  })
}

function afterPaint() {
  return new Promise<number>(resolve => {
    requestAnimationFrame(() => requestAnimationFrame(resolve))
  })
}

function countTasks(doc: EditorNode) {
  let total = 0
  let done = 0
  doc.descendants(node => {
    if (node.type.name === 'taskItem') {
      total++
      if (node.attrs.checked === true) done++
    }
  })
  return { done, total }
}

export function StickyNote({ initial }: { initial: Note }) {
  const [note, setNote] = useState(initial)
  const [title, setTitle] = useState(initial.title)
  const titleDraft = useRef(initial.title)
  const [defaultFont, setDefaultFont] = useState<string | null>(null)
  const family = note.fontFamily || defaultFont
  useEffect(() => {
    let changed = false
    const listener = listen<string | null>('default-font-changed', ({ payload }) => { changed = true; setDefaultFont(payload) })
    void listener.then(() => invoke<string | null>('default_note_font')).then(font => { if (!changed) setDefaultFont(font) }).catch(report)
    return () => { changed = true; void listener.then(stop => stop()) }
  }, [])
  const [menu, setMenu] = useState<string | null>(null)
  const [confirm, setConfirm] = useState(false)
  const [deleting, setDeleting] = useState(false)
  const [link, setLink] = useState<LinkForm | null>(null)
  const [error, setError] = useState('')
  const [status, setStatus] = useState('已保存')
  const [stamp, setStamp] = useState<{ kind: CompletionStamp; revision: number } | null>(null)
  const stampKind = useRef<CompletionStamp>('done')
  useEffect(() => {
    let updated = false
    const listener = listen<CompletionStamp>('completion-stamp-changed', ({ payload }) => {
      updated = true
      stampKind.current = payload
    })
    void listener.then(() => invoke<CompletionStamp>('completion_stamp')).then(kind => {
      if (!updated) stampKind.current = kind
    }).catch(report)
    return () => { updated = true; void listener.then(stop => stop()) }
  }, [])
  useEffect(() => {
    if (!stamp) return
    const timer = setTimeout(() => setStamp(null), 1650)
    return () => clearTimeout(timer)
  }, [stamp])
  const [templateName, setTemplateName] = useState('')
  const [savingTemplate, setSavingTemplate] = useState(false)
  const [opacity, setOpacity] = useState<number | null>(null)
  const [colorInput, setColorInput] = useState('')
  const [focused, setFocused] = useState(focusOnReady)
  const [hovered, setHovered] = useState(false)
  const [expandedFrom, setExpandedFrom] = useState<Note['edge']>(null)
  const paper = useRef<HTMLElement>(null)
  const hiding = useRef<Animation | undefined>(undefined)
  const acting = useRef(false)
  const file = useRef<HTMLInputElement>(null)
  const replaceImage = useRef(false)
  const revision = useRef(0)
  const persisted = useRef(0)
  const pending = useRef<ReturnType<typeof setTimeout> | undefined>(undefined)
  const queue = useRef(Promise.resolve())
  const editLinkRef = useRef(() => {})
  const editorExtensions = useMemo(() => extensions(() => editLinkRef.current(), () => setMenu('insert')), [])
  const editor = useEditor({
    content: initial.doc,
    extensions: editorExtensions,
    editorProps: {
      attributes: { 'aria-label': '便签内容', role: 'textbox', 'aria-multiline': 'true', spellcheck: 'false' },
      transformPastedHTML: stripPastedMarkup,
      clipboardTextParser,
      handleDOMEvents: {
        copy: (view, event) => copyWithAttachments(view, event, report),
        paste: (_view, event) => {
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
      handleClick: (_view, _position, event) => followLink(event, report),
    },
    enablePasteRules: false,
    onUpdate: ({ transaction }) => {
      scheduleSave()
      const { total, done } = countTasks(transaction.doc)
      if (!total || total !== done) { setStamp(null); return }
      const previous = countTasks(transaction.before)
      if (previous.total === total && previous.done === done - 1) {
        setStamp(current => ({ kind: stampKind.current, revision: (current?.revision ?? 0) + 1 }))
      }
    },
    onBlur: () => { void flush().catch(() => {}) },
  })
  editLinkRef.current = showLinkForm

  function report(value: unknown) { setError(errorText(value)) }

  function scheduleSave() {
    revision.current++
    setStatus('保存中…')
    clearTimeout(pending.current)
    pending.current = setTimeout(() => { void flush().catch(() => {}) }, 240)
  }

  function flush() {
    clearTimeout(pending.current)
    if (!editor || persisted.current === revision.current) return queue.current
    const version = revision.current
    const doc = editor.getJSON()
    const preview = editor.getText({ blockSeparator: ' ' }).trim()
    const title = titleDraft.current
    const save = queue.current.catch(() => {}).then(async () => {
      if (persisted.current >= version) return
      try {
        await invoke('save_document', { id: initial.id, doc, preview, title })
        persisted.current = version
        if (revision.current === version) setStatus('已保存')
      } catch (error) {
        setStatus('保存失败')
        report(error)
        throw error
      }
    })
    queue.current = save
    return save
  }

  useEffect(() => {
    if (!editor) return
    const gone = [
      getCurrentWebviewWindow().listen<Note>('note-state', ({ payload }) => {
        if (payload.id !== initial.id) return
        setNote(payload)
      }),
      getCurrentWebviewWindow().listen('note-shown', () => {
        hiding.current?.cancel()
        animateSurface(paper.current, true)
      }),
      getCurrentWebviewWindow().listen('note-will-hide', () => {
        void flush().catch(() => {})
        hiding.current?.cancel()
        const motion = animateSurface(paper.current, false)
        hiding.current = motion
        void Promise.resolve(motion?.finished).then(() => invoke('note_hidden')).catch(() => {}).finally(() => {
          if (hiding.current === motion) {
            motion?.cancel()
            hiding.current = undefined
          }
        })
      }),
      getCurrentWebviewWindow().listen('note-dropped-for-deletion', requestDelete),
      getCurrentWebviewWindow().listen<NonNullable<Note['edge']>>('note-expanded', ({ payload }) => {
        setExpandedFrom(payload)
        editor.commands.focus()
        void afterPaint().then(() => invoke('note_presented')).catch(report)
      }),
      listen('flush-document', () => { void flush().catch(() => {}) }),
      listen<string>('save-before-update', async ({ payload }) => {
        const label = getCurrentWindow().label
        try {
          await flush()
        } catch (value) {
          await emitTo('about', 'update-save-result', { request: payload, label, error: errorText(value) })
          return
        }
        await emitTo('about', 'update-save-result', { request: payload, label })
      }),
      listen<string>('app-error', event => report(event.payload)),
      getCurrentWebviewWindow().listen<string>('app-error', event => report(event.payload)),
      getCurrentWindow().onFocusChanged(({ payload }) => {
        setFocused(payload)
        if (!payload) {
          setMenu(null)
          void flush().catch(() => {})
        }
      }),
    ]
    void Promise.all(gone).then(() => invoke('ready', { focus: focusOnReady })).then(() => {
      if (focusOnReady) editor.commands.focus('start')
      return afterPaint().then(() => invoke('note_presented'))
    }).catch(report)
    return () => { hiding.current?.cancel(); gone.forEach(unlisten => void unlisten.then(stop => stop())); clearTimeout(pending.current) }
  }, [editor])


  useEffect(() => {
    function dismiss(event: KeyboardEvent) {
      if (event.key !== 'Escape') return
      setMenu(null)
      setLink(null)
      setConfirm(false)
    }
    window.addEventListener('keydown', dismiss)
    return () => window.removeEventListener('keydown', dismiss)
  }, [])

  function toggle(value: string) { setMenu(current => current === value ? null : value) }

  async function change(change: Change) {
    try {
      setNote(await invoke<Note>('change_note', { id: initial.id, change }))
      if (change.kind !== 'opacity') setMenu(null)
    } catch (error) { report(error) }
    finally { if (change.kind === 'opacity') setOpacity(null) }
  }

  function openAppearance() {
    setColorInput(note.customColor ?? '')
    toggle('appearance')
  }

  function requestDelete() {
    if (acting.current) return
    setMenu(null)
    if (titleDraft.current.trim() || hasNoteContent(editor?.getJSON() ?? initial.doc)) setConfirm(true)
    else void perform('delete')
  }

  async function perform(action: 'new' | 'hide' | 'archive' | 'delete') {
    if (acting.current) return
    acting.current = true
    let exit: ReturnType<typeof dissolveSurface>
    if (action === 'delete') setDeleting(true)
    try {
      await flush()
      setConfirm(false)
      setMenu(null)
      if (action === 'new') await appAction('new')
      else {
        if (action === 'delete') exit = dissolveSurface(paper.current)
        if (action === 'archive') exit = animateSurface(paper.current, false)
        await exit?.finished
        await noteAction(initial.id, action)
      }
    } catch (error) { report(error) }
    finally {
      exit?.cancel()
      acting.current = false
      if (action === 'delete') setDeleting(false)
    }
  }

  async function saveTemplate() {
    if (savingTemplate || !templateName.trim()) return
    setSavingTemplate(true)
    try {
      await flush()
      await invoke('save_template', { id: initial.id, name: templateName })
      setMenu(null)
    } catch (error) { report(error) }
    finally { setSavingTemplate(false) }
  }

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
        const src = await invoke<string>('add_image', { id: initial.id, payload: await fileData(file) })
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

  return <main ref={paper} className="sticky" inert={deleting} data-color={note.color} data-expanded-from={expandedFrom ?? undefined}
    style={customColorStyle(note.customColor)}
    data-controls={focused || hovered || !!menu || !!link || confirm}
    onAnimationEnd={event => { if (event.animationName === 'unfold-note') setExpandedFrom(null) }}
    onPointerDownCapture={event => {
      if (event.altKey && event.button === 0 && !link && !confirm) {
        event.preventDefault()
        event.stopPropagation()
        void getCurrentWindow().startResizeDragging('SouthEast').catch(report)
      }
    }}
    onPointerEnter={() => setHovered(true)} onPointerLeave={() => setHovered(false)}>
    <div className="paper-surface" style={{ opacity: (opacity ?? note.opacity) / 100 }} />
    <header className="note-bar">
      <div className="drag-zone" data-tip="拖动移动 · Alt + 拖动调整大小" onContextMenu={event => {
        event.preventDefault()
        openAppearance()
      }} onPointerDown={event => {
        if (event.button === 0) {
          event.preventDefault()
          setMenu(null)
          const scale = window.devicePixelRatio
          void invoke('start_note_drag', {
            id: note.id, x: Math.round(event.clientX * scale), y: Math.round(event.clientY * scale),
          }).catch(report)
        }
      }}><Grip /></div>
      <input className="note-title" aria-label="便签标题" placeholder="添加标题" value={title} maxLength={120}
        onFocus={() => setMenu(null)} onChange={event => {
          titleDraft.current = event.target.value
          setTitle(titleDraft.current)
          scheduleSave()
        }} onBlur={() => {
          const trimmed = titleDraft.current.trim()
          if (trimmed !== titleDraft.current) {
            titleDraft.current = trimmed
            setTitle(trimmed)
            scheduleSave()
          }
          void flush().catch(() => {})
        }} onKeyDown={event => {
          if (event.key !== 'Enter' || event.nativeEvent.isComposing || event.keyCode === 229 || !editor) return
          event.preventDefault()
          editor.commands.focus('start')
        }} />
      <div className="top-tools" onMouseDown={event => event.preventDefault()}>
        <ToolButton label="新建便签" aria-haspopup="dialog" aria-expanded={menu === 'new'} onClick={() => toggle('new')}><Plus /></ToolButton>
        <ToolButton label={note.pinned ? '取消置顶' : '置顶便签'} active={note.pinned}
          onClick={() => void change({ kind: 'pinned', value: !note.pinned })}>{note.pinned ? <Pin /> : <PinOff />}</ToolButton>
        <ToolButton label="完成并归档" onClick={() => void perform('archive')}><CircleCheck /></ToolButton>
        <ToolButton label="更多便签操作" aria-haspopup="dialog" aria-expanded={menu === 'actions' || menu === 'content-actions'} onClick={() => toggle('actions')}><Ellipsis /></ToolButton>
      </div>
    </header>
    {menu === 'new' && <NoteActions label="新建便签" close={() => setMenu(null)}>
      <button onClick={() => void perform('new')}><Plus />空白便签</button>
      <button onClick={() => { setMenu(null); void appAction('templates').catch(report) }}><LayoutTemplate />从模板新建</button>
      <button onClick={() => { setMenu(null); void appAction('clipboard').catch(report) }}><ClipboardPlus />从剪贴板新建</button>
    </NoteActions>}
    {menu === 'actions' && <NoteActions close={() => setMenu(null)} footer={
      <button className="sheet-delete" onClick={requestDelete} aria-label="永久删除便签"><Trash2 />删除</button>
    }>
      <div className="sheet-quick" role="group" aria-label="常用操作">
        <button onClick={openAppearance} title="换色与透明度"><Palette />外观</button>
        <button onClick={() => setMenu('reminder')} title={note.reminderAt ? '编辑提醒' : '设置提醒'}><Bell />提醒</button>
        <button onClick={() => void perform('hide')} title="暂时收起"><EyeOff />收起</button>
      </div>
      <button aria-haspopup="dialog" onClick={() => setMenu('content-actions')}><ClipboardCopy />复制与模板<ChevronRight className="sheet-disclosure" /></button>
    </NoteActions>}
    {menu === 'content-actions' && <NoteActions label="复制与模板" close={() => setMenu(null)}>
      <button className="sheet-back" aria-label="返回便签操作" onClick={() => setMenu('actions')}><ChevronLeft />返回</button>
      {editor && <button onMouseDown={event => event.preventDefault()} onClick={() => {
        void copyMarkdown(editor).then(() => setMenu(null)).catch(report)
      }}><ClipboardCopy />复制为 Markdown</button>}
      <button onClick={() => {
        setTemplateName(titleDraft.current.trim().slice(0, 48))
        setMenu('save-template')
      }}><LayoutTemplate />存为模板</button>
    </NoteActions>}
    {editor && <FormatBar editor={editor} menu={menu} toggle={toggle} close={() => setMenu(null)}
      overlaysEnabled={focused && !link && !confirm && !error}
      editLink={showLinkForm} selectImage={selectImage} status={status}
      reminder={note.reminderAt ? <button className="reminder-status" data-tip={formatDate(note.reminderAt)}
        onClick={() => toggle('reminder')}><Bell /><span>{note.reminderFired ? '提醒已到' : formatDate(note.reminderAt)}</span></button> : null} />}
    <div className="note-body" style={family ? { fontFamily: noteFontStack(family) } : undefined}
      onPointerDown={() => setMenu(null)} onContextMenu={event => {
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
    <MotionLayer>{stamp && <div key={stamp.revision} className="completion-stamp" role="status">
      <CircleCheck />{completionStamps[stamp.kind]}
    </div>}</MotionLayer>
    <MotionLayer>{menu === 'font' && <FontPicker selected={note.fontFamily} defaultLabel={`跟随偏好设置 · ${defaultFont || 'JetBrains Mono'}`}
      select={value => void change({ kind: 'fontFamily', value })} />}</MotionLayer>
    <MotionLayer>{menu === 'save-template' && <div className="modal-shade" onPointerDown={event => {
      if (event.target === event.currentTarget && !savingTemplate) setMenu(null)
    }}><form className="dialog template-dialog" role="dialog" aria-modal="true" aria-label="存为模板" onSubmit={event => {
      event.preventDefault(); void saveTemplate()
    }}>
      <strong>存为模板</strong>
      <input autoFocus value={templateName} maxLength={48} aria-label="模板名称" placeholder="模板名称"
        disabled={savingTemplate} onChange={event => setTemplateName(event.target.value)} />
      <div className="dialog-actions"><button type="button" disabled={savingTemplate} onClick={() => setMenu(null)}>取消</button>
        <button className="primary" disabled={savingTemplate || !templateName.trim()}>保存</button></div>
    </form></div>}</MotionLayer>
    <MotionLayer>{menu === 'reminder' && <Reminder at={note.reminderAt} fired={note.reminderFired}
      apply={value => void change({ kind: 'reminder', value })} close={() => setMenu(null)} />}</MotionLayer>
    <MotionLayer>{menu === 'appearance' && <div className="popover appearance">
      <div className="palette">{Object.entries(colors).map(([key, label]) =>
        <button key={key} type="button" className="swatch" data-color={key} data-selected={!note.customColor && note.color === key}
          data-tip={label} aria-label={label} onClick={() => void change({ kind: 'color', value: key as Note['color'] })} />)}
        {extraColors.map(color => <button key={color} type="button" className="swatch" style={{ backgroundColor: color }}
          data-selected={note.customColor === color} aria-label={color} data-tip={color}
          onClick={() => void change({ kind: 'customColor', value: color })} />)}
      </div>
      <form className="custom-color" onSubmit={event => {
        event.preventDefault()
        const value = '#' + colorInput.trim().replace(/^#/, '')
        void change({ kind: 'customColor', value })
      }}>
        <input aria-label="自定义颜色" placeholder="#RRGGBB" value={colorInput} maxLength={7}
          onChange={event => setColorInput(event.target.value)} />
        <button type="submit" disabled={!/^#?[\da-f]{6}$/i.test(colorInput.trim())}>应用</button>
      </form>
      <label className="opacity-label"><SlidersHorizontal />透明度 <output>{opacity ?? note.opacity}%</output></label>
      <input type="range" min="35" max="100" value={opacity ?? note.opacity} aria-label="透明度"
        onChange={event => setOpacity(Number(event.target.value))}
        onPointerUp={event => void change({ kind: 'opacity', value: Number(event.currentTarget.value) })}
        onBlur={event => { if (opacity !== null) void change({ kind: 'opacity', value: Number(event.currentTarget.value) }) }}
        onKeyUp={event => { if (opacity !== null) void change({ kind: 'opacity', value: Number(event.currentTarget.value) }) }} />
    </div>}</MotionLayer>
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
    <MotionLayer>{confirm && <Confirm title="永久删除这张便签？" confirm={() => void perform('delete')} cancel={() => setConfirm(false)}>
      便签及其图片将被永久删除。
    </Confirm>}</MotionLayer>
    <MotionLayer>{error ? <button className="error-toast" onClick={() => setError('')} data-tip="关闭提示">{error} <span>×</span></button> : null}</MotionLayer>
    <input ref={file} type="file" accept="image/png,image/jpeg,image/webp,image/gif" multiple hidden onChange={event => {
      const files = Array.from(event.target.files || [])
      if (files.length) void insertImages(replaceImage.current ? files.slice(0, 1) : files, replaceImage.current)
      event.target.value = ''
    }} />
    <ResizeHandles />
  </main>
}
