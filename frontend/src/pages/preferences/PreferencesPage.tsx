import { useEffect, useRef, useState } from 'react'
import type { PointerEvent as ReactPointerEvent } from 'react'
import { Folder, X } from 'lucide-react'
import { getBridge } from '../../bridge/client'
import type { Bridge, PreferencesState } from '../../bridge/types'
import ShortcutInput from './ShortcutInput'
import {
  DEFAULT_SHORTCUTS,
  shortcutError,
} from './shortcuts'
import './PreferencesPage.css'

type TabId = 'shortcuts' | 'general' | 'data' | 'ai' | 'cloud'
type ShortcutField = keyof PreferencesState['shortcuts']

const TABS: { id: TabId; label: string }[] = [
  { id: 'shortcuts', label: '快捷键' },
  { id: 'general', label: '通用' },
  { id: 'data', label: '数据' },
  { id: 'ai', label: 'AI' },
  { id: 'cloud', label: '云同步' },
]

const DEFAULT_CLOUD_STATUS = '登录后可将便签、记忆和图片保存到云端；密码不会保存。'
const DEFAULT_AI_STATUS = '只读读取 OpenCode 配置，API Key 不由 DNote 保存。'

export default function PreferencesPage() {
  const [bridge, setBridge] = useState<Bridge | null>(null)
  const [state, setState] = useState<PreferencesState | null>(null)
  const [tab, setTab] = useState<TabId>('shortcuts')
  const [errors, setErrors] = useState<Partial<Record<ShortcutField, string>>>({})
  const [serverUrl, setServerUrl] = useState('')
  const [username, setUsername] = useState('')
  const [password, setPassword] = useState('')
  const lastCloud = useRef({ serverUrl: '', username: '' })

  const applyState = (next: PreferencesState, initial = false) => {
    setState(next)
    const previous = lastCloud.current
    if (initial || next.cloud.serverUrl !== previous.serverUrl) setServerUrl(next.cloud.serverUrl)
    if (initial || next.cloud.username !== previous.username) setUsername(next.cloud.username)
    lastCloud.current = { serverUrl: next.cloud.serverUrl, username: next.cloud.username }
  }

  useEffect(() => {
    let active = true
    const subscriptions: (() => void)[] = []
    getBridge().then(async connected => {
      if (!active) return
      setBridge(connected)
      subscriptions.push(connected.on<PreferencesState>('state', next => {
        if (active) applyState(next)
      }))
      subscriptions.push(connected.on('clearPassword', () => {
        if (active) setPassword('')
      }))
      try {
        const initial = await connected.request<PreferencesState>('getState')
        if (active) applyState(initial, true)
      } catch {
        // Keep waiting for state events if the initial request fails.
      }
    })
    return () => {
      active = false
      subscriptions.forEach(unsubscribe => unsubscribe())
    }
  }, [])

  const send = (method: string, params?: Record<string, unknown>) => {
    if (!bridge) return
    void bridge.request(method, params).catch(() => {})
  }

  const beginMove = (event: ReactPointerEvent<HTMLElement>) => {
    if (event.button !== 0) return
    const target = event.target as Element | null
    if (target?.closest('button, input, select, textarea, a')) return
    event.preventDefault()
    send('beginMove')
  }

  const update = (updater: (current: PreferencesState) => PreferencesState) => {
    setState(current => (current ? updater(current) : current))
  }

  const clearFieldError = (field: ShortcutField) => {
    setErrors(current => {
      if (!current[field]) return current
      const next = { ...current }
      delete next[field]
      return next
    })
  }

  const commitShortcut = (field: ShortcutField, value: string) => {
    if (!state) return
    const shortcuts = state.shortcuts
    const others = (Object.keys(shortcuts) as ShortcutField[])
      .filter(name => name !== field)
      .map(name => shortcuts[name])
    const error = shortcutError(value, others)
    if (error) {
      setErrors(current => ({ ...current, [field]: error }))
      return
    }
    clearFieldError(field)
    const next = { ...shortcuts, [field]: value }
    update(current => ({ ...current, shortcuts: { ...current.shortcuts, [field]: value } }))
    if (field === 'new' || field === 'showAll' || field === 'hideAll') {
      send('setShortcuts', { new: next.new, showAll: next.showAll, hideAll: next.hideAll })
    } else if (field === 'recall') {
      send('setRecallShortcut', { shortcut: value })
    } else {
      send('setAiShortcuts', { translate: next.aiTranslate, explain: next.aiExplain })
    }
  }

  const restoreDefaultShortcuts = () => {
    setErrors({})
    update(current => ({ ...current, shortcuts: { ...DEFAULT_SHORTCUTS } }))
    send('restoreDefaults')
  }

  const toggleDockAtEdges = (enabled: boolean) => {
    update(current => ({ ...current, dockAtEdges: enabled }))
    send('setDockAtEdges', { enabled })
  }

  const pickDefaultFont = async () => {
    if (!bridge || !state) return
    try {
      const result = await bridge.request<{ family: string }>('pickFont', {
        family: state.defaultFontFamily,
      })
      if (!result.family) return
      update(current => ({ ...current, defaultFontFamily: result.family }))
      send('setDefaultFontFamily', { family: result.family })
    } catch {
      // Leave the current font untouched when the picker request fails.
    }
  }

  const resetDefaultFont = () => {
    update(current => ({ ...current, defaultFontFamily: '' }))
    send('setDefaultFontFamily', { family: '' })
  }

  const toggleMemory = (enabled: boolean) => {
    update(current => ({ ...current, memory: { ...current.memory, enabled } }))
    send('setMemoryEnabled', { enabled })
  }

  if (!state) {
    return (
      <div className="prefs-page prefs-loading" data-page="preferences">
        加载中…
      </div>
    )
  }

  const ai = state.ai
  const selectedProvider = ai.providers.find(provider => provider.id === ai.providerId) ?? ai.providers[0]
  const providerId = selectedProvider?.id ?? ''
  const models = selectedProvider?.models ?? []
  const modelId = models.includes(ai.modelId) ? ai.modelId : models[0] ?? ''
  const aiStatus = ai.error
    || ai.status
    || (ai.providers.length > 0
      ? DEFAULT_AI_STATUS
      : '未在 OpenCode 配置中找到可用的 OpenAI 兼容 provider。')
  const aiStatusIsError = ai.error.trim().length > 0

  const selectProvider = (nextProviderId: string) => {
    const provider = ai.providers.find(item => item.id === nextProviderId)
    const nextModel = provider?.models[0] ?? ''
    update(current => ({
      ...current,
      ai: { ...current.ai, providerId: nextProviderId, modelId: nextModel },
    }))
    if (nextProviderId && nextModel) {
      send('setAiSelection', { provider: nextProviderId, model: nextModel })
    }
  }

  const selectModel = (nextModel: string) => {
    update(current => ({ ...current, ai: { ...current.ai, modelId: nextModel } }))
    if (providerId && nextModel) send('setAiSelection', { provider: providerId, model: nextModel })
  }

  const memoryError = state.memory.lastError.trim().replace(/\s+/g, ' ')
  const memoryErrorText = memoryError.length > 120 ? `${memoryError.slice(0, 120)}…` : memoryError

  const cloud = state.cloud
  const cloudIdle = !cloud.busy

  const submitCloudAuth = (method: 'cloudLogin' | 'cloudRegister') => {
    send(method, {
      serverUrl: serverUrl.trim(),
      username: username.trim(),
      password,
    })
  }

  const renderShortcutField = (
    field: ShortcutField,
    label: string,
    ariaLabel: string,
  ) => (
    <div className="prefs-shortcut-row">
      <span className="prefs-row-label">{label}</span>
      <div className="prefs-shortcut-field">
        <ShortcutInput
          value={state.shortcuts[field]}
          ariaLabel={ariaLabel}
          onChange={value => commitShortcut(field, value)}
          onEditStart={() => clearFieldError(field)}
        />
        {errors[field] && (
          <div className="prefs-field-error" role="alert">{errors[field]}</div>
        )}
      </div>
    </div>
  )

  return (
    <div className="prefs-page" data-page="preferences">
      <header className="prefs-header" onPointerDown={beginMove}>
        <h1>偏好设置</h1>
        <button
          type="button"
          className="prefs-close"
          aria-label="关闭"
          title="关闭"
          onClick={() => send('close')}
        >
          <X />
        </button>
      </header>

      <div className="prefs-tabs" role="tablist" aria-label="设置分类">
        {TABS.map(item => (
          <button
            key={item.id}
            type="button"
            role="tab"
            aria-selected={tab === item.id}
            className={`prefs-tab${tab === item.id ? ' active' : ''}`}
            onClick={() => setTab(item.id)}
          >
            {item.label}
          </button>
        ))}
      </div>

      <div className="prefs-content" role="tabpanel">
        {tab === 'shortcuts' && (
          <>
            <div className="prefs-card prefs-shortcut-card">
              <div className="prefs-shortcut-head">
                <span className="prefs-section-label">功能</span>
                <span className="prefs-section-label">快捷键</span>
              </div>
              {renderShortcutField('new', '新建便签', '新建便签快捷键')}
              {renderShortcutField('showAll', '显示所有便签', '显示所有便签快捷键')}
              {renderShortcutField('hideAll', '隐藏所有便签', '隐藏所有便签快捷键')}
              {renderShortcutField('recall', '回忆便签', '回忆便签快捷键')}
            </div>
            <div className="prefs-card prefs-ai-card">
              <h3 className="prefs-section-title">划词快捷键（仅当前激活便签）</h3>
              {renderShortcutField('aiTranslate', '翻译选中文本', '翻译选中文本快捷键')}
              {renderShortcutField('aiExplain', '翻译讲解选中文本', '翻译讲解选中文本快捷键')}
              <p className="prefs-hint">
                选中文本后按快捷键触发；快捷键只在当前激活的便签窗口生效。API Key 实时从
                OpenCode 配置读取，不写入 DNote 配置。
              </p>
            </div>
            <div className="prefs-shortcuts-footer">
              <button type="button" className="prefs-text-button" onClick={restoreDefaultShortcuts}>
                恢复默认
              </button>
            </div>
          </>
        )}

        {tab === 'general' && (
          <div className="prefs-card">
            <div className="prefs-font-row">
              <span className="prefs-row-label">默认正文字体</span>
              <div className="prefs-font-controls">
                <span
                  className="prefs-font-value"
                  title={state.defaultFontFamily || 'JetBrains Mono（内置）'}
                >
                  {state.defaultFontFamily || 'JetBrains Mono（内置）'}
                </span>
                <button type="button" className="prefs-button" onClick={pickDefaultFont}>
                  选择字体
                </button>
                {state.defaultFontFamily && (
                  <button type="button" className="prefs-text-button" onClick={resetDefaultFont}>
                    恢复内置字体
                  </button>
                )}
              </div>
            </div>
            <p className="prefs-hint">
              未单独设置字体的便签都会使用这个字体；默认使用内置的 JetBrains Mono。
            </p>
            <div className="prefs-divider" />
            <label className="prefs-check-row">
              <input
                type="checkbox"
                checked={state.dockAtEdges}
                onChange={event => toggleDockAtEdges(event.target.checked)}
              />
              <span>拖到屏幕边缘时收纳便签</span>
            </label>
            <p className="prefs-hint prefs-indent-hint">
              把便签拖到屏幕左侧、右侧或顶部，便签会收纳成边缘标签；点击标签即可展开。
            </p>
          </div>
        )}

        {tab === 'data' && (
          <>
            <div className="prefs-card">
              <div className="prefs-data-head">
                <div className="prefs-data-icon"><Folder /></div>
                <div>
                  <h2 className="prefs-card-title">数据保存在这台电脑</h2>
                  <p className="prefs-hint prefs-hint-tight">
                    便签数据库保存在这台电脑；启用 AI 功能或便签记忆时，所选文本或便签正文会发送到
                    OpenCode 配置的 AI 提供方。
                  </p>
                </div>
              </div>
              <div className="prefs-divider" />
              <div className="prefs-data-path">
                <span className="prefs-data-path-label">数据目录</span>
                <code title={state.dataPath}>{state.dataPath || '—'}</code>
              </div>
              <div className="prefs-data-footer">
                <span className="prefs-data-counts">
                  {state.counts.active} 张使用中 · {state.counts.library} 张已入库
                </span>
                <button
                  type="button"
                  className="prefs-button"
                  title="打开数据目录"
                  onClick={() => send('openDataDir')}
                >
                  在文件管理器中显示
                </button>
              </div>
            </div>
            <p className="prefs-footnote">数据文件由 DNote 管理，直接修改或移动可能导致内容无法读取。</p>
          </>
        )}

        {tab === 'ai' && (
          <div className="prefs-card">
            <div className="prefs-select-row">
              <span className="prefs-row-label">OpenCode 提供方</span>
              <select
                className="prefs-select"
                aria-label="OpenCode 提供方"
                value={providerId}
                disabled={ai.providers.length === 0}
                onChange={event => selectProvider(event.target.value)}
              >
                {ai.providers.length === 0 && <option value="">未配置</option>}
                {ai.providers.map(provider => (
                  <option key={provider.id} value={provider.id}>
                    {provider.displayName === provider.id
                      ? provider.id
                      : `${provider.displayName} (${provider.id})`}
                  </option>
                ))}
              </select>
            </div>
            <div className="prefs-select-row">
              <span className="prefs-row-label">模型</span>
              <select
                className="prefs-select"
                aria-label="模型"
                value={modelId}
                disabled={ai.providers.length === 0 || models.length === 0}
                onChange={event => selectModel(event.target.value)}
              >
                {models.length === 0 && <option value="">未配置</option>}
                {models.map(model => (
                  <option key={model} value={model}>{model}</option>
                ))}
              </select>
            </div>
            <p className={`prefs-hint${aiStatusIsError ? ' error' : ''}`}>{aiStatus}</p>
            <div className="prefs-divider" />
            <label className="prefs-check-row">
              <input
                type="checkbox"
                checked={state.memory.enabled}
                onChange={event => toggleMemory(event.target.checked)}
              />
              <span>自动整理便签记忆（Ctrl+S/启动静默抽取，正文发送给所选 AI 模型）</span>
            </label>
            <div className="prefs-memory-row">
              <div className="prefs-memory-status">
                {state.memory.organizing ? (
                  <div>正在整理...</div>
                ) : (
                  <>
                    <div>
                      已整理 {state.memory.extracted} 篇 · 待整理 {state.memory.pending} 篇
                    </div>
                    {memoryErrorText && (
                      <div className="prefs-memory-error">上次错误：{memoryErrorText}</div>
                    )}
                  </>
                )}
              </div>
              <button
                type="button"
                className="prefs-button"
                disabled={!state.memory.enabled}
                onClick={() => send('organizeMemory')}
              >
                立即整理
              </button>
            </div>
          </div>
        )}

        {tab === 'cloud' && (
          <div className="prefs-card" aria-busy={cloud.busy}>
            <h2 className="prefs-card-title">云端同步</h2>
            <p className="prefs-hint">
              使用账号密码将本机便签、记忆和图片附件保存到自己的 NoteServer。密码只用于本次登录/注册，
              不会写入配置；登录令牌保存在本机 cloud.json。
            </p>
            <div className="prefs-field-row">
              <span className="prefs-field-label">服务器</span>
              <input
                className="prefs-input"
                aria-label="服务器"
                placeholder="https://8.141.113.19"
                value={serverUrl}
                disabled={cloud.busy}
                onChange={event => setServerUrl(event.target.value)}
              />
            </div>
            <div className="prefs-field-row">
              <span className="prefs-field-label">账号</span>
              <input
                className="prefs-input"
                aria-label="账号"
                placeholder="3–32 位小写字母、数字或 _ . -"
                value={username}
                disabled={cloud.busy}
                onChange={event => setUsername(event.target.value)}
              />
            </div>
            <div className="prefs-field-row">
              <span className="prefs-field-label">密码</span>
              <input
                className="prefs-input"
                aria-label="密码"
                type="password"
                autoComplete="off"
                placeholder="至少 8 位，只用于登录/注册，不会保存"
                value={password}
                disabled={cloud.busy}
                onChange={event => setPassword(event.target.value)}
              />
            </div>
            <div className="prefs-button-row">
              <button
                type="button"
                className="prefs-button"
                disabled={!cloudIdle}
                onClick={() => submitCloudAuth('cloudLogin')}
              >
                登录
              </button>
              <button
                type="button"
                className="prefs-button"
                disabled={!cloudIdle}
                onClick={() => submitCloudAuth('cloudRegister')}
              >
                注册并登录
              </button>
              <button
                type="button"
                className="prefs-button"
                disabled={!cloudIdle || !cloud.loggedIn}
                onClick={() => send('cloudLogout')}
              >
                退出登录
              </button>
            </div>
            <div className="prefs-cloud-status-row">
              <span className="prefs-hint prefs-cloud-status">
                {cloud.status || DEFAULT_CLOUD_STATUS}
              </span>
              {cloud.busy && <span className="prefs-busy">处理中…</span>}
            </div>
            <div className="prefs-divider" />
            <div className="prefs-button-row">
              <button
                type="button"
                className="prefs-button"
                disabled={!cloudIdle || !cloud.loggedIn}
                onClick={() => send('cloudUpload')}
              >
                上传到云端
              </button>
              <button
                type="button"
                className="prefs-button"
                disabled={!cloudIdle || !cloud.loggedIn}
                onClick={() => send('cloudRestore')}
              >
                从云端恢复
              </button>
              <button
                type="button"
                className="prefs-button"
                disabled={!(cloud.busy && cloud.cancelEnabled)}
                onClick={() => send('cloudCancel')}
              >
                取消
              </button>
            </div>
            <p className="prefs-hint prefs-footnote-tight">
              上传前会先检查云端版本，若云端已有新版本会询问是否覆盖；恢复会用云端快照替换本地便签、
              记忆和图片，当前数据会先备份到 backup/cloud-restore-*。
            </p>
          </div>
        )}
      </div>
    </div>
  )
}
