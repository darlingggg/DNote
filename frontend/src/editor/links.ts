const ALLOWED_PROTOCOLS = ['http:', 'https:', 'mailto:']
const EMAIL = /^[^\s@]+@[^\s@]+\.[^\s@]+$/

/** Validates an already-formed external URL; only http(s) and mailto are allowed. */
export function safeExternalUrl(input: string): string | null {
  const value = input.trim()
  if (!value) return null
  try {
    const url = new URL(value)
    return ALLOWED_PROTOCOLS.includes(url.protocol) ? url.href : null
  } catch {
    return null
  }
}

/** Accepts a URL, bare domain or e-mail address and returns a safe absolute link. */
export function normalizeLinkInput(input: string): string | null {
  const value = input.trim()
  if (!value) return null
  const candidate = /^[a-z][a-z\d+.-]*:/i.test(value) && !/^[^/]+:\d+(?:\/|$)/.test(value)
    ? value
    : EMAIL.test(value) ? `mailto:${value}` : `https://${value}`
  return safeExternalUrl(candidate)
}

/** Managed note attachments only: dnote://media/<noteId>/<filename>. */
export function isSafeMediaUrl(src: string): boolean {
  return /^dnote:\/\/media\/[^/]+\/.+$/.test(src)
}
