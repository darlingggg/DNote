import { Fragment, type ReactNode } from 'react'

export type InlineNode =
  | { type: 'text'; value: string }
  | { type: 'code'; value: string }
  | { type: 'bold'; children: InlineNode[] }
  | { type: 'italic'; children: InlineNode[] }
  | { type: 'link'; children: InlineNode[]; href: string | null }

export type MarkdownBlock =
  | { type: 'heading'; level: number; content: InlineNode[] }
  | { type: 'paragraph'; lines: InlineNode[][] }
  | { type: 'code'; language: string; code: string }
  | { type: 'list'; ordered: boolean; items: InlineNode[][] }

/** Only http(s) and mailto links keep a safe href; everything else renders as text. */
export function sanitizeUrl(raw: string): string | null {
  const url = raw.trim()
  if (!url || /[\u0000-\u001f\s]/.test(url)) return null
  return /^(https?:|mailto:)/i.test(url) ? url : null
}

function findUnderscoreClose(text: string, marker: string, start: number): number {
  let position = start
  while (position <= text.length - marker.length) {
    const found = text.indexOf(marker, position)
    if (found < 0) return -1
    const after = text[found + marker.length] ?? ''
    if (found > start && !/[A-Za-z0-9]/.test(after)) return found
    position = found + marker.length
  }
  return -1
}

export function parseInline(text: string): InlineNode[] {
  const nodes: InlineNode[] = []
  let buffer = ''
  const flush = () => {
    if (buffer) {
      nodes.push({ type: 'text', value: buffer })
      buffer = ''
    }
  }

  let index = 0
  while (index < text.length) {
    const character = text[index]

    if (character === '`') {
      const end = text.indexOf('`', index + 1)
      if (end > index + 1) {
        flush()
        nodes.push({ type: 'code', value: text.slice(index + 1, end) })
        index = end + 1
        continue
      }
    }

    if (character === '[') {
      const labelEnd = text.indexOf(']', index + 1)
      if (labelEnd > index && text[labelEnd + 1] === '(') {
        const urlEnd = text.indexOf(')', labelEnd + 2)
        if (urlEnd > labelEnd + 1) {
          flush()
          nodes.push({
            type: 'link',
            children: parseInline(text.slice(index + 1, labelEnd)),
            href: sanitizeUrl(text.slice(labelEnd + 2, urlEnd)),
          })
          index = urlEnd + 1
          continue
        }
      }
    }

    const boldMarkers = ['**', '__']
    let matchedBold = false
    for (const marker of boldMarkers) {
      if (!text.startsWith(marker, index)) continue
      if (marker === '__' && index > 0 && /[A-Za-z0-9]/.test(text[index - 1])) continue
      const end = marker === '__'
        ? findUnderscoreClose(text, marker, index + marker.length)
        : text.indexOf(marker, index + marker.length)
      if (end > index + marker.length) {
        flush()
        nodes.push({ type: 'bold', children: parseInline(text.slice(index + marker.length, end)) })
        index = end + marker.length
        matchedBold = true
        break
      }
    }
    if (matchedBold) continue

    const italicMarkers = ['*', '_']
    let matchedItalic = false
    for (const marker of italicMarkers) {
      if (character !== marker) continue
      if (marker === '_' && index > 0 && /[A-Za-z0-9]/.test(text[index - 1])) continue
      const end = marker === '_'
        ? findUnderscoreClose(text, marker, index + 1)
        : text.indexOf(marker, index + 1)
      if (end > index + 1) {
        flush()
        nodes.push({ type: 'italic', children: parseInline(text.slice(index + 1, end)) })
        index = end + 1
        matchedItalic = true
        break
      }
    }
    if (matchedItalic) continue

    buffer += character
    index += 1
  }

  flush()
  return nodes
}

function isBlockStart(line: string): boolean {
  return /^```/.test(line)
    || /^#{1,6}\s+/.test(line)
    || /^\s*[-*+]\s+/.test(line)
    || /^\s*\d+[.)]\s+/.test(line)
}

export function parseMarkdown(markdown: string): MarkdownBlock[] {
  const lines = markdown.replace(/\r\n?/g, '\n').split('\n')
  const blocks: MarkdownBlock[] = []
  let index = 0

  while (index < lines.length) {
    const line = lines[index]

    if (!line.trim()) {
      index += 1
      continue
    }

    const fence = line.match(/^```(.*)$/)
    if (fence) {
      const code: string[] = []
      index += 1
      while (index < lines.length && !/^```\s*$/.test(lines[index])) {
        code.push(lines[index])
        index += 1
      }
      if (index < lines.length) index += 1
      blocks.push({ type: 'code', language: fence[1].trim(), code: code.join('\n') })
      continue
    }

    const heading = line.match(/^(#{1,6})\s+(.*)$/)
    if (heading) {
      blocks.push({
        type: 'heading',
        level: heading[1].length,
        content: parseInline(heading[2].trim()),
      })
      index += 1
      continue
    }

    const unordered = line.match(/^\s*[-*+]\s+(.*)$/)
    const ordered = line.match(/^\s*\d+[.)]\s+(.*)$/)
    if (unordered || ordered) {
      const isOrdered = Boolean(ordered)
      const items: InlineNode[][] = []
      while (index < lines.length) {
        const item = lines[index].match(isOrdered ? /^\s*\d+[.)]\s+(.*)$/ : /^\s*[-*+]\s+(.*)$/)
        if (!item) break
        items.push(parseInline(item[1].trim()))
        index += 1
      }
      blocks.push({ type: 'list', ordered: isOrdered, items })
      continue
    }

    const paragraphLines: InlineNode[][] = []
    while (index < lines.length) {
      const current = lines[index]
      if (!current.trim()) break
      if (paragraphLines.length > 0 && isBlockStart(current)) break
      paragraphLines.push(parseInline(current.trim()))
      index += 1
    }
    blocks.push({ type: 'paragraph', lines: paragraphLines })
  }

  return blocks
}

function renderInline(nodes: InlineNode[], prefix = ''): ReactNode[] {
  return nodes.map((node, index) => {
    const key = `${prefix}${index}`
    switch (node.type) {
      case 'text':
        return node.value
      case 'code':
        return <code key={key}>{node.value}</code>
      case 'bold':
        return <strong key={key}>{renderInline(node.children, `${key}.`)}</strong>
      case 'italic':
        return <em key={key}>{renderInline(node.children, `${key}.`)}</em>
      case 'link':
        return node.href
          ? (
            <span key={key} className="recall-md-link" title={node.href}>
              {renderInline(node.children, `${key}.`)}
            </span>
          )
          : <Fragment key={key}>{renderInline(node.children, `${key}.`)}</Fragment>
    }
  })
}

export function MarkdownAnswer({ markdown }: { markdown: string }) {
  const blocks = parseMarkdown(markdown)
  return (
    <div className="recall-markdown">
      {blocks.map((block, index) => {
        switch (block.type) {
          case 'heading': {
            const level = Math.min(block.level, 4)
            const Heading = `h${level}` as 'h1' | 'h2' | 'h3' | 'h4'
            return <Heading key={index}>{renderInline(block.content, `${index}.`)}</Heading>
          }
          case 'paragraph':
            return (
              <p key={index}>
                {block.lines.map((line, lineIndex) => (
                  <Fragment key={lineIndex}>
                    {lineIndex > 0 && <br />}
                    {renderInline(line, `${index}.${lineIndex}.`)}
                  </Fragment>
                ))}
              </p>
            )
          case 'code':
            return (
              <pre key={index}>
                <code>{block.code}</code>
              </pre>
            )
          case 'list': {
            const List = block.ordered ? 'ol' : 'ul'
            return (
              <List key={index}>
                {block.items.map((item, itemIndex) => (
                  <li key={itemIndex}>{renderInline(item, `${index}.${itemIndex}.`)}</li>
                ))}
              </List>
            )
          }
        }
      })}
    </div>
  )
}
