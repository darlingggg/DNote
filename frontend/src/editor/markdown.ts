import type { Editor } from '@tiptap/core'
import type { Fragment, Node as PMNode } from '@tiptap/pm/model'
import { isSafeMediaUrl, safeExternalUrl } from './links'

/* ------------------------------- Serializer ------------------------------- */

export function noteMarkdown(editor: Editor): string {
  const blocks: string[] = []
  editor.state.doc.forEach(node => {
    const block = serializeBlock(node)
    if (block) blocks.push(block)
  })
  return blocks.join('\n\n')
}

function serializeChildren(parent: PMNode): string {
  const blocks: string[] = []
  parent.forEach(child => {
    const block = serializeBlock(child)
    if (block) blocks.push(block)
  })
  return blocks.join('\n\n')
}

function serializeBlock(node: PMNode): string {
  switch (node.type.name) {
    case 'paragraph': {
      const inline = serializeInline(node.content)
      return inline ? escapeBlockStartLines(inline) : ''
    }
    case 'heading': {
      const inline = serializeInline(node.content)
      const level = Math.min(6, Math.max(1, Number(node.attrs.level) || 1))
      return inline ? `${'#'.repeat(level)} ${inline}` : ''
    }
    case 'codeBlock':
      return serializeCodeBlock(node)
    case 'blockquote': {
      const inner = serializeChildren(node)
      if (!inner) return '>'
      return inner.split('\n').map(line => line ? `> ${line}` : '>').join('\n')
    }
    case 'bulletList':
    case 'orderedList':
    case 'taskList':
      return serializeList(node, 0)
    case 'horizontalRule':
      return '---'
    case 'image':
      return serializeImage(node)
    case 'table':
      return serializeTable(node)
    default:
      return node.isTextblock ? escapeBlockStartLines(serializeInline(node.content)) : serializeChildren(node)
  }
}

function serializeList(node: PMNode, depth: number): string {
  const kind = node.type.name
  const indent = '    '.repeat(depth)
  const lines: string[] = []
  let index = 0
  node.forEach(item => {
    index += 1
    let marker = '- '
    if (kind === 'orderedList') marker = `${Number(node.attrs.start ?? 1) + index - 1}. `
    else if (kind === 'taskList') marker = `- [${item.attrs.checked ? 'x' : ' '}] `
    const bodies: string[] = []
    const nested: string[] = []
    item.forEach(child => {
      if (child.type.name === 'bulletList' || child.type.name === 'orderedList' || child.type.name === 'taskList') {
        nested.push(serializeList(child, depth + 1))
      } else if (child.isTextblock) {
        const text = escapeBlockStartLines(serializeInline(child.content))
        if (text) bodies.push(text)
      } else {
        const text = serializeBlock(child)
        if (text) bodies.push(text)
      }
    })
    const contentLines = (bodies.join('\n') || '').split('\n')
    lines.push(indent + marker + contentLines[0])
    const continuation = indent + ' '.repeat(marker.length)
    for (const line of contentLines.slice(1)) lines.push(continuation + line)
    for (const text of nested) if (text) lines.push(text)
  })
  return lines.join('\n')
}

function serializeInline(content: Fragment): string {
  let output = ''
  content.forEach(child => {
    if (child.type.name === 'hardBreak') {
      output += '  \n'
      return
    }
    if (child.type.name === 'image') {
      output += serializeImage(child)
      return
    }
    if (!child.isText) {
      output += child.textContent
      return
    }
    const text = child.text ?? ''
    const marks = child.marks
    if (marks.some(mark => mark.type.name === 'code')) {
      output += serializeCodeSpan(text)
      return
    }
    const escaped = escapeInline(text)
    const leading = escaped.match(/^\s*/)?.[0] ?? ''
    const trailing = escaped.match(/\s*$/)?.[0] ?? ''
    const core = escaped.slice(leading.length, escaped.length - trailing.length)
    if (!core) {
      output += escaped
      return
    }
    const has = (name: string) => marks.some(mark => mark.type.name === name)
    let wrapped = core
    if (has('strike')) wrapped = `~~${wrapped}~~`
    if (has('italic')) wrapped = `*${wrapped}*`
    if (has('bold')) wrapped = `**${wrapped}**`
    if (has('underline')) wrapped = `<u>${wrapped}</u>`
    const link = marks.find(mark => mark.type.name === 'link')
    if (link) wrapped = `[${wrapped}](${markdownDestination(String(link.attrs.href ?? ''))})`
    output += leading + wrapped + trailing
  })
  return output
}

function serializeCodeSpan(text: string): string {
  const clean = text.replace(/\r?\n/g, ' ')
  const longest = Math.max(0, ...(clean.match(/`+/g) ?? []).map(run => run.length))
  const fence = '`'.repeat(longest + 1)
  const pad = clean.startsWith('`') || clean.endsWith('`')
    || (clean.startsWith(' ') && clean.endsWith(' ') && clean.trim().length > 0)
  return pad ? `${fence} ${clean} ${fence}` : `${fence}${clean}${fence}`
}

function serializeCodeBlock(node: PMNode): string {
  const text = node.textContent
  const longest = Math.max(0, ...(text.match(/`+/g) ?? []).map(run => run.length))
  const fence = '`'.repeat(Math.max(3, longest + 1))
  const language = typeof node.attrs.language === 'string' ? node.attrs.language : ''
  return `${fence}${language}\n${text}\n${fence}`
}

function serializeImage(node: PMNode): string {
  const alt = String(node.attrs.alt ?? '').replace(/\]/g, '\\]')
  return `![${alt}](${markdownDestination(String(node.attrs.src ?? ''))})`
}

function serializeTable(table: PMNode): string {
  const rows: PMNode[] = []
  table.forEach(row => {
    if (row.type.name === 'tableRow') rows.push(row)
  })
  if (!rows.length) return ''
  const columns = rows[0].childCount
  const cellText = (cell: PMNode): string => {
    const parts: string[] = []
    cell.forEach(child => {
      if (child.isTextblock) {
        parts.push(serializeInline(child.content).replace(/[ \t]*\n[ \t]*/g, '<br>'))
      } else {
        const text = serializeBlock(child)
        if (text) parts.push(text)
      }
    })
    return parts.join('<br>').replace(/\|/g, '\\|')
  }
  const rowLine = (row: PMNode): string => {
    const cells: string[] = []
    for (let index = 0; index < columns; index += 1) {
      const cell = index < row.childCount ? row.child(index) : null
      cells.push(` ${cell ? cellText(cell) : ''} `)
    }
    return `|${cells.join('|')}|`
  }
  const separators: string[] = []
  for (let index = 0; index < columns; index += 1) {
    const align = rows[0].child(index)?.firstChild?.attrs.textAlign
    separators.push(align === 'center' ? ':---:' : align === 'right' ? '---:' : '---')
  }
  return [rowLine(rows[0]), `| ${separators.join(' | ')} |`, ...rows.slice(1).map(rowLine)].join('\n')
}

function markdownDestination(target: string): string {
  if (!target) return '<>'
  if (!/[\s()<>]/.test(target)) return target
  return `<${target.replace(/</g, '\\<').replace(/>/g, '\\>')}>`
}

function escapeInline(text: string): string {
  return text.replace(/[\\`*_[\]<>~]/g, match => `\\${match}`)
}

function escapeBlockStartLines(text: string): string {
  return text.split('\n').map(escapeBlockStart).join('\n')
}

function escapeBlockStart(line: string): string {
  const match = line.match(/^(\s*)(.*)$/)
  if (!match || !match[2]) return line
  const [, indent, rest] = match
  if (/^\d+[.)](\s|$)/.test(rest)) return indent + rest.replace(/^(\d+)([.)])/, '$1\\$2')
  if (/^([-+*]\s|#{1,6}\s|>\s?|---)/.test(rest)) return indent + '\\' + rest
  return line
}

/* ------------------------------- Converter -------------------------------- */

type ListKind = 'bullet' | 'ordered' | 'task'
type ParsedListItem = { indent: number; kind: ListKind; checked?: boolean; text: string; start?: number }

export function markdownToHtml(markdown: string): string {
  return parseBlocks(markdown.replace(/\r\n?/g, '\n').split('\n'))
}

export function looksLikeMarkdown(text: string): boolean {
  if (!text.trim()) return false
  const lines = text.replace(/\r\n?/g, '\n').split('\n')
  if (lines.some((line, index) =>
    /^ {0,3}(#{1,6}\s|>\s?|`{3}|~{3}|([-*+]|\d+[.)])\s)/.test(line)
    || /^ {0,3}[-*+]\s\[[ xX]\](\s|$)/.test(line)
    || /^ {0,3}(?:-{3,}|\*{3,}|_{3,})\s*$/.test(line)
    || /^\s*\|.*\|\s*$/.test(line)
    || (line.includes('|') && index + 1 < lines.length && isTableSeparator(lines[index + 1]))
  )) return true
  return /\*\*[^*\n]+\*\*|__[^_\n]+__|~~[^~\n]+~~|`[^`\n]+`|\[[^\]\n]+\]\([^)\n]+\)|!\[[^\]\n]*\]\([^)\n]+\)|<u>[\s\S]*?<\/u>|(?:^|[\s(])\*[^\s*][^*\n]*\*(?=[\s.,!?;:)]|$)|(?:^|\s)_[^_\s][^_\n]*_(?=[\s.,!?;:)]|$)/i.test(text)
}

function escapeHtml(text: string): string {
  return text.replace(/[&<>"']/g, char =>
    char === '&' ? '&amp;' : char === '<' ? '&lt;' : char === '>' ? '&gt;' : char === '"' ? '&quot;' : '&#39;')
}

function parseBlocks(lines: string[]): string {
  const output: string[] = []
  let index = 0
  while (index < lines.length) {
    const line = lines[index]
    if (!line.trim()) {
      index += 1
      continue
    }
    const fence = line.match(/^ {0,3}(`{3,}|~{3,})\s*([\w+-]*)\s*$/)
    if (fence) {
      const marker = fence[1]
      const language = fence[2]
      const close = new RegExp(`^ {0,3}${marker[0] === '`' ? '`' : '~'}{${marker.length},}\\s*$`)
      const codeLines: string[] = []
      index += 1
      while (index < lines.length && !close.test(lines[index])) {
        codeLines.push(lines[index])
        index += 1
      }
      if (index < lines.length) index += 1
      output.push(`<pre><code${language ? ` class="language-${escapeHtml(language)}"` : ''}>${escapeHtml(codeLines.join('\n'))}</code></pre>`)
      continue
    }
    const heading = line.match(/^ {0,3}(#{1,6})\s+(.*?)(?:\s+#+)?\s*$/)
    if (heading) {
      const level = Math.min(3, heading[1].length)
      output.push(`<h${level}>${renderInline(heading[2])}</h${level}>`)
      index += 1
      continue
    }
    if (/^ {0,3}(?:-{3,}|\*{3,}|_{3,})\s*$/.test(line)) {
      output.push('<hr>')
      index += 1
      continue
    }
    if (isTableStart(lines, index)) {
      const { html, next } = parseTable(lines, index)
      output.push(html)
      index = next
      continue
    }
    if (/^ {0,3}>/.test(line)) {
      const quoteLines: string[] = []
      while (index < lines.length && /^ {0,3}>/.test(lines[index])) {
        quoteLines.push(lines[index].replace(/^ {0,3}> ?/, ''))
        index += 1
      }
      output.push(`<blockquote>${parseBlocks(quoteLines)}</blockquote>`)
      continue
    }
    if (parseListItem(line)) {
      const { html, next } = parseList(lines, index)
      output.push(html)
      index = next
      continue
    }
    const paragraph: string[] = []
    while (index < lines.length && lines[index].trim() && !isBlockStart(lines, index)) {
      paragraph.push(lines[index].trim())
      index += 1
    }
    if (paragraph.length) output.push(`<p>${paragraph.map(renderInline).join('<br>')}</p>`)
    else {
      output.push(`<p>${renderInline(line.trim())}</p>`)
      index += 1
    }
  }
  return output.join('')
}

function isBlockStart(lines: string[], index: number): boolean {
  const line = lines[index]
  if (/^ {0,3}(?:#{1,6}\s|`{3,}|~{3,}|>|[-*+]\s|\d+[.)]\s)/.test(line)) return true
  if (/^ {0,3}(?:-{3,}|\*{3,}|_{3,})\s*$/.test(line)) return true
  if (isTableStart(lines, index)) return true
  return false
}

function splitTableRow(line: string): string[] {
  let content = line.trim()
  if (content.startsWith('|')) content = content.slice(1)
  if (content.endsWith('|') && !content.endsWith('\\|')) content = content.slice(0, -1)
  const cells: string[] = []
  let current = ''
  for (let index = 0; index < content.length; index += 1) {
    const char = content[index]
    if (char === '\\' && index + 1 < content.length && content[index + 1] === '|') {
      current += '|'
      index += 1
    } else if (char === '|') {
      cells.push(current.trim())
      current = ''
    } else {
      current += char
    }
  }
  cells.push(current.trim())
  return cells
}

function isTableSeparator(line: string): boolean {
  if (!line.includes('-')) return false
  const cells = splitTableRow(line)
  return cells.length > 0 && cells.every(cell => /^:?-{3,}:?$/.test(cell))
}

function isTableStart(lines: string[], index: number): boolean {
  if (index + 1 >= lines.length) return false
  if (!lines[index].includes('|') || !lines[index + 1].includes('|')) return false
  return isTableSeparator(lines[index + 1]) && splitTableRow(lines[index + 1]).length === splitTableRow(lines[index]).length
}

function parseTable(lines: string[], start: number): { html: string; next: number } {
  const headerCells = splitTableRow(lines[start])
  const separatorCells = splitTableRow(lines[start + 1])
  const columns = Math.max(headerCells.length, separatorCells.length)
  const aligns: (string | null)[] = []
  for (let column = 0; column < columns; column += 1) {
    const cell = separatorCells[column] ?? ''
    const left = cell.startsWith(':')
    const right = cell.endsWith(':')
    aligns.push(left && right ? 'center' : right ? 'right' : left ? 'left' : null)
  }
  const cellHtml = (tag: string, value: string, column: number): string => {
    const align = aligns[column] ? ` style="text-align: ${aligns[column]}"` : ''
    return `<${tag}${align}>${renderInline(value.trim())}</${tag}>`
  }
  let index = start + 2
  const rows: string[][] = []
  while (index < lines.length && lines[index].trim() && lines[index].includes('|')) {
    rows.push(splitTableRow(lines[index]))
    index += 1
  }
  const header = `<tr>${Array.from({ length: columns }, (_, column) => cellHtml('th', headerCells[column] ?? '', column)).join('')}</tr>`
  const body = rows.map(row =>
    `<tr>${Array.from({ length: columns }, (_, column) => cellHtml('td', row[column] ?? '', column)).join('')}</tr>`).join('')
  return { html: `<table><tbody>${header}${body}</tbody></table>`, next: index }
}

function leadingIndent(line: string): number {
  let indent = 0
  for (const char of line) {
    if (char === ' ') indent += 1
    else if (char === '\t') indent += 4
    else break
  }
  return indent
}

function parseListItem(line: string): ParsedListItem | null {
  const match = line.match(/^(\s*)([-*+]|\d+[.)])\s+(.*)$/)
  if (!match) return null
  const indent = leadingIndent(match[1])
  const marker = match[2]
  const rest = match[3]
  if (/^\d/.test(marker)) return { indent, kind: 'ordered', text: rest, start: Number.parseInt(marker, 10) }
  const task = rest.match(/^\[([ xX])\](?:\s+(.*))?$/)
  if (task) return { indent, kind: 'task', checked: task[1].toLowerCase() === 'x', text: task[2] ?? '' }
  return { indent, kind: 'bullet', text: rest }
}

function dedent(lines: string[]): string[] {
  const indents = lines.filter(line => line.trim()).map(leadingIndent)
  const minimum = indents.length ? Math.min(...indents) : 0
  return lines.map(line => line.trim() ? line.replace(new RegExp(`^[ \\t]{0,${minimum}}`), '') : line)
}

function parseList(lines: string[], start: number): { html: string; next: number } {
  const first = parseListItem(lines[start])!
  const rootIndent = first.indent
  const rootKind = first.kind
  const items: (ParsedListItem & { nested: string[] })[] = []
  let index = start
  while (index < lines.length) {
    const line = lines[index]
    if (!line.trim()) break
    const item = parseListItem(line)
    if (!item) {
      if (leadingIndent(line) > rootIndent && items.length) {
        items[items.length - 1].nested.push(line)
        index += 1
        continue
      }
      break
    }
    if (item.indent < rootIndent) break
    if (item.indent === rootIndent) {
      if (item.kind !== rootKind) break
      items.push({ ...item, nested: [] })
      index += 1
      continue
    }
    if (!items.length) break
    items[items.length - 1].nested.push(line)
    index += 1
  }
  const renderItem = (item: ParsedListItem & { nested: string[] }): string => {
    const nested = item.nested.length ? parseBlocks(dedent(item.nested)) : ''
    const text = renderInline(item.text)
    if (rootKind === 'task') {
      return `<li data-type="taskItem" data-checked="${item.checked ? 'true' : 'false'}"><p>${text}</p>${nested}</li>`
    }
    return `<li><p>${text}</p>${nested}</li>`
  }
  let html: string
  if (rootKind === 'task') html = `<ul data-type="taskList">${items.map(renderItem).join('')}</ul>`
  else if (rootKind === 'ordered') {
    const startNumber = items[0]?.start ?? 1
    html = `<ol${startNumber !== 1 ? ` start="${startNumber}"` : ''}>${items.map(renderItem).join('')}</ol>`
  } else html = `<ul>${items.map(renderItem).join('')}</ul>`
  return { html, next: index }
}

function renderInline(input: string): string {
  let output = ''
  let index = 0
  const length = input.length
  while (index < length) {
    const rest = input.slice(index)
    const char = input[index]
    if (char === '\\' && index + 1 < length && /[\\`*_{}\[\]()#+\-.!~<>|]/.test(input[index + 1])) {
      output += escapeHtml(input[index + 1])
      index += 2
      continue
    }
    if (char === '`') {
      let run = 1
      while (index + run < length && input[index + run] === '`') run += 1
      const fence = '`'.repeat(run)
      let close = input.indexOf(fence, index + run)
      while (close !== -1 && input[close + run] === '`') close = input.indexOf(fence, close + run + 1)
      if (close !== -1) {
        let content = input.slice(index + run, close)
        if (content.startsWith(' ') && content.endsWith(' ') && content.trim()) content = content.slice(1, -1)
        output += `<code>${escapeHtml(content)}</code>`
        index = close + run
        continue
      }
    }
    if (char === '!' && rest[1] === '[') {
      const match = rest.match(/^!\[([^\]]*)\]\(\s*(<[^>]*>|[^\s)]+)(?:\s+["'][^"']*["'])?\s*\)/)
      if (match) {
        const src = match[2].startsWith('<') ? match[2].slice(1, -1) : match[2]
        if (isSafeMediaUrl(src) || /^https?:\/\//i.test(src)) {
          output += `<img src="${escapeHtml(src)}" alt="${escapeHtml(match[1])}">`
          index += match[0].length
          continue
        }
      }
    }
    if (char === '[') {
      const match = rest.match(/^\[([^\]]+)\]\(\s*(<[^>]*>|[^\s)]+)(?:\s+["'][^"']*["'])?\s*\)/)
      if (match) {
        const rawHref = match[2].startsWith('<') ? match[2].slice(1, -1) : match[2]
        const href = safeExternalUrl(rawHref)
        if (href) {
          output += `<a href="${escapeHtml(href)}" rel="noopener noreferrer">${renderInline(match[1])}</a>`
          index += match[0].length
          continue
        }
      }
    }
    if ((char === '*' || char === '_') && rest[1] === char) {
      const match = rest.match(char === '*' ? /^\*\*([\s\S]+?)\*\*/ : /^__([\s\S]+?)__/)
      if (match) {
        output += `<strong>${renderInline(match[1])}</strong>`
        index += match[0].length
        continue
      }
    }
    if (char === '~' && rest[1] === '~') {
      const match = rest.match(/^~~([\s\S]+?)~~/)
      if (match) {
        output += `<s>${renderInline(match[1])}</s>`
        index += match[0].length
        continue
      }
    }
    if (char === '<') {
      const match = rest.match(/^<u>([\s\S]*?)<\/u>/i)
      if (match) {
        output += `<u>${renderInline(match[1])}</u>`
        index += match[0].length
        continue
      }
    }
    if (char === '*' || char === '_') {
      const match = char === '*'
        ? rest.match(/^\*([^\s*](?:[^*\n]*[^\s*])?)\*/)
        : rest.match(/^_([^\s_](?:[^_\n]*[^\s_])?)_/)
      if (match) {
        output += `<em>${renderInline(match[1])}</em>`
        index += match[0].length
        continue
      }
    }
    let next = index + 1
    while (next < length && !'\\`![*_~<'.includes(input[next])) next += 1
    output += escapeHtml(input.slice(index, next))
    index = next
  }
  return output
}
