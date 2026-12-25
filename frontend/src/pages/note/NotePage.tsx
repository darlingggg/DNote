import { useEffect, useMemo, useRef, useState } from 'react'
import type {
  CSSProperties,
  MouseEvent as ReactMouseEvent,
  PointerEvent as ReactPointerEvent,
} from 'react'
import type { Editor, JSONContent } from '@tiptap/core'
import { EditorContent, useEditor } from '@tiptap/react'
import type { Slice } from '@tiptap/pm/model'
import type { EditorView } from '@tiptap/pm/view'
import { Bell } from 'lucide-react'
import type {
  AiErrorPayload, AiResultPayload, AiShortcuts, AiShortcutsPayload, AttachmentDto, Bridge,
  ChromePayload, DefaultFontPayload, DraftParams, EditingPayload, NoteDto, NoteState,
  ReminderPayload, SaveStatePayload,
} from '../../bridge/types'
import { getBridge } from '../../bridge/client'
import { notePalette, paletteStyle } from '../../theme'
import { createNoteExtensions } from '../../editor/extensions'
import { legacyHtmlToTiptap } from '../../editor/legacyHtml'
import { looksLikeMarkdown, markdownToHtml, noteMarkdown } from '../../editor/markdown'
import { safeExternalUrl } from '../../editor/links'
import { matchesShortcut, parseShortcut } from '../../editor/shortcuts'
import { AiPanel, type AiAction, type AiPanelState } from './AiPanel'
import { AppearancePanel } from './AppearancePanel'
import { EditorToolbar, type ToolbarMenu } from './EditorToolbar'
import { FindBar } from './FindBar'
import { ImageToolbar } from './ImageToolbar'
import { InsertPalette, type PaletteAnchor, type PaletteState } from './InsertPalette'
import { LinkDialog, type LinkDialogState } from './LinkDialog'
import { ReminderPanel } from './ReminderPanel'
import { TopBar } from './TopBar'
import { filterSlashCommands, MAX_SLASH_FILTER, type SlashCommand } from './slashCommands'
import {
  copyText, editorContentWidth, errorMessage, fontFamilyValue, formatReminder,
  normalizeNewlines, selectionMatches,
} from './utils'
import './NotePage.css'

type SaveState = '保存中' | '已保存' | '保存失败'
type InitialContent = JSONContent | string
type EditorHandlers = {
  textInput: (view: EditorView, from: number, to: number, text: string) => boolean
  update: (current: Editor) => void
  selectionUpdate: (current: Editor) => void
  paste: (view: EditorView, event: ClipboardEvent) => boolean
  drop: (view: EditorView, event: DragEvent, slice: Slice, moved: boolean) => boolean
}

const MAX_IMAGE_BYTES = 10 * 1024 * 1024

type ResizeEdge = 'left' | 'right' | 'top' | 'bottom' | 'topLeft' | 'topRight' | 'bottomLeft' | 'bottomRight'

const RESIZE_HANDLES: { edge: ResizeEdge; name: string }[] = [
  { edge: 'top', name: 'top' },
  { edge: 'right', name: 'right' },
  { edge: 'bottom', name: 'bottom' },
  { edge: 'left', name: 'left' },
  { edge: 'topLeft', name: 'top-left' },
  { edge: 'topRight', name: 'top-right' },
  { edge: 'bottomLeft', name: 'bottom-left' },
  { edge: 'bottomRight', name: 'bottom-right' },
]

function contentForNote(note: NoteDto, attachments: AttachmentDto[]): InitialContent {
  const json = note.contentJson.trim()
  if (json) {
    try {
      const parsed = JSON.parse(json) as JSONContent
      if (parsed && typeof parsed === 'object' && !Array.isArray(parsed) && parsed.type === 'doc') return parsed
    } catch {
      // Fall back to the legacy HTML adapter below.
    }
  }
  return legacyHtmlToTiptap(note.contentHtml, note.id, attachments)
}

function readFileBase64(file: File): Promise<string> {
  if (file.size > MAX_IMAGE_BYTES) return Promise.reject(new Error('图片超过 10MB 上限'))
  return new Promise((resolve, reject) => {
    const reader = new FileReader()
    reader.onload = () => {
      const result = String(reader.result ?? '')
      const comma = result.indexOf(',')
      resolve(comma >= 0 ? result.slice(comma + 1) : result)
    }
    reader.onerror = () => reject(reader.error ?? new Error('读取图片失败'))
    reader.readAsDataURL(file)
  })
}

function measureImage(src: string, maxWidth: number): Promise<{ width: number; height: number | null }> {
  return new Promise(resolve => {
    const image = new Image()
    const fallback = () => resolve({ width: Math.min(320, maxWidth), height: null })
    image.onload = () => {
      const naturalWidth = image.naturalWidth
      const naturalHeight = image.naturalHeight
      if (!naturalWidth || !naturalHeight) {
        fallback()
        return
      }
      const width = Math.min(naturalWidth, maxWidth)
      resolve({ width, height: Math.round(width * naturalHeight / naturalWidth) })
    }
    image.onerror = fallback
    image.src = src
  })
}

function caretAnchor(view: EditorView, pos: number): PaletteAnchor {
  try {
    const coords = view.coordsAtPos(pos)
    return { left: coords.left, right: coords.right, top: coords.top, bottom: coords.bottom }
  } catch {
    return { left: 120, right: 120, top: 120, bottom: 120 }
  }
}

function selectionAnchor(editor: Editor, from: number, to: number): { x: number; y: number } | null {
  try {
    const start = editor.view.coordsAtPos(from)
    const end = editor.view.coordsAtPos(to)
    return { x: (start.left + end.right) / 2, y: end.bottom }
  } catch {
    return null
  }
}

export default function NotePage() {
  const [boot, setBoot] = useState<{ bridge: Bridge; state: NoteState } | null>(null)
  const [bootError, setBootError] = useState('')

  useEffect(() => {
    let active = true
    getBridge()
      .then(async bridge => ({ bridge, state: await bridge.request<NoteState>('getState') }))
      .then(result => {
        if (active) setBoot(result)
      })
      .catch(error => {
        if (active) setBootError(errorMessage(error))
      })
    return () => { active = false }
  }, [])

  if (!boot) return <div className="note-boot">{bootError}</div>
  return <NoteWindow bridge={boot.bridge} initial={boot.state} />
}

function NoteWindow({ bridge, initial }: { bridge: Bridge; initial: NoteState }) {
  const [note, setNote] = useState<NoteDto>(initial.note)
  const [editing, setEditing] = useState(initial.editing)
  const [defaultFontFamily, setDefaultFontFamily] = useState(initial.defaultFontFamily)
  const [aiShortcuts, setAiShortcuts] = useState<AiShortcuts>(initial.aiShortcuts)
  const aiAvailable = initial.aiAvailable
  const [chrome, setChrome] = useState({ visible: true, active: true })
  const [saveState, setSaveState] = useState<SaveState>('已保存')
  const [appearanceOpen, setAppearanceOpen] = useState(false)
  const [reminderOpen, setReminderOpen] = useState(false)
  const [tbMenu, setTbMenu] = useState<ToolbarMenu>(null)
  const [palette, setPalette] = useState<PaletteState | null>(null)
  const [linkDialog, setLinkDialog] = useState<LinkDialogState | null>(null)
  const [findOpen, setFindOpen] = useState(false)
  const [findFocusKey, setFindFocusKey] = useState(0)
  const [aiPanel, setAiPanel] = useState<AiPanelState | null>(null)
  const [error, setError] = useState('')

  const noteRef = useRef(note)
  noteRef.current = note
  const editingRef = useRef(editing)
  editingRef.current = editing
  const attachmentsRef = useRef<AttachmentDto[]>(initial.attachments)
  const paletteRef = useRef<PaletteState | null>(palette)
  paletteRef.current = palette
  const aiPanelRef = useRef<AiPanelState | null>(aiPanel)
  aiPanelRef.current = aiPanel
  const editorRef = useRef<Editor | null>(null)
  const scrollRef = useRef<HTMLDivElement>(null)
  const dirtyRef = useRef(false)
  const saveTimerRef = useRef<number | undefined>(undefined)
  const draftTimerRef = useRef<number | undefined>(undefined)
  const aiRequestIdRef = useRef<number | null>(null)
  const aiTokenRef = useRef(0)
  const errorTimerRef = useRef<number | undefined>(undefined)
  const handlersRef = useRef<EditorHandlers | null>(null)
  const keydownRef = useRef<(event: KeyboardEvent) => void>(() => {})

  const extensions = useMemo(() => createNoteExtensions(), [])
  const initialContent = useMemo(() => contentForNote(initial.note, initial.attachments), [])
  const translateShortcut = parseShortcut(aiShortcuts.translate || 'Alt+4')
  const explainShortcut = parseShortcut(aiShortcuts.explain || 'Alt+5')

  const editor = useEditor({
    extensions,
    content: initialContent,
    editable: initial.editing,
    editorProps: {
      attributes: {
        class: 'note-editor-content',
        'aria-label': '便签内容',
        role: 'textbox',
        'aria-multiline': 'true',
        spellcheck: 'false',
      },
      handleTextInput: (view, from, to, text) =>
        handlersRef.current?.textInput(view, from, to, text) ?? false,
      handlePaste: (view, event) => handlersRef.current?.paste(view, event) ?? false,
      handleDrop: (view, event, slice, moved) => handlersRef.current?.drop(view, event, slice, moved) ?? false,
      handleDOMEvents: {
        dragover: (_view, event) => {
          if (event.dataTransfer?.types.includes('Files')) {
            event.preventDefault()
            return true
          }
          return false
        },
      },
    },
    onUpdate: ({ editor: current }) => handlersRef.current?.update(current),
    onSelectionUpdate: ({ editor: current }) => handlersRef.current?.selectionUpdate(current),
  })
  editorRef.current = editor

  function reportError(value: unknown) {
    setError(errorMessage(value))
    window.clearTimeout(errorTimerRef.current)
    errorTimerRef.current = window.setTimeout(() => setError(''), 4000)
  }

  function showPalette(next: PaletteState | null) {
    paletteRef.current = next
    setPalette(next)
  }

  function showAi(next: AiPanelState | null) {
    aiPanelRef.current = next
    setAiPanel(next)
  }

  function openReminder() {
    setAppearanceOpen(false)
    setTbMenu(null)
    showPalette(null)
    setReminderOpen(true)
  }

  function focusEditor() {
    editorRef.current?.commands.focus()
  }

  function sendDraft(current: Editor) {
    window.clearTimeout(draftTimerRef.current)
    draftTimerRef.current = undefined
    const params: DraftParams = {
      contentJson: current.getJSON(),
      contentHtml: current.getHTML(),
      plainText: current.getText(),
      fontPointSize: noteRef.current.fontPointSize,
    }
    dirtyRef.current = false
    void bridge.request('draft', params).catch(value => {
      dirtyRef.current = true
      reportError(value)
    })
  }

  function flushDraft() {
    const current = editorRef.current
    if (!current || !dirtyRef.current) return
    sendDraft(current)
  }

  function scheduleSave() {
    setSaveState('保存中')
    window.clearTimeout(saveTimerRef.current)
    saveTimerRef.current = window.setTimeout(() => {
      flushDraft()
      void bridge.request('saveNow').catch(value => {
        setSaveState('保存失败')
        reportError(value)
      })
    }, 500)
  }

  async function manualSave() {
    const current = editorRef.current
    if (!current) return
    flushDraft()
    try {
      await bridge.request('manualSave')
    } catch (value) {
      reportError(value)
    }
  }

  function setEditingMode(next: boolean, position?: number) {
    const current = editorRef.current
    setEditing(next)
    editingRef.current = next
    current?.setEditable(next, false)
    flushDraft()
    void bridge.request('setEditing', { editing: next }).catch(reportError)
    if (next) {
      if (position !== undefined) current?.commands.setTextSelection(position)
      current?.commands.focus()
    } else {
      setTbMenu(null)
      showPalette(null)
      setLinkDialog(null)
      setFindOpen(false)
    }
  }

  function syncSlashFromEditor(current: Editor) {
    const active = paletteRef.current
    if (!active || active.mode !== 'slash') return
    const selection = current.state.selection
    if (!selection.empty) {
      showPalette(null)
      return
    }
    const cursor = selection.from
    if (cursor <= active.start) {
      showPalette(null)
      return
    }
    const typed = current.state.doc.textBetween(active.start, cursor, '\n')
    if (!typed.startsWith('/')) {
      showPalette(null)
      return
    }
    const filter = typed.slice(1)
    if (filter.length > MAX_SLASH_FILTER || /\s/.test(filter)) {
      showPalette(null)
      return
    }
    const matches = filterSlashCommands(filter)
    if (!matches.length) {
      showPalette(null)
      return
    }
    showPalette({
      mode: 'slash',
      start: active.start,
      end: cursor,
      filter,
      anchor: caretAnchor(current.view, cursor),
      active: Math.min(active.active, matches.length - 1),
    })
  }

  function handleTextInput(view: EditorView, from: number, to: number, text: string): boolean {
    if (text !== '/' || !view.editable) return false
    const resolved = view.state.doc.resolve(from)
    if (resolved.parent.type.name === 'codeBlock') return false
    if (resolved.parentOffset > 0) {
      const before = resolved.parent.textBetween(Math.max(0, resolved.parentOffset - 1), resolved.parentOffset, undefined, '\ufffc')
      if (!/\s/.test(before)) return false
    }
    view.dispatch(view.state.tr.insertText(text, from, to))
    const end = from + text.length
    setAppearanceOpen(false)
    setReminderOpen(false)
    setTbMenu(null)
    showPalette({
      mode: 'slash',
      start: from,
      end,
      filter: '',
      anchor: caretAnchor(view, end),
      active: 0,
    })
    return true
  }

  function handleUpdate(current: Editor) {
    dirtyRef.current = true
    if (draftTimerRef.current === undefined) {
      draftTimerRef.current = window.setTimeout(() => {
        draftTimerRef.current = undefined
        flushDraft()
      }, 80)
    }
    scheduleSave()
    syncSlashFromEditor(current)
  }

  function handleSelectionUpdate(current: Editor) {
    syncSlashFromEditor(current)
  }

  function handlePaste(view: EditorView, event: ClipboardEvent): boolean {
    const clipboard = event.clipboardData
    if (!clipboard) return false
    const files = Array.from(clipboard.files).filter(file => file.type.startsWith('image/'))
    if (files.length) {
      event.preventDefault()
      void insertImageFiles(files)
      return true
    }
    const text = clipboard.getData('text/plain')
    if (!text || !looksLikeMarkdown(text)) return false
    if (view.state.selection.$from.parent.type.name === 'codeBlock') return false
    const current = editorRef.current
    if (!current) return false
    event.preventDefault()
    current.chain().focus().insertContent(markdownToHtml(text)).run()
    return true
  }

  function handleDrop(view: EditorView, event: DragEvent, _slice: Slice, moved: boolean): boolean {
    if (moved) return false
    const files = Array.from(event.dataTransfer?.files ?? []).filter(file => file.type.startsWith('image/'))
    if (!files.length) return false
    event.preventDefault()
    const position = view.posAtCoords({ left: event.clientX, top: event.clientY })?.pos
    void insertImageFiles(files, position)
    return true
  }

  function handleEditorAreaClick(event: ReactMouseEvent<HTMLDivElement>) {
    const current = editorRef.current
    const target = event.target as Element | null
    if (!current || !target) return
    const anchor = target.closest('a[href]')
    if (anchor) {
      event.preventDefault()
      if (!editingRef.current || event.ctrlKey || event.metaKey) {
        const url = safeExternalUrl(anchor.getAttribute('href') ?? '')
        if (url) void bridge.request('openExternal', { url }).catch(reportError)
      }
      return
    }
    if (!editingRef.current) {
      event.preventDefault()
      const position = current.view.posAtCoords({ left: event.clientX, top: event.clientY })?.pos
      setEditingMode(true, position)
    }
  }

  function trackAttachment(attachment: AttachmentDto) {
    if (attachmentsRef.current.some(item => item.path === attachment.path)) return
    attachmentsRef.current = [...attachmentsRef.current, attachment]
  }

  async function imageNode(src: string): Promise<JSONContent> {
    const maxWidth = editorContentWidth(editorRef.current)
    const size = await measureImage(src, maxWidth)
    return { type: 'image', attrs: { src, width: size.width, height: size.height } }
  }

  async function insertImageFiles(files: File[], position?: number) {
    if (!files.length) return
    try {
      const nodes: JSONContent[] = []
      for (const file of files) {
        if (file.size > MAX_IMAGE_BYTES) {
          reportError('图片超过 10MB 上限')
          continue
        }
        const base64 = await readFileBase64(file)
        const attachment = await bridge.request<AttachmentDto>('importImageData', { base64 })
        trackAttachment(attachment)
        nodes.push(await imageNode(attachment.url))
      }
      const current = editorRef.current
      if (!current || !nodes.length) return
      const chain = current.chain().focus()
      if (position !== undefined) {
        chain.insertContentAt(Math.min(position, current.state.doc.content.size), nodes).run()
      } else {
        chain.insertContent(nodes).run()
      }
    } catch (value) {
      reportError(value)
    }
  }

  async function pickImages() {
    try {
      const result = await bridge.request<{ paths: string[] }>('pickImageFiles')
      if (!result.paths.length) return
      const nodes: JSONContent[] = []
      for (const path of result.paths) {
        const attachment = await bridge.request<AttachmentDto>('importAttachment', { path })
        trackAttachment(attachment)
        nodes.push(await imageNode(attachment.url))
      }
      const current = editorRef.current
      if (!current || !nodes.length) return
      current.chain().focus().insertContent(nodes).run()
    } catch (value) {
      reportError(value)
    }
  }

  async function replaceSelectedImage(pos: number) {
    const current = editorRef.current
    if (!current) return
    try {
      const result = await bridge.request<{ path: string }>('pickReplaceImage')
      if (!result.path) return
      const attachment = await bridge.request<AttachmentDto>('importAttachment', { path: result.path })
      trackAttachment(attachment)
      const node = current.state.doc.nodeAt(pos)
      if (!node || node.type.name !== 'image') return
      current.chain().focus().setNodeSelection(pos).updateAttributes('image', { src: attachment.url }).run()
    } catch (value) {
      reportError(value)
    }
  }

  function setImageWidth(pos: number, percent: number) {
    const current = editorRef.current
    if (!current) return
    const node = current.state.doc.nodeAt(pos)
    if (!node || node.type.name !== 'image') return
    const width = Math.max(36, Math.round(editorContentWidth(current) * percent / 100))
    const existingWidth = Number(node.attrs.width)
    const existingHeight = Number(node.attrs.height)
    const ratio = existingWidth > 0 && existingHeight > 0 ? existingHeight / existingWidth : undefined
    const attrs: Record<string, unknown> = { width }
    if (ratio) attrs.height = Math.max(24, Math.round(width * ratio))
    current.chain().focus().setNodeSelection(pos).updateAttributes('image', attrs).run()
  }

  function deleteImage(pos: number) {
    const current = editorRef.current
    if (!current) return
    const node = current.state.doc.nodeAt(pos)
    if (!node || node.type.name !== 'image') return
    current.chain().focus().deleteRange({ from: pos, to: pos + node.nodeSize }).run()
  }

  function applyColor(color: number, customColor = '') {
    setNote(prev => ({ ...prev, color, customColor }))
    flushDraft()
    void bridge.request('setColor', { color, customColor }).catch(reportError)
    scheduleSave()
  }

  function applyOpacity(percent: number) {
    const opacity = Math.min(1, Math.max(0.35, percent / 100))
    setNote(prev => ({ ...prev, opacity }))
    flushDraft()
    void bridge.request('setOpacity', { opacity }).catch(reportError)
    scheduleSave()
  }

  function applyFontFamily(family: string) {
    const value = family.trim()
    setNote(prev => ({ ...prev, fontFamily: value }))
    flushDraft()
    void bridge.request('setFontFamily', { fontFamily: value }).catch(reportError)
    scheduleSave()
  }

  function applyFontPointSize(size: number) {
    const fontPointSize = Math.min(22, Math.max(10, Math.round(size)))
    setNote(prev => ({ ...prev, fontPointSize }))
    flushDraft()
    noteRef.current = { ...noteRef.current, fontPointSize }
    void bridge.request('draft', { fontPointSize }).catch(reportError)
    scheduleSave()
  }

  function togglePin() {
    const pinned = !noteRef.current.pinned
    setNote(prev => ({ ...prev, pinned }))
    flushDraft()
    void bridge.request('setPinned', { pinned }).catch(reportError)
    scheduleSave()
  }

  function applyReminder(reminderAt: string) {
    setNote(prev => ({ ...prev, reminderAt, reminderFired: false }))
    flushDraft()
    void bridge.request('setReminder', { reminderAt }).catch(reportError)
  }

  function copyMarkdown() {
    const current = editorRef.current
    if (!current) return
    void bridge.request('copyMarkdown', { markdown: noteMarkdown(current) }).catch(reportError)
  }

  function openLinkDialog() {
    const current = editorRef.current
    if (!current) return
    if (!editingRef.current) setEditingMode(true)
    const editingLink = current.isActive('link')
    const href = editingLink ? String(current.getAttributes('link').href ?? '') : ''
    if (editingLink) current.commands.extendMarkRange('link')
    const { from, to } = current.state.selection
    setAppearanceOpen(false)
    setReminderOpen(false)
    setTbMenu(null)
    showPalette(null)
    setLinkDialog({
      from,
      to,
      href: href || 'https://',
      label: current.state.doc.textBetween(from, to),
      hasSelection: from !== to,
      editingLink,
    })
  }

  function submitLink(url: string, label: string) {
    const current = editorRef.current
    const dialog = linkDialog
    if (!current || !dialog) return
    const chain = current.chain().focus().setTextSelection({ from: dialog.from, to: dialog.to })
    if (dialog.from === dialog.to) {
      chain.insertContent({
        type: 'text',
        text: label.trim() || url,
        marks: [{ type: 'link', attrs: { href: url } }],
      }).run()
    } else {
      chain.setLink({ href: url }).run()
    }
    setLinkDialog(null)
    current.commands.focus()
  }

  function removeLink() {
    const current = editorRef.current
    const dialog = linkDialog
    if (!current || !dialog) return
    current.chain().focus().setTextSelection({ from: dialog.from, to: dialog.to }).unsetLink().run()
    setLinkDialog(null)
    current.commands.focus()
  }

  function openManualPalette() {
    const current = editorRef.current
    if (!current) return
    if (!editingRef.current) setEditingMode(true)
    const active = paletteRef.current
    if (active?.mode === 'slash' && current.state.selection.from > active.start) {
      current.chain().focus().deleteRange({ from: active.start, to: current.state.selection.from }).run()
    }
    const position = current.state.selection.from
    setAppearanceOpen(false)
    setReminderOpen(false)
    setTbMenu(null)
    showPalette({
      mode: 'manual',
      start: -1,
      end: position,
      filter: '',
      anchor: caretAnchor(current.view, position),
      active: 0,
    })
  }

  function closePalette() {
    const active = paletteRef.current
    showPalette(null)
    if (active?.mode === 'manual') focusEditor()
  }

  function updatePaletteFilter(value: string) {
    const active = paletteRef.current
    if (!active || active.mode !== 'manual') return
    showPalette({ ...active, filter: value, active: 0 })
  }

  function updatePaletteActive(index: number) {
    const active = paletteRef.current
    if (!active) return
    showPalette({ ...active, active: index })
  }

  function choosePaletteCommand(command: SlashCommand) {
    const current = editorRef.current
    const active = paletteRef.current
    if (!current) return
    showPalette(null)
    const deleteRange = active?.mode === 'slash'
      ? { from: active.start, to: Math.min(active.end, current.state.doc.content.size) }
      : null
    const chain = current.chain().focus()
    if (deleteRange) chain.deleteRange(deleteRange)
    if (command.id === 'link') {
      if (deleteRange) chain.run()
      openLinkDialog()
      return
    }
    if (command.id === 'image') {
      if (deleteRange) chain.run()
      void pickImages()
      return
    }
    switch (command.id) {
      case 'h1': chain.setHeading({ level: 1 }).run(); break
      case 'h2': chain.setHeading({ level: 2 }).run(); break
      case 'h3': chain.setHeading({ level: 3 }).run(); break
      case 'body': chain.setParagraph().run(); break
      case 'bullet': chain.toggleBulletList().run(); break
      case 'ordered': chain.toggleOrderedList().run(); break
      case 'todo': chain.toggleTaskList().run(); break
      case 'codeBlock': chain.toggleCodeBlock().run(); break
      case 'inlineCode': chain.toggleCode().run(); break
      case 'quote': chain.toggleBlockquote().run(); break
      case 'hr': chain.setHorizontalRule().run(); break
      case 'table': chain.insertTable({ rows: 3, cols: 3, withHeaderRow: true }).run(); break
      case 'highlight': chain.setHighlight({ color: '#FFE58A' }).run(); break
      case 'clear': chain.unsetAllMarks().clearNodes().run(); break
    }
  }

  function closeAiPanel(refocus = true) {
    const panel = aiPanelRef.current
    aiTokenRef.current += 1
    const pending = aiRequestIdRef.current
    aiRequestIdRef.current = null
    if (panel?.mode === 'loading' && pending !== null) {
      void bridge.request('aiCancel', { requestId: pending }).catch(() => {})
    }
    showAi(null)
    if (refocus) focusEditor()
  }

  function openAiHint(action: AiAction, message: string, anchor: { x: number; y: number } | null) {
    aiRequestIdRef.current = null
    aiTokenRef.current += 1
    showAi({ mode: 'hint', action, message, markdown: '', anchor, selection: null })
  }

  function triggerAi(action: AiAction) {
    const current = editorRef.current
    if (!current) return
    if (aiPanelRef.current) closeAiPanel(false)
    const selection = current.state.selection
    const isSelection = !selection.empty
    const saved = isSelection
      ? {
          from: selection.from,
          to: selection.to,
          text: normalizeNewlines(current.state.doc.textBetween(selection.from, selection.to, '\n')),
        }
      : null
    const anchor = selectionAnchor(current, selection.from, selection.to)
    if (!saved) {
      openAiHint(action, action === 'translate' ? '请先选中要翻译的文本' : '请先选中要翻译或讲解的文本', anchor)
      return
    }
    if (!saved.text.trim()) {
      openAiHint(action, '请先选中非空文本', anchor)
      return
    }
    if (!aiAvailable) {
      openAiHint(action, 'AI 助手未初始化', anchor)
      return
    }
    const token = ++aiTokenRef.current
    showAi({
      mode: 'loading',
      action,
      message: action === 'translate' ? '正在翻译，请稍候…' : '正在准备翻译讲解，请稍候…',
      markdown: '',
      anchor,
      selection: saved,
    })
    void bridge.request<{ requestId: number }>('aiRequest', { action, text: saved.text })
      .then(({ requestId }) => {
        if (aiTokenRef.current !== token) {
          void bridge.request('aiCancel', { requestId }).catch(() => {})
          return
        }
        aiRequestIdRef.current = requestId
      })
      .catch(value => {
        if (aiTokenRef.current !== token) return
        aiRequestIdRef.current = null
        const panel = aiPanelRef.current
        if (panel) showAi({ ...panel, mode: 'error', message: errorMessage(value), markdown: '' })
      })
  }

  function copyAiResult() {
    const panel = aiPanelRef.current
    if (!panel || panel.mode !== 'result' || !panel.markdown.trim()) return
    copyText(panel.markdown)
    closeAiPanel(true)
  }

  function startResize(edges: ResizeEdge, event: ReactPointerEvent<HTMLDivElement>) {
    if (event.button !== 0) return
    event.preventDefault()
    event.stopPropagation()
    void bridge.request('beginResize', { edges }).catch(reportError)
  }

  function applyAiResult() {
    const panel = aiPanelRef.current
    const current = editorRef.current
    if (!panel || !current || panel.mode !== 'result' || panel.action !== 'translate'
      || !panel.selection || !panel.markdown.trim()) return
    if (!selectionMatches(current, panel.selection)) return
    if (!editingRef.current) setEditingMode(true)
    current.chain()
      .focus()
      .setTextSelection({ from: panel.selection.from, to: panel.selection.to })
      .insertContent(markdownToHtml(panel.markdown))
      .run()
    closeAiPanel(true)
  }

  function handleGlobalKeyDown(event: KeyboardEvent) {
    if (event.isComposing) return
    const key = event.key
    const mod = event.ctrlKey || event.metaKey

    if (palette) {
      if (palette.mode === 'slash') {
        const matches = filterSlashCommands(palette.filter)
        if (key === 'ArrowDown' || key === 'ArrowUp') {
          event.preventDefault()
          event.stopPropagation()
          if (!matches.length) return
          const delta = key === 'ArrowDown' ? 1 : -1
          const active = matches.length ? Math.min(palette.active, matches.length - 1) : 0
          showPalette({ ...palette, active: (active + delta + matches.length) % matches.length })
          return
        }
        if (key === 'Enter') {
          event.preventDefault()
          event.stopPropagation()
          const active = matches.length ? Math.min(palette.active, matches.length - 1) : -1
          if (active >= 0) choosePaletteCommand(matches[active])
          return
        }
      }
      if (key === 'Escape') {
        event.preventDefault()
        event.stopPropagation()
        closePalette()
        return
      }
    }

    if (mod && !event.altKey && key.toLowerCase() === 's') {
      event.preventDefault()
      void manualSave()
      return
    }
    if (mod && !event.altKey && key.toLowerCase() === 'f') {
      event.preventDefault()
      setAppearanceOpen(false)
      setReminderOpen(false)
      setTbMenu(null)
      showPalette(null)
      if (!linkDialog) {
        setFindOpen(true)
        setFindFocusKey(value => value + 1)
      }
      return
    }
    if (mod && !event.altKey && key.toLowerCase() === 'k') {
      event.preventDefault()
      if (!linkDialog) openLinkDialog()
      return
    }
    if (mod && !event.altKey && (key === '/' || event.code === 'Slash')) {
      event.preventDefault()
      openManualPalette()
      return
    }
    if (matchesShortcut(event, translateShortcut)) {
      event.preventDefault()
      if (!event.repeat) triggerAi('translate')
      return
    }
    if (matchesShortcut(event, explainShortcut)) {
      event.preventDefault()
      if (!event.repeat) triggerAi('translateExplain')
      return
    }
    if (key === 'Escape') {
      if (aiPanelRef.current) {
        event.preventDefault()
        event.stopPropagation()
        closeAiPanel(true)
        return
      }
      if (linkDialog) {
        event.preventDefault()
        event.stopPropagation()
        setLinkDialog(null)
        focusEditor()
        return
      }
      if (reminderOpen) {
        event.preventDefault()
        setReminderOpen(false)
        return
      }
      if (appearanceOpen) {
        event.preventDefault()
        setAppearanceOpen(false)
        return
      }
      if (tbMenu) {
        event.preventDefault()
        setTbMenu(null)
        return
      }
      if (findOpen) {
        event.preventDefault()
        event.stopPropagation()
        setFindOpen(false)
        focusEditor()
        return
      }
      if (editingRef.current) {
        event.preventDefault()
        event.stopPropagation()
        setEditingMode(false)
        return
      }
      event.preventDefault()
      flushDraft()
      void bridge.request('collapse').catch(reportError)
    }
  }

  keydownRef.current = handleGlobalKeyDown
  handlersRef.current = {
    textInput: handleTextInput,
    update: handleUpdate,
    selectionUpdate: handleSelectionUpdate,
    paste: handlePaste,
    drop: handleDrop,
  }

  useEffect(() => {
    const offs = [
      bridge.on<SaveStatePayload>('saveState', payload => setSaveState(payload.state)),
      bridge.on<ReminderPayload>('reminder', payload => {
        setNote(prev => ({ ...prev, reminderAt: payload.reminderAt, reminderFired: payload.reminderFired }))
      }),
      bridge.on<EditingPayload>('editing', payload => {
        setEditing(payload.editing)
        editingRef.current = payload.editing
        editorRef.current?.setEditable(payload.editing, false)
        if (!payload.editing) {
          setTbMenu(null)
          showPalette(null)
          setLinkDialog(null)
          setFindOpen(false)
        }
      }),
      bridge.on<DefaultFontPayload>('defaultFont', payload => setDefaultFontFamily(payload.fontFamily)),
      bridge.on<ChromePayload>('chrome', payload => setChrome({ visible: payload.visible, active: payload.active })),
      bridge.on('shown', () => {
        if (aiPanelRef.current?.mode === 'loading') {
          aiRequestIdRef.current = null
          showAi(null)
        }
      }),
      bridge.on<AiShortcutsPayload>('aiShortcuts', payload => {
        setAiShortcuts({ translate: payload.translate, explain: payload.explain })
      }),
      bridge.on<AiResultPayload>('aiResult', payload => {
        const panel = aiPanelRef.current
        if (!panel || panel.mode !== 'loading' || aiRequestIdRef.current !== payload.requestId) return
        aiRequestIdRef.current = null
        const action: AiAction = payload.action === 'translateExplain' ? 'translateExplain' : 'translate'
        showAi({ ...panel, mode: 'result', action, message: '', markdown: payload.markdown })
      }),
      bridge.on<AiErrorPayload>('aiError', payload => {
        const panel = aiPanelRef.current
        if (!panel || panel.mode !== 'loading' || aiRequestIdRef.current !== payload.requestId) return
        aiRequestIdRef.current = null
        if (payload.code === 'cancelled') {
          showAi(null)
          return
        }
        const action: AiAction = payload.action === 'translateExplain' ? 'translateExplain' : 'translate'
        showAi({ ...panel, mode: 'error', action, message: payload.message || '请求失败', markdown: '' })
      }),
    ]
    return () => offs.forEach(off => off())
  }, [bridge])

  useEffect(() => {
    editor?.setEditable(editing, false)
  }, [editor, editing])

  useEffect(() => {
    if (!(editing && chrome.visible)) {
      setTbMenu(null)
      showPalette(null)
    }
  }, [editing, chrome.visible])

  useEffect(() => {
    const listener = (event: KeyboardEvent) => keydownRef.current(event)
    window.addEventListener('keydown', listener, true)
    return () => window.removeEventListener('keydown', listener, true)
  }, [])

  useEffect(() => () => {
    window.clearTimeout(saveTimerRef.current)
    window.clearTimeout(draftTimerRef.current)
    window.clearTimeout(errorTimerRef.current)
  }, [])

  const paletteColors = notePalette(note.color, note.customColor)
  const showChrome = editing && chrome.visible
  const reminderLabel = formatReminder(note.reminderAt, note.reminderFired)
  const fontFamily = fontFamilyValue(note.fontFamily || defaultFontFamily)
  const rootStyle = {
    ...paletteStyle(paletteColors),
    '--note-opacity': note.opacity,
    '--editor-font-size': `${note.fontPointSize}pt`,
  } as CSSProperties

  return (
    <div
      className="note-page"
      data-page="note"
      style={rootStyle}
      data-editing={editing ? 'true' : 'false'}
      data-chrome={showChrome ? 'true' : 'false'}
      data-active={chrome.active ? 'true' : 'false'}
    >
      <TopBar
        note={note}
        appearanceOpen={appearanceOpen}
        onMove={() => { void bridge.request('beginMove').catch(reportError) }}
        onColor={color => applyColor(color, '')}
        onToggleAppearance={() => {
          setReminderOpen(false)
          setAppearanceOpen(value => !value)
        }}
        onCopyMarkdown={copyMarkdown}
        onNewNote={() => {
          flushDraft()
          void bridge.request('newNote').catch(reportError)
        }}
        onTogglePin={togglePin}
        onToggleReminder={() => {
          setAppearanceOpen(false)
          setReminderOpen(value => !value)
        }}
        onHide={() => {
          flushDraft()
          void bridge.request('hide').catch(reportError)
        }}
        onStore={() => {
          flushDraft()
          void bridge.request('store').catch(reportError)
        }}
        onCollapse={() => {
          flushDraft()
          void bridge.request('collapse').catch(reportError)
        }}
      />

      {RESIZE_HANDLES.map(handle => (
        <div
          key={handle.edge}
          className={`note-resize-handle note-resize-${handle.name}`}
          aria-hidden="true"
          onPointerDown={event => startResize(handle.edge, event)}
        />
      ))}

      <div className="note-body">
        <div className="editor-scroll" ref={scrollRef} onClick={handleEditorAreaClick}>
          <div className="note-editor" style={{ fontFamily }}>
            <EditorContent editor={editor} />
          </div>
        </div>
        {showChrome && reminderLabel && (
          <button
            type="button"
            className="reminder-label"
            title="点击修改提醒"
            onClick={openReminder}
          >
            <Bell />
            <span>{`提醒 ${reminderLabel}`}</span>
          </button>
        )}
      </div>

      {showChrome && editor && (
        <EditorToolbar
          editor={editor}
          menu={tbMenu}
          saveState={saveState}
          onMenu={setTbMenu}
          onOpenInsert={openManualPalette}
          onPickImages={() => { void pickImages() }}
          onEditLink={openLinkDialog}
        />
      )}

      {appearanceOpen && (
        <AppearancePanel
          note={note}
          defaultFontFamily={defaultFontFamily}
          editing={editing}
          onClose={() => setAppearanceOpen(false)}
          onColor={applyColor}
          onOpacity={applyOpacity}
          onFontFamily={applyFontFamily}
          onFontSize={applyFontPointSize}
          onToggleEditing={() => setEditingMode(!editing)}
        />
      )}

      {reminderOpen && (
        <ReminderPanel
          note={note}
          onSet={iso => { applyReminder(iso); setReminderOpen(false) }}
          onClear={() => { applyReminder(''); setReminderOpen(false) }}
          onClose={() => setReminderOpen(false)}
        />
      )}

      {palette && editor && (
        <InsertPalette
          palette={palette}
          onFilter={updatePaletteFilter}
          onActive={updatePaletteActive}
          onSelect={choosePaletteCommand}
          onClose={closePalette}
        />
      )}

      {linkDialog && (
        <LinkDialog
          key={`${linkDialog.from}-${linkDialog.to}-${linkDialog.href}`}
          dialog={linkDialog}
          onClose={() => { setLinkDialog(null); focusEditor() }}
          onSubmit={submitLink}
          onRemove={removeLink}
        />
      )}

      {findOpen && editor && (
        <FindBar
          editor={editor}
          focusKey={findFocusKey}
          onClose={() => { setFindOpen(false); focusEditor() }}
        />
      )}

      {editor && (
        <ImageToolbar
          editor={editor}
          scrollRef={scrollRef}
          onSetWidth={setImageWidth}
          onReplace={pos => { void replaceSelectedImage(pos) }}
          onDelete={deleteImage}
        />
      )}

      {aiPanel && editor && (
        <AiPanel
          panel={aiPanel}
          editor={editor}
          onClose={() => closeAiPanel(true)}
          onCopy={copyAiResult}
          onReplace={applyAiResult}
        />
      )}

      {error && (
        <button type="button" className="note-error" title="关闭提示" onClick={() => setError('')}>
          {error}
        </button>
      )}
    </div>
  )
}