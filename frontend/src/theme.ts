import type { CSSProperties } from 'react'

export type NoteColorName = 'yellow' | 'mint' | 'blue' | 'pink'

/** Human-facing note color order matching the Qt color picker. */
export const NOTE_COLOR_NAMES: NoteColorName[] = ['yellow', 'mint', 'blue', 'pink']

export type NotePalette = {
  paper: string
  topBar: string
  ink: string
  secondary: string
  muted: string
  separator: string
  link: string
  selection: string
  selectionText: string
}

/** Preset palettes mirrored from src/ui/Theme.cpp. */
export const NOTE_PALETTES: Record<NoteColorName, NotePalette> = {
  yellow: {
    paper: '#fff3c4',
    topBar: '#f8ecbe',
    ink: '#2b2b2b',
    secondary: '#6b6759',
    muted: '#a0997f',
    separator: 'rgba(0, 0, 0, 0.086)',
    link: '#2f6feb',
    selection: '#cfc59f',
    selectionText: '#000000',
  },
  mint: {
    paper: '#d8f6e5',
    topBar: '#d2efde',
    ink: '#2b2b2b',
    secondary: '#5f6863',
    muted: '#8a9b91',
    separator: 'rgba(0, 0, 0, 0.086)',
    link: '#2f6feb',
    selection: '#afc8ba',
    selectionText: '#000000',
  },
  blue: {
    paper: '#dde8ff',
    topBar: '#d7e1f8',
    ink: '#2b2b2b',
    secondary: '#60646b',
    muted: '#8d93a0',
    separator: 'rgba(0, 0, 0, 0.086)',
    link: '#2f6feb',
    selection: '#b3bccf',
    selectionText: '#000000',
  },
  pink: {
    paper: '#ffd8e4',
    topBar: '#f8d2dd',
    ink: '#2b2b2b',
    secondary: '#6b5f63',
    muted: '#a08a91',
    separator: 'rgba(0, 0, 0, 0.086)',
    link: '#2f6feb',
    selection: '#ceafb9',
    selectionText: '#000000',
  },
}

/** Highlight choices from Theme::highlightColors(). */
export const HIGHLIGHT_COLORS = [
  { label: '黄色高亮', value: '#FFE58A' },
  { label: '绿色高亮', value: '#B8F0C8' },
  { label: '蓝色高亮', value: '#B7D4FF' },
  { label: '粉色高亮', value: '#FFC2D8' },
  { label: '清除高亮', value: 'transparent' },
] as const

export const TEXT_PRIMARY = '#2B2B2B'
export const TEXT_SECONDARY = '#5A5A5A'
export const LINK_COLOR = '#2F6FEB'
export const SHADOW_COLOR = 'rgba(0, 0, 0, 0.165)'

export const NOTE_DEFAULT_WIDTH = 520
export const NOTE_DEFAULT_HEIGHT = 620
export const NOTE_MIN_WIDTH = 440
export const NOTE_MIN_HEIGHT = 380
export const SHADOW_MARGIN = 14
export const CORNER_RADIUS = 16
export const TOP_BAR_HEIGHT = 60
export const TOOLBAR_HEIGHT = 50
export const NOTE_OPACITY_MIN = 0.35
export const NOTE_FONT_POINT_SIZE_MIN = 10
export const NOTE_FONT_POINT_SIZE_MAX = 22

type RGB = [number, number, number]

const CUSTOM_COLOR = /^#[0-9a-f]{6}$/i

function hexToRgb(hex: string): RGB {
  const value = Number.parseInt(hex.slice(1), 16)
  return [(value >> 16) & 255, (value >> 8) & 255, value & 255]
}

function rgbToHex([r, g, b]: RGB): string {
  return `#${((1 << 24) | (r << 16) | (g << 8) | b).toString(16).slice(1)}`
}

function relativeLuminance([r, g, b]: RGB): number {
  const linear = (channel: number) => {
    const value = channel / 255
    return value <= 0.04045 ? value / 12.92 : ((value + 0.055) / 1.055) ** 2.4
  }
  return 0.2126 * linear(r) + 0.7152 * linear(g) + 0.0722 * linear(b)
}

function contrastRatio(left: RGB, right: RGB): number {
  const leftLuminance = relativeLuminance(left)
  const rightLuminance = relativeLuminance(right)
  return (Math.max(leftLuminance, rightLuminance) + 0.05)
    / (Math.min(leftLuminance, rightLuminance) + 0.05)
}

function mix(from: RGB, to: RGB, factor: number): RGB {
  const amount = Math.min(1, Math.max(0, factor))
  return from.map((channel, index) =>
    Math.round(channel + (to[index] - channel) * amount)) as RGB
}

function scaleValue([r, g, b]: RGB, multiplier: number): RGB {
  const maximum = Math.max(r, g, b)
  const minimum = Math.min(r, g, b)
  const delta = maximum - minimum
  if (delta === 0) {
    const value = Math.round(Math.min(255, maximum * multiplier))
    return [value, value, value]
  }
  const saturation = delta / maximum
  let hue = 0
  if (maximum === r) hue = ((g - b) / delta) % 6
  else if (maximum === g) hue = (b - r) / delta + 2
  else hue = (r - g) / delta + 4
  hue *= 60
  if (hue < 0) hue += 360

  const value = Math.min(1, (maximum / 255) * multiplier)
  const chroma = value * saturation
  const intermediate = chroma * (1 - Math.abs(((hue / 60) % 2) - 1))
  const offset = value - chroma
  let rgb: RGB
  if (hue < 60) rgb = [chroma, intermediate, 0]
  else if (hue < 120) rgb = [intermediate, chroma, 0]
  else if (hue < 180) rgb = [0, chroma, intermediate]
  else if (hue < 240) rgb = [0, intermediate, chroma]
  else if (hue < 300) rgb = [intermediate, 0, chroma]
  else rgb = [chroma, 0, intermediate]
  return rgb.map(channel => Math.round((channel + offset) * 255)) as RGB
}

function selectionForPaper(paper: RGB): RGB {
  const luminance = relativeLuminance(paper)
  const toward: RGB = (luminance + 0.05) / 0.05 >= 1.05 / (luminance + 0.05)
    ? [0, 0, 0]
    : [255, 255, 255]
  const blended = (factor: number): RGB =>
    paper.map((channel, index) => channel + (toward[index] - channel) * factor) as RGB
  let low = 0
  let high = 1
  for (let iteration = 0; iteration < 24; iteration += 1) {
    const middle = (low + high) / 2
    if (contrastRatio(blended(middle), paper) >= 1.55) high = middle
    else low = middle
  }
  return blended(high).map(Math.round) as RGB
}

export function isDarkPaper(hex: string): boolean {
  return relativeLuminance(hexToRgb(hex)) < 0.18
}

function paletteForPaper(paper: RGB): NotePalette {
  const darkPaper = relativeLuminance(paper) < 0.18
  const ink: RGB = darkPaper ? [244, 244, 244] : [43, 43, 43]
  const selection = selectionForPaper(paper)
  const darkText: RGB = [0, 0, 0]
  const lightText: RGB = [255, 255, 255]
  return {
    paper: rgbToHex(paper),
    topBar: rgbToHex(scaleValue(paper, darkPaper ? 1.15 : 100 / 103)),
    ink: rgbToHex(ink),
    secondary: rgbToHex(mix(ink, paper, 0.30)),
    muted: rgbToHex(mix(ink, paper, 0.55)),
    separator: darkPaper ? 'rgba(255, 255, 255, 0.118)' : 'rgba(0, 0, 0, 0.086)',
    link: darkPaper ? '#8ab4ff' : '#2f6feb',
    selection: rgbToHex(selection),
    selectionText: contrastRatio(darkText, selection) >= contrastRatio(lightText, selection)
      ? '#000000'
      : '#ffffff',
  }
}

/** Returns the Qt-equivalent palette for a preset index and optional #RRGGBB override. */
export function notePalette(color: number, customColor = ''): NotePalette {
  if (CUSTOM_COLOR.test(customColor)) return paletteForPaper(hexToRgb(customColor))
  return NOTE_PALETTES[NOTE_COLOR_NAMES[color] ?? 'yellow']
}

/** Maps a palette onto the shared CSS custom properties used by page styles. */
export function paletteStyle(palette: NotePalette): CSSProperties {
  return {
    '--paper': palette.paper,
    '--topbar': palette.topBar,
    '--ink': palette.ink,
    '--secondary': palette.secondary,
    '--muted': palette.muted,
    '--separator': palette.separator,
    '--link': palette.link,
    '--selection': palette.selection,
    '--selection-text': palette.selectionText,
  } as CSSProperties
}
