import { describe, expect, it } from 'vitest'
import type { AttachmentDto } from '../bridge/types'
import { legacyHtmlToTiptap } from './legacyHtml'

const attachments: AttachmentDto[] = [{
  path: '/home/user/Pics/pic 1.png',
  filename: 'pic 1.png',
  url: 'dnote://media/note-1/pic 1.png',
}]

const legacyHtml = [
  '<p><span style="font-family:\'JetBrains Mono\'">plain <span style="font-weight: 600">bold</span>',
  ' <span style="font-style: italic">italic</span>',
  ' <span style="text-decoration: underline">under</span>',
  ' <span style="text-decoration: line-through">strike</span>',
  ' <span style="background-color: rgba(0, 0, 0, 0.004); font-family: \'Noto Sans Mono\'">inline</span>',
  ' <span style="background-color: #ffe58a">mark</span>',
  ' <a href="https://example.com">link</a> <a href="javascript:alert(1)">bad</a></span></p>',
  '<script>alert(1)</script><iframe src="https://evil.example"></iframe>',
  '<p><img src="file:///home/user/Pics/pic%201.png" width="200"></p>',
  '<p style="background-color:rgba(0,0,0,0.06)">let x = 1 &lt; 2</p>',
  '<h2>Heading</h2>',
  '<ul><li><p>one</p></li></ul>',
  '<table><tr><th>A</th><th>B</th></tr><tr><td>1</td><td>2</td></tr></table>',
  '<p style="margin-left:12px">☐ root</p>',
  '<p style="margin-left:36px">☐ child</p>',
  '<p style="margin-left:60px">☑ grandchild</p>',
  '<p style="margin-left:36px">☐ sibling <strong>bold</strong></p>',
  '<p style="margin-left:12px">☐ root2</p>',
  '<p>after</p>',
].join('')

describe('legacyHtmlToTiptap', () => {
  const html = legacyHtmlToTiptap(legacyHtml, 'note-1', attachments)

  it('strips dangerous tags and unsafe links', () => {
    expect(html).not.toContain('<script')
    expect(html).not.toContain('<iframe')
    expect(html).not.toContain('javascript:')
    expect(html).toContain('href="https://example.com/"')
  })

  it('rewrites managed attachment image sources', () => {
    expect(html).toContain('src="dnote://media/note-1/pic 1.png"')
    expect(html).not.toContain('file://')
    expect(html).toContain('width="200"')
  })

  it('preserves marks, code, highlight, tables and headings', () => {
    expect(html).toContain('<h2>Heading</h2>')
    expect(html).toContain('<code>inline</code>')
    expect(html).toMatch(/<mark[^>]*data-color=/)
    expect(html).toContain('<table>')
    expect(html).toContain('<td>1</td>')
    expect(html).toContain('<pre><code>let x = 1 &lt; 2</code></pre>')
    expect(html).toContain('font-weight: 600')
  })

  it('converts nested todo paragraphs into task lists', () => {
    expect(html).not.toContain('☐')
    expect(html).not.toContain('☑')
    expect(html.match(/data-type="taskItem"/g)).toHaveLength(5)
    expect(html.match(/<ul data-type="taskList">/g)).toHaveLength(3)
    expect(html.match(/data-checked="true"/g)).toHaveLength(1)
    expect(html).toContain('<strong>bold</strong>')
    expect(html).toContain('<p>after</p>')
  })
})