import { describe, expect, it } from 'vitest'
import type { NoteDto } from '../../bridge/types'
import {
  buildFolderTree,
  displayTitle,
  filterNotes,
  formatNoteTime,
  normalizeLocation,
} from './libraryModel'

function note(id: string, plainText: string, location = ''): NoteDto {
  return {
    id,
    color: 0,
    customColor: '',
    fontFamily: '',
    pinned: false,
    hidden: false,
    inLibrary: false,
    location,
    dockEdge: '',
    dockScreen: '',
    x: 0,
    y: 0,
    width: 520,
    height: 620,
    createdAt: '2026-12-25T09:05:00',
    updatedAt: '2026-12-25T09:05:00',
    reminderAt: '',
    reminderFired: false,
    contentHtml: '',
    contentJson: '',
    plainText,
    opacity: 1,
    fontPointSize: 11,
    layoutVersion: 3,
    attachments: [],
    collapsedTodos: [],
  }
}

describe('library model', () => {
  it('normalizes locations like the C++ side', () => {
    expect(normalizeLocation(' 工作\\会议 / ./记录 ')).toBe('工作/会议/记录')
    expect(normalizeLocation('../x')).toBe('')
    expect(normalizeLocation('///  ')).toBe('')
  })

  it('derives display titles and fallback labels', () => {
    expect(displayTitle('\n  \n第一行\n第二行')).toBe('第一行')
    expect(displayTitle('')).toBe('空白便签')
    expect(displayTitle('a'.repeat(81))).toBe(`${'a'.repeat(80)}…`)
  })

  it('formats timestamps as yyyy/M/d HH:mm', () => {
    expect(formatNoteTime('2026-12-25T09:05:00')).toBe('2026/12/25 09:05')
    expect(formatNoteTime('')).toBe('')
    expect(formatNoteTime('not-a-date')).toBe('')
  })

  it('builds nested folders with ancestor and descendant counts', () => {
    const notes = [
      note('1', '甲', '工作/会议/周会'),
      note('2', '乙', '工作/文档'),
      note('3', '丙', ''),
      note('4', '丁', '生活'),
    ]
    const summary = buildFolderTree(notes)
    expect(summary.total).toBe(4)
    expect(summary.unclassified).toBe(1)
    expect(summary.folders.map(folder => folder.name)).toEqual(['工作', '生活'].sort((a, b) => a.localeCompare(b, 'zh-CN')))
    const work = summary.folders.find(folder => folder.name === '工作')!
    expect(work.count).toBe(2)
    expect(work.children.map(folder => [folder.name, folder.count])).toEqual([
      ['会议', 1],
      ['文档', 1],
    ])
    expect(work.children.find(folder => folder.name === '会议')!.children[0]).toMatchObject({
      name: '周会',
      path: '工作/会议/周会',
      count: 1,
    })
  })

  it('filters folders including descendants and sorts by title', () => {
    const notes = [
      note('b', 'B 便签', '工作/会议'),
      note('a', 'A 便签', '工作'),
      note('c', 'C 便签', '工作之外'),
      note('d', 'D 便签', ''),
    ]
    expect(filterNotes(notes, { kind: 'all' }).map(item => item.id)).toEqual(['a', 'b', 'c', 'd'])
    expect(filterNotes(notes, { kind: 'folder', path: '工作' }).map(item => item.id)).toEqual(['a', 'b'])
    expect(filterNotes(notes, { kind: 'unclassified' }).map(item => item.id)).toEqual(['d'])
  })
})
