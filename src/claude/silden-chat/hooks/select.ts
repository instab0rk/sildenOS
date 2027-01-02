// Text that is chosen in the prompt box: from where it began (anchor) to where the cursor went (head). Only sums, so that a test can do without a box
export type Chosen = { anchor: number; head: number }
export type Draft = { text: string; cursor: number }

const isSpace = (c: string | undefined) => c === undefined || /\s/.test(c)
// one character back or on; one that takes two places is not cut in half
const back = (text: string, at: number) => Math.max(0, at - (at > 1 && /[\uDC00-\uDFFF]/.test(text[at - 1] ?? '') ? 2 : 1))
const on = (text: string, at: number) => Math.min(text.length, at + (/[\uD800-\uDBFF]/.test(text[at] ?? '') ? 2 : 1))

const lineOf = (text: string, at: number) => (at === 0 ? 0 : text.lastIndexOf('\n', at - 1) + 1)

export const step = (text: string, at: number, key: string, isWord: boolean): number => {
  const begin = lineOf(text, at)
  const nl = text.indexOf('\n', at)
  const end = nl < 0 ? text.length : nl
  if (key === 'home') return isWord ? 0 : at === 0 ? 0 : begin
  if (key === 'end') return isWord ? text.length : end
  if (key === 'left') {
    if (!isWord) return back(text, at)
    while (at > 0 && isSpace(text[at - 1])) at--
    while (at > 0 && !isSpace(text[at - 1])) at--
    return at
  }
  if (key === 'right') {
    if (!isWord) return on(text, at)
    while (at < text.length && isSpace(text[at])) at++
    while (at < text.length && !isSpace(text[at])) at++
    return at
  }
  if (key === 'up') {
    if (at === 0 || begin === 0) return 0
    const above = lineOf(text, begin - 1)
    return Math.min(above + at - begin, begin - 1)
  }
  if (end === text.length) return text.length
  const next = text.indexOf('\n', end + 1)
  return Math.min(end + 1 + at - begin, next < 0 ? text.length : next)
}

export const edges = (c: Chosen): [number, number] => [Math.min(c.anchor, c.head), Math.max(c.anchor, c.head)]

// what is left when it is deleted, or when something takes its place
export const cut = (text: string, c: Chosen, put = ''): Draft => {
  const [from, to] = edges(c)
  return { text: text.slice(0, from) + put + text.slice(to), cursor: from + put.length }
}
