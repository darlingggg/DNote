import { describe, expect, it } from 'vitest'
import { Editor } from '@tiptap/core'
import { createNoteExtensions } from './extensions'
import { looksLikeMarkdown, markdownToHtml, noteMarkdown } from './markdown'

function serialize(html: string): string {
  const editor = new Editor({ extensions: createNoteExtensions(), content: html })
  const markdown = noteMarkdown(editor)
  editor.destroy()
  return markdown
}

describe('markdownToHtml', () => {
  it('converts common block and inline constructs safely', () => {
    const html = markdownToHtml([
      '# 标题',
      '',
      '**粗体** *斜体* ~~删除线~~ <u>下划线</u> `code` [好的](https://example.com) [坏链接](javascript:alert(1))',
      '',
      '- 项目',
      '- [ ] 待办',
      '  - [x] 子待办',
      '',
      '> 引用 **重点**',
      '',
      '```js',
      'const a = 1 < 2',
      '```',
      '',
      '| A | B |',
      '| --- | ---: |',
      '| 1 | 2 |',
      '',
      '---',
      '',
      '![pic](dnote://media/n1/pic.png)',
    ].join('\n'))

    expect(html).toContain('<h1>标题</h1>')
    expect(html).toContain('<strong>粗体</strong>')
    expect(html).toContain('<em>斜体</em>')
    expect(html).toContain('<s>删除线</s>')
    expect(html).toContain('<u>下划线</u>')
    expect(html).toContain('<code>code</code>')
    expect(html).toContain('<a href="https://example.com/"')
    expect(html).not.toContain('href="javascript:')
    expect(html).toContain('<ul>')
    expect(html).toContain('<ul data-type="taskList">')
    expect(html).toContain('data-checked="false"><p>待办</p>')
    expect(html).toContain('data-checked="true"><p>子待办</p>')
    expect(html).toContain('<blockquote>')
    expect(html).toContain('<pre><code class="language-js">const a = 1 &lt; 2</code></pre>')
    expect(html).toContain('<table><tbody>')
    expect(html).toContain('<th>A</th>')
    expect(html).toContain('<td style="text-align: right">2</td>')
    expect(html).toContain('<hr>')
    expect(html).toContain('<img src="dnote://media/n1/pic.png" alt="pic">')
  })

  it('detects markdown-like paste text', () => {
    expect(looksLikeMarkdown('# heading')).toBe(true)
    expect(looksLikeMarkdown('- [ ] todo')).toBe(true)
    expect(looksLikeMarkdown('**bold** and `code`')).toBe(true)
    expect(looksLikeMarkdown('a | b\n--- | ---\n1 | 2')).toBe(true)
    expect(looksLikeMarkdown('普通的一段中文文本')).toBe(false)
    expect(looksLikeMarkdown('a * b')).toBe(false)
  })
})

describe('noteMarkdown serialization', () => {
  it('serializes editor marks, lists, code, tables and images', () => {
    const markdown = serialize([
      '<h1>Title</h1>',
      '<p><strong>bold</strong> <em>it</em> <s>strike</s> <u>under</u> <code>code</code>',
      ' <a href="https://example.com/">link</a></p>',
      '<ul><li><p>one</p></li><li><p>two</p></li></ul>',
      '<ol><li><p>first</p></li></ol>',
      '<ul data-type="taskList"><li data-type="taskItem" data-checked="true"><p>done</p></li>',
      '<li data-type="taskItem" data-checked="false"><p>todo</p></li></ul>',
      '<pre><code>let a = 1</code></pre>',
      '<blockquote><p>quote</p></blockquote>',
      '<table><tbody><tr><th>A</th><th>B</th></tr><tr><td>1</td><td>2</td></tr></tbody></table>',
      '<p><img src="dnote://media/n1/pic.png" alt="pic"></p>',
      '<hr>',
    ].join(''))

    expect(markdown).toContain('# Title')
    expect(markdown).toContain('**bold**')
    expect(markdown).toContain('*it*')
    expect(markdown).toContain('~~strike~~')
    expect(markdown).toContain('<u>under</u>')
    expect(markdown).toContain('`code`')
    expect(markdown).toContain('[link](https://example.com/)')
    expect(markdown).toContain('- one\n- two')
    expect(markdown).toContain('1. first')
    expect(markdown).toContain('- [x] done')
    expect(markdown).toContain('- [ ] todo')
    expect(markdown).toContain('```\nlet a = 1\n```')
    expect(markdown).toContain('> quote')
    expect(markdown).toContain('| A | B |')
    expect(markdown).toContain('| --- | --- |')
    expect(markdown).toContain('![pic](dnote://media/n1/pic.png)')
    expect(markdown).toContain('---')
  })

  it('round-trips basic serializer output through markdownToHtml', () => {
    const markdown = serialize([
      '<h2>Title</h2>',
      '<p><strong>bold</strong> and <em>italic</em> and <a href="https://example.com/">link</a></p>',
      '<ul data-type="taskList"><li data-type="taskItem" data-checked="false"><p>todo</p></li></ul>',
      '<blockquote><p>quote</p></blockquote>',
      '<table><tbody><tr><th>A</th><th>B</th></tr><tr><td>1</td><td>2</td></tr></tbody></table>',
    ].join(''))
    const html = markdownToHtml(markdown)
    expect(html).toContain('<h2>Title</h2>')
    expect(html).toContain('<strong>bold</strong>')
    expect(html).toContain('<em>italic</em>')
    expect(html).toContain('<a href="https://example.com/"')
    expect(html).toContain('<li data-type="taskItem" data-checked="false"><p>todo</p></li>')
    expect(html).toContain('<blockquote>')
    expect(html).toContain('<th>A</th>')
  })
})