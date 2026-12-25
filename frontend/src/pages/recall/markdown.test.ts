import { describe, expect, it } from 'vitest'
import { parseInline, parseMarkdown, sanitizeUrl } from './markdown'

describe('recall markdown helpers', () => {
  it('sanitizes external links and rejects unsafe schemes', () => {
    expect(sanitizeUrl('https://example.com/a')).toBe('https://example.com/a')
    expect(sanitizeUrl('mailto:me@example.com')).toBe('mailto:me@example.com')
    expect(sanitizeUrl('javascript:alert(1)')).toBeNull()
    expect(sanitizeUrl('data:text/html,evil')).toBeNull()
    expect(sanitizeUrl(' https://example.com/x y')).toBeNull()
  })

  it('parses inline bold, italic, code and links', () => {
    expect(parseInline('你好 **世界** 和 *斜体* 与 `code`')).toEqual([
      { type: 'text', value: '你好 ' },
      { type: 'bold', children: [{ type: 'text', value: '世界' }] },
      { type: 'text', value: ' 和 ' },
      { type: 'italic', children: [{ type: 'text', value: '斜体' }] },
      { type: 'text', value: ' 与 ' },
      { type: 'code', value: 'code' },
    ])
    expect(parseInline('[文档](https://example.com)')).toEqual([
      {
        type: 'link',
        children: [{ type: 'text', value: '文档' }],
        href: 'https://example.com',
      },
    ])
    expect(parseInline('[危险](javascript:alert)')[0]).toEqual({
      type: 'link',
      children: [{ type: 'text', value: '危险' }],
      href: null,
    })
    expect(parseInline('snake_case_name')).toEqual([{ type: 'text', value: 'snake_case_name' }])
  })

  it('parses headings, paragraphs, lists and fenced code blocks', () => {
    const blocks = parseMarkdown([
      '# 标题',
      '',
      '第一行 **加粗**',
      '第二行',
      '',
      '- 项目一',
      '- 项目二',
      '',
      '1. 步骤一',
      '2. 步骤二',
      '',
      '```ts',
      'const answer = 42',
      '```',
    ].join('\n'))
    expect(blocks.map(block => block.type)).toEqual([
      'heading', 'paragraph', 'list', 'list', 'code',
    ])
    expect(blocks[0]).toMatchObject({ type: 'heading', level: 1 })
    expect(blocks[1]).toMatchObject({ type: 'paragraph' })
    expect(blocks[2]).toMatchObject({ type: 'list', ordered: false })
    expect(blocks[3]).toMatchObject({ type: 'list', ordered: true })
    expect(blocks[4]).toEqual({ type: 'code', language: 'ts', code: 'const answer = 42' })
  })
})
