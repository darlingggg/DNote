export type SlashCommandId =
  | 'h1' | 'h2' | 'h3' | 'body'
  | 'bullet' | 'ordered' | 'todo'
  | 'codeBlock' | 'inlineCode' | 'quote'
  | 'hr' | 'link' | 'image' | 'table' | 'highlight' | 'clear'

export type SlashCommand = {
  id: SlashCommandId
  title: string
  hint: string
  keywords: string
}

export const MAX_SLASH_FILTER = 12

export const SLASH_COMMANDS: SlashCommand[] = [
  { id: 'h1', title: '标题 1', hint: '1', keywords: 'h1 biaoti bt 标题1' },
  { id: 'h2', title: '标题 2', hint: '2', keywords: 'h2 biaoti bt 标题2' },
  { id: 'h3', title: '标题 3', hint: '3', keywords: 'h3 biaoti bt 标题3' },
  { id: 'body', title: '正文', hint: '0', keywords: 'zhengwen zw body p 正文' },
  { id: 'bullet', title: '无序列表', hint: '', keywords: 'wuxu lb ul list 无序' },
  { id: 'ordered', title: '有序列表', hint: '', keywords: 'youxu lb ol number 有序' },
  { id: 'todo', title: '待办', hint: '', keywords: 'daiban db todo 待办' },
  { id: 'codeBlock', title: '代码块', hint: '', keywords: 'daimakuai dmk code 代码块' },
  { id: 'inlineCode', title: '行内代码', hint: '', keywords: 'hangneidaima hn code inline 行内代码' },
  { id: 'quote', title: '引用', hint: '', keywords: 'yinyong yy quote 引用' },
  { id: 'hr', title: '分割线', hint: '', keywords: 'fengexian fgx hr 分割线' },
  { id: 'link', title: '链接', hint: '', keywords: 'lianjie lj link 链接' },
  { id: 'image', title: '图片', hint: '', keywords: 'tupian tp image 图片' },
  { id: 'table', title: '表格', hint: '', keywords: 'biaoge bg table 表格' },
  { id: 'highlight', title: '高亮', hint: '', keywords: 'gaoliang gl highlight 高亮' },
  { id: 'clear', title: '清除格式', hint: '', keywords: 'qingchu qc clear 清除格式' },
]

export function filterSlashCommands(filter: string): SlashCommand[] {
  const query = filter.trim().toLowerCase()
  if (!query) return SLASH_COMMANDS
  const exact: SlashCommand[] = []
  const prefix: SlashCommand[] = []
  const partial: SlashCommand[] = []
  for (const command of SLASH_COMMANDS) {
    if (command.hint && command.hint === query) exact.push(command)
    else if (command.title.toLowerCase().startsWith(query)) prefix.push(command)
    else if (command.title.toLowerCase().includes(query) || command.keywords.includes(query)) partial.push(command)
  }
  return exact.length ? exact : prefix.length ? prefix : partial
}