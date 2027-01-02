import { atom, read, update } from 'claude-code'
import type { EngineInterface, Register } from 'claude-code'

import type { Chat, Doing, Online, Picture, Sent, Web } from '../types'
import { type Chosen, cut, type Draft, edges, step } from './select'

// sildenOS' terminal has the theme's few text colors and no backgrounds: each of
// these becomes the nearest one there (vtseq.h), so they follow the theme.
const YOU = 'magenta'
const CODE = 'cyan'
const CHATS = 'chats'
const DETAILS = 'details'

const chats = atom({ plugin: 'silden-chat', key: 'chats' } as const, [], { shape: 'chats-2' })
const files = atom({ plugin: 'silden-chat', key: 'files' } as const, [], { shape: 'files-1' })
const turns = atom({ plugin: 'silden-chat', key: 'turns' } as const, 0)
// the pinned chats, for all chats on this PC: $.store keeps them
const pins = atom({ plugin: 'silden-chat', key: 'pins' } as const, [], { shape: 'pins-1' })
// the command that opens a chat of another folder, once one was chosen
const elsewhere = atom({ plugin: 'silden-chat', key: 'elsewhere' } as const, '')

// the chats at claude.ai/code, as Claude Code's own ListAgents gives them
const NONE: Web = { state: 'asking', list: [], why: '' }
const web = atom({ plugin: 'silden-chat', key: 'web' } as const, NONE, { shape: 'web-1' })

// what is being worked on: the steps that run right now, and the last one that ended
const IDLE: Doing = { steps: [], last: '', now: 0 }
const doing = atom({ plugin: 'silden-chat', key: 'doing' } as const, IDLE, { shape: 'doing-1' })

// the pictures: those sent with a message, and those that Claude looked at
const sent = atom({ plugin: 'silden-chat', key: 'sent' } as const, [], { shape: 'sent-1' })
const opened = atom({ plugin: 'silden-chat', key: 'opened' } as const, [], { shape: 'opened-1' })
const cell = atom({ plugin: 'engine', key: 'cellPixels' } as const)

// How large a picture is, from the beginning of its file: PNG and JPEG.
export const sizeOf = (bytes: Uint8Array): { width: number; height: number } | undefined => {
  const two = (at: number): number => (bytes[at] ?? 0) * 256 + (bytes[at + 1] ?? 0)
  if (two(0) === 0x8950 && two(2) === 0x4e47) return { width: two(16) * 65536 + two(18), height: two(20) * 65536 + two(22) }
  if (two(0) !== 0xffd8) return undefined
  for (let at = 2; at + 9 < bytes.length && bytes[at] === 0xff; at += 2 + two(at + 2)) {
    const kind = bytes[at + 1] ?? 0
    if (kind >= 0xc0 && kind <= 0xcf && kind !== 0xc4 && kind !== 0xc8 && kind !== 0xcc) return { width: two(at + 7), height: two(at + 5) }
  }
  return undefined
}

// The cells it gets: never larger than it is, at most 72 wide and 18 high, in proportion.
export const fit = (one: Picture, room: { width: number; height: number } | undefined): { columns: number; rows: number } => {
  const { width, height } = room ?? { width: 10, height: 20 }
  const scale = Math.min(1, (72 * width) / one.width, (18 * height) / one.height)
  const cells = (pixels: number, size: number): number => Math.max(1, Math.round((pixels * scale) / size))
  return { columns: cells(one.width, width), rows: cells(one.height, height) }
}

// The same message, whether or not [Image #1] is written in it
const plain = (text: string): string => text.replace(/\[Image #\d+\]/g, '').replace(/\s+/g, ' ').trim()
const kept = (id: string): string => `sent-${id}`
// the terminal draws a picture from a file. /tmp is memory in sildenOS: nothing of it is on the disk, and a restart empties it
const MEMORY = '/tmp/silden-chat'

// A step in words: what Claude wrote about it, otherwise the tool and what it is used on.
const inWords = (call: Record<string, unknown>): string => {
  const said = (key: string): string => (typeof call[key] === 'string' ? (call[key] as string) : '')
  const tool = said('tool')
  const on = said('file_path') || said('pattern') || said('query') || said('url') || said('skill')
  const text = said('description') || (on === '' ? tool.replace(/^mcp__/, '').replace(/__/g, ': ') : `${tool}: ${on}`)
  // eslint-disable-next-line no-control-regex
  return text.replace(/[\u0000-\u001f\u007f-\u009f\s]+/g, ' ').trim().slice(0, 200)
}

const long = (ms: number): string => {
  const s = Math.max(0, Math.floor(ms / 1000))
  return s < 60 ? `${s} s` : `${Math.floor(s / 60)} min ${s % 60} s`
}

// The pinned chats, however old, and the newest 60 saved on this PC, in all folders: when, where, and the lines that name each.
// Where: the folder it is kept under. A chat that was moved with /cd began in another one.
const LIST = `cd -- "$1" || exit 1
shift
{ for p in "$@"; do stat -c '%Y %n' -- */"$p".jsonl 2>/dev/null; done
  stat -c '%Y %n' -- */*.jsonl 2>/dev/null | sort -rn | head -n 60; } | while IFS=' ' read -r t f; do
  printf '@%s %s\\n' "$t" "\${f%.jsonl}"
  c=$(grep -m1 -oE '"cwd":"[^"]*"' -- "$f"); d=\${c#'"cwd":"'}; d=\${d%'"'}
  if [ -n "$c" ] && [ "\${d//[^a-zA-Z0-9]/-}" != "\${f%%/*}" ]; then
    while IFS= read -r o; do d=\${o#'"cwd":"'}; d=\${d%'"'}; [ "\${d//[^a-zA-Z0-9]/-}" = "\${f%%/*}" ] && { c=$o; break; }; done < <(grep -oE '"cwd":"[^"]*"' -- "$f" | sort -u)
  fi
  printf '%s\\n' "$c"
  tail -c 400000 -- "$f" | grep -E '^\\{"type":"(custom-title|ai-title|last-prompt)"' | tail -n 12
done`

const named = (lines: string[]): string => {
  const found: Record<string, string> = {}

  for (const line of lines) {
    try {
      const row = JSON.parse(line) as Record<string, unknown>
      for (const key of ['customTitle', 'aiTitle', 'lastPrompt']) {
        const value = row[key]
        if (typeof value === 'string' && value !== '') found[key] = value
      }
    } catch {
      // a line cut by tail
    }
  }

  const title = found.customTitle ?? found.aiTitle ?? found.lastPrompt ?? 'Chat without a name'
  // eslint-disable-next-line no-control-regex
  return title.replace(/[\u0000-\u001f\u007f-\u009f\s]+/g, ' ').trim().slice(0, 120)
}

const pinned = async ($: EngineInterface): Promise<string[]> => {
  const kept = await $.store.get('pins')
  return Array.isArray(kept) ? kept.filter((one): one is string => typeof one === 'string' && /^[\w-]+$/.test(one)) : []
}

const pin = async ($: EngineInterface, id: string): Promise<void> => {
  const old = await pinned($)
  const now = old.includes(id) ? old.filter(one => one !== id) : [...old, id]
  await $.store.set('pins', now)
  await update($, pins, () => now)
}

const look = async ($: EngineInterface): Promise<void> => {
  const { transcriptPath } = await $.session.info()
  if (transcriptPath === '') return

  const all = transcriptPath.split('/').slice(0, -2).join('/')
  const first = await pinned($)
  await update($, pins, () => first)
  const ran = await $.process.run(['bash', '-c', LIST, 'chats', all, ...first])
  const list: Chat[] = []
  for (const part of ran.stdout.split(/^@/m).slice(1)) {
    const [head = '', ...lines] = part.split('\n')
    const [, at = '0', id = ''] = /^(\d+) .*\/([^/]+)$/.exec(head) ?? []
    const folder = /^"cwd":"(.*)"$/.exec(lines[0] ?? '')?.[1]
    // without a folder nothing was ever said in it
    if (id !== '' && folder !== undefined && !list.some(one => one.id === id)) list.push({ id, title: named(lines), at: Number(at) * 1000, folder })
  }
  await update($, chats, () => list)
}

const ask = async ($: EngineInterface): Promise<void> => {
  await update($, web, old => ({ ...old, state: 'asking' as const, why: '' }))
  try {
    const list: Online[] = []
    let cursor: string | undefined
    for (let page = 0; page < 5; page += 1) {
      const ran = await $.tool.call({ tool: 'ListAgents', ...(cursor === undefined ? {} : { cursor }) })
      if (ran.deny !== undefined) throw new Error(ran.deny)
      if (ran.isError === true || typeof ran.result !== 'object') throw new Error(ran.text ?? 'no list came back')
      const { listing, sections = [] } = ran.result
      const rows = sections.flatMap(one => one.rows)
      for (const line of listing.split('\n')) {
        const [, name = '', ref = '', kind = '', status = ''] = /^\s+(.+?) \[(\w+)\]\s+·\s+(cloud|Remote Control)\s+·\s+(.+?)\s*$/.exec(line) ?? []
        if (name === '' || list.some(one => one.ref === ref)) continue
        list.push({ name, ref, kind, status, id: rows.find(one => one.ref === ref)?.id ?? '' })
      }
      const next = /cursor\W+([\w.=+/-]{4,})/i.exec(listing.trimEnd().split('\n').at(-1) ?? '')?.[1]
      if (next === undefined || next === cursor) break
      cursor = next
    }
    await update($, web, () => ({ state: 'there' as const, list, why: '' }))
  } catch (error) {
    const why = error instanceof Error ? error.message : String(error)
    await update($, web, old => ({ ...old, state: 'failed' as const, why: why.slice(0, 200) }))
  }
}

const toggle = async ($: EngineInterface, id: string, title: string): Promise<string> => {
  const pane = (await $.ui.panes()).find(one => one.id === id)

  if (pane?.isShown === true) {
    await $.ui.close({ id })
    return `${title} closed.`
  }
  // The engine has one place beside the chat: the other one makes room.
  for (const other of [CHATS, DETAILS]) if (other !== id) await $.ui.close({ id: other })
  const opened = await $.ui.open({ id, title, focus: true, columns: id === CHATS ? 44 : 40 })
  if (id === CHATS) {
    await update($, elsewhere, () => '')
    void ask($)
    await look($)
  }
  return opened.isPlaced ? `${title} opened.` : `${title}: ${opened.reason}`
}

const go = async ($: EngineInterface, to: { id: string } | { messages: [] }): Promise<void> => {
  try {
    const went = await $.session.load(to)
    if (went.skip !== undefined) $.ui.toast(`Not changed: ${went.skip}`)
  } catch (error) {
    $.ui.toast(`Not now: ${error instanceof Error ? error.message : String(error)}`)
  }
}

const ago = (ms: number): string => {
  const m = Math.max(0, Math.round(ms / 60000))
  return m < 1 ? 'now' : m < 60 ? `${m} min` : m < 1440 ? `${Math.round(m / 60)} h` : `${Math.round(m / 1440)} d`
}

// "- " at the beginning of a line becomes a bullet, a new line after one with text gets the next bullet, and after an empty one the list ends.
const bullets = <B extends { text: string; cursor: number }>(e: { inputText: string; start: number; end: number }, box: B): B => {
  if (e.start !== e.end || (e.inputText !== ' ' && e.inputText !== '- ' && e.inputText !== '\n')) return box
  const before = box.text.slice(0, box.cursor)
  const after = box.text.slice(box.cursor)
  const put = (text: string): B => ({ ...box, text: text + after, cursor: text.length })
  if (e.inputText !== '\n') return /(^|\n)[ \t]*- $/.test(before) ? put(`${before.slice(0, -2)}• `) : box
  const [, lead = '', text] = /(?:^|\n)([ \t]*)• ([^\n]*)\n$/.exec(before) ?? []
  if (text === undefined) return box
  return text.trim() === '' ? put(before.slice(0, before.length - 1 - text.length - 2 - lead.length)) : put(`${before}${lead}• `)
}

// sildenOS shows in its top bar that Claude is at work. Elsewhere there is no such file, and nothing happens.
const SIGN = '[ -e /proc/sildenos/active ] && printf %s "$1" > /proc/sildenos/active'
const sign = async ($: EngineInterface, what: 'local' | 'remote' | 'off'): Promise<void> => {
  try {
    await $.process.run(['bash', '-c', SIGN, 'active', what])
  } catch {
    // it is only a sign
  }
}

// ---- choosing text: Shift with the arrows, Home and End, with Ctrl word by word, and Ctrl+A for all of it. What is typed or pasted next takes its place, Backspace and Delete take it away, an arrow key lets go again.
// A key waits 50 ms for its answer and then does what it always did. So what stands in the box is remembered here, nothing is asked first, and painting comes afterwards
let draft: Draft = { text: '', cursor: 0 }
let chosen: Chosen | undefined
const colors = () => {
  const all = { start: 0, end: draft.text.length, color: YOU }
  if (chosen === undefined) return [all]
  const [start, end] = edges(chosen)
  return [all, { start, end, color: 'black', backgroundColor: YOU }]
}
const paint = ($: EngineInterface): void => {
  void $.prompt.paint({ text: draft.text, decorations: colors() }).catch(() => undefined)
}
// the cursor goes along, by writing the same text again; not where a picture or a pasted text has its place in it
const choose = ($: EngineInterface, anchor: number, head: number): void => {
  chosen = anchor === head ? undefined : { anchor, head }
  if (/\[[^\]\n]*#\d+[^\]\n]*\]/.test(draft.text)) return paint($)
  draft = { text: draft.text, cursor: head }
  void $.prompt.fill({ text: draft.text, cursor: head, decorations: colors() }).catch(() => undefined)
}

export const register: Register = on => {
  on('session.start', async ($, e, next) => {
    begun = await $.clock.now().catch(() => undefined)
    await $.command.register({ name: 'chats', description: 'Show or hide your chats: claude.ai/code and this PC (Ctrl+X, S)', immediate: true })
    await $.command.register({ name: 'details', description: 'Show or hide model, context, limits and changed files (Ctrl+X, D)', immediate: true })
    // a chat that is opened again still has its pictures, until the PC restarts
    const old = await $.store.get(kept(await $.session.id()))
    if (Array.isArray(old)) {
      const there: Sent[] = []
      for (const one of old as Sent[]) {
        const pictures: Picture[] = []
        for (const picture of one.pictures) if (await $.fs.exists(picture.file).catch(() => false)) pictures.push(picture)
        if (pictures.length > 0) there.push({ ...one, pictures })
      }
      await update($, sent, now => (now.length > 0 ? now : there))
    }
    return next(e)
  })

  on('command.run', { command: 'chats' }, async $ => ({ text: await toggle($, CHATS, 'Chats'), isTextDisplayOnly: true }))
  on('command.run', { command: 'details' }, async $ => ({ text: await toggle($, DETAILS, 'Details'), isTextDisplayOnly: true }))

  // ---- the chat of /btw comes back by itself when a conversation is opened again: not here. Held back only while the program starts, and until the person has done something
  let begun: number | undefined
  let awake = false
  on('command.run', { command: 'btw' }, async ($, e, next) => {
    awake = true
    return next(e)
  })
  on('ui.open', async ($, e, next) => {
    if (awake || !e.id.startsWith('btw')) return next(e)
    const now = await $.clock.now()
    begun ??= now
    if (now - begun > 10000) return next(e)
    return { value: { isPlaced: false, reason: 'the chat of /btw waits until it is asked for' } }
  })

  // where the message came from, for the sign in the top bar
  let from: 'local' | 'remote' = 'local'

  // ---- pictures in the chat
  on('prompt.submit', async ($, e, next) => {
    awake = true
    if (e.origin.kind === 'composer') from = 'local'
    if (e.origin.kind === 'bridge' || e.origin.kind === 'sdk') from = 'remote'
    const images = (e.attachments ?? []).filter(one => one.type === 'image' && one.id !== undefined)
    if (images.length === 0) return next(e)
    try {
      const pictures: Picture[] = []
      const id = await $.session.id()
      const at = await $.clock.now()
      for (const [n, image] of images.entries()) {
        let base64 = ''
        let kind = ''
        for (let offset: number | undefined = 0; offset !== undefined;) {
          const part = await $.prompt.media({ id: image.id ?? '', offset })
          if (part.base64 === undefined) break
          base64 += part.base64
          kind = part.mediaType
          offset = part.next
        }
        const size = base64 === '' ? undefined : sizeOf(Uint8Array.fromBase64(base64.slice(0, 262144)))
        if (size === undefined) continue
        const file = `${MEMORY}/${id}/${at}-${n + 1}.${kind === 'image/jpeg' ? 'jpg' : 'png'}`
        await $.fs.write(file, { base64 })
        pictures.push({ file, ...size })
      }
      if (pictures.length > 0) {
        const before = await read($, sent)
        const list = await update($, sent, old => [...old, { text: e.text, pictures }].slice(-50))
        for (const gone of before.slice(0, Math.max(0, before.length + 1 - 50))) for (const one of gone.pictures) await $.fs.remove(one.file).catch(() => undefined)
        await $.store.set(kept(id), list)
      }
    } catch (error) {
      // the message goes out in any case
      void $.ui.toast(`The picture is not shown in the chat: ${error instanceof Error ? error.message : String(error)}`.slice(0, 160))
    }
    return next(e)
  })

  on('tool.call', { tool: 'Read' }, async ($, e, next) => {
    const ran = await next(e)
    const result = (ran as { result?: { type?: string; file?: { dimensions?: { originalWidth?: number; originalHeight?: number } } } }).result
    const size = result?.type === 'image' ? result.file?.dimensions : undefined
    if (size?.originalWidth && size.originalHeight && e.file_path.startsWith('/')) {
      const one: Picture = { file: e.file_path, width: size.originalWidth, height: size.originalHeight }
      await update($, opened, old => [...old.filter(other => other.file !== one.file), one].slice(-50))
    }
    return ran
  })

  on('ui.render', { component: 'ToolUse' }, async ($, e, next) => {
    if (e.surface !== 'terminal' || e.props.tool !== 'Read' || e.props.isRunning || e.props.isErrored) return next(e)
    const path = (e.props.input as { file_path?: string } | undefined)?.file_path
    const one = (await read($, opened)).find(other => other.file === path)
    if (one === undefined) return next(e)
    const { Box, Image } = $.ui.resolve(e)
    return (
      <Box flexDirection="column">
        {await next(e)}
        <Image source={{ file: one.file, format: 'png' }} {...fit(one, await read($, cell))} alt={`[${one.file}]`} />
      </Box>
    )
  })

  on('ui.key', { component: ['Prompt', 'Pane'], key: ['ctrl+x s', 'ctrl+x d'] }, ($, e) => {
    const isChats = e.key === 'ctrl+x s'
    void toggle($, isChats ? CHATS : DETAILS, isChats ? 'Chats' : 'Details').catch(error => $.ui.toast(String(error)))
    return {}
  })

  on('tool.call', { tool: ['Edit', 'Write'] }, async ($, e, next) => {
    const ran = await next(e)
    const path = e.file_path
    if (!('deny' in ran)) await update($, files, list => [path, ...list.filter(one => one !== path)].slice(0, 50))
    return ran
  })

  // ---- what is being worked on, between the chat and the message box
  let count = 0
  let clock: { cancel: () => void } | undefined
  on('tool.call', async ($, e, next) => {
    // the list of chats is asked for by the sidebar, not by Claude
    if (e.tool === 'ListAgents') return next(e)
    count += 1
    const id = `${count}`
    const text = inWords(e as unknown as Record<string, unknown>)
    const at = await $.clock.now()
    await update($, doing, old => ({ ...old, now: at, steps: [...old.steps, { id, text, at }] }))
    clock ??= $.clock.every(1000, async () => {
      const now = await $.clock.now()
      await update($, doing, old => ({ ...old, now }))
    })
    try {
      return await next(e)
    } finally {
      const { steps } = await update($, doing, old => ({ ...old, last: text, steps: old.steps.filter(one => one.id !== id) }))
      if (steps.length === 0) {
        clock?.cancel()
        clock = undefined
      }
    }
  })

  on('ui.render', { component: 'AbovePrompt' }, async ($, e, next) => {
    if (e.surface !== 'terminal' || e.props.hasSurvey || !e.props.isWorking) return next(e)
    const { steps, last, now } = await read($, doing)
    const { Box, Text } = $.ui.resolve(e)
    const shown = steps.slice(-3)

    return (
      <Box flexDirection="column">
        {shown.map(one => (
          <Text key={one.id} wrap="truncate-end"><Text color={CODE}>{'NOW  '}</Text>{one.text}<Text dimColor>{`  ${long(now - one.at)}`}</Text></Text>
        ))}
        {steps.length > shown.length && <Text dimColor>{`     and ${steps.length - shown.length} more`}</Text>}
        {steps.length === 0 && <Text wrap="truncate-end"><Text color={CODE}>{'NOW  '}</Text>{'Thinking or writing'}{last !== '' && <Text dimColor>{`  after: ${last}`}</Text>}</Text>}
      </Box>
    )
  })

  on('turn.complete', async ($, e, next) => {
    if (e.agentId === undefined) {
      await update($, turns, n => n + 1)
      // a step that was broken off is not being worked on any more
      await update($, doing, () => IDLE)
      clock?.cancel()
      clock = undefined
      again?.cancel()
      again = undefined
      void sign($, 'off')
    }
    return next(e)
  })

  // ---- the sign in the top bar: from here, or from claude.ai/code. sildenOS forgets it after a minute, so it is said again
  let again: { cancel: () => void } | undefined
  on('turn.start', async ($, e, next) => {
    if (e.agentId === undefined) {
      again?.cancel()
      again = $.clock.every(20000, () => sign($, from))
      void sign($, from)
    }
    return next(e)
  })
  on('session.end', async ($, e, next) => {
    again?.cancel()
    await sign($, 'off')
    return next(e)
  })

  // ---- who says what
  // the prompt box: what you type looks as it will once it is sent
  on('ui.key', { component: 'Prompt', key: 'a', ctrl: true }, ($, e, next) => {
    if (e.meta || e.shift || draft.text === '') return next(e)
    choose($, 0, draft.text.length)
    return {}
  })

  on('ui.key', { component: 'Prompt', key: ['left', 'right', 'up', 'down', 'home', 'end'], shift: true }, ($, e, next) => {
    if (e.meta || draft.text === '') return next(e)
    const head = chosen?.head ?? draft.cursor
    choose($, chosen?.anchor ?? draft.cursor, step(draft.text, head, e.key, e.ctrl === true))
    return {}
  })

  // the box itself deletes, and prompt.edit says what: but at its very beginning or end there would be nothing to delete for it
  on('ui.key', { component: 'Prompt', key: ['backspace', 'delete'] }, ($, e, next) => {
    if (chosen === undefined || (e.key === 'backspace' ? draft.cursor > 0 : draft.cursor < draft.text.length)) return next(e)
    draft = cut(draft.text, chosen)
    chosen = undefined
    void $.prompt.fill({ ...draft, decorations: colors() }).catch(() => undefined)
    return {}
  })

  on('prompt.edit', async (_, e, next) => {
    const was = e.text === draft.text ? chosen : undefined
    chosen = undefined
    const isMove = e.start === e.end && e.inputText === ''
    if (was !== undefined && !isMove) {
      draft = cut(e.text, was, e.inputText)
      return { ...draft, decorations: colors() }
    }
    if (was !== undefined && !e.key?.ctrl && !e.key?.meta && (e.key?.key === 'left' || e.key?.key === 'right')) {
      draft = { text: e.text, cursor: edges(was)[e.key.key === 'left' ? 0 : 1] }
      return { ...draft, decorations: colors() }
    }
    const box = bullets(e, await next(e))
    draft = { text: box.text, cursor: box.cursor }
    return { ...box, decorations: [...colors(), ...(box.decorations ?? [])] }
  })

  // and what comes there in another way: an earlier message, or one that is filled in
  on('prompt.change', async ($, e, next) => {
    const done = await next(e)
    if (e.text !== draft.text) chosen = undefined
    draft = { text: e.text, cursor: e.cursor }
    if (e.text !== '') paint($)
    return done
  })

  on('ui.render', { component: 'UserMessage' }, async ($, e, next) => {
    const { kind } = e.props.origin
    if (e.surface !== 'terminal' || (kind !== 'composer' && kind !== 'bridge') || e.props.text.startsWith('<')) return next(e)
    const { Box, Image, Text } = $.ui.resolve(e)
    const list = await read($, sent)
    const mine = list.findLast(one => one.text === e.props.text) ?? list.findLast(one => plain(one.text) === plain(e.props.text))
    const room = mine === undefined ? undefined : await read($, cell)

    return (
      <Box flexDirection="column" marginTop={1}>
        <Text color={YOU} inverse>{' YOU '}</Text>
        <Text color={YOU}>{e.props.text}</Text>
        {(mine?.pictures ?? []).map(one => <Image key={one.file} source={{ file: one.file, format: 'png' }} {...fit(one, room)} alt={`[picture: ${one.file}]`} />)}
      </Box>
    )
  })

  on('ui.render', { component: 'AssistantMessage' }, async ($, e, next) => {
    const drawn = await next(e)
    if (e.surface !== 'terminal' || !e.props.isFirstOfReply) return drawn
    const { Box, Text } = $.ui.resolve(e)

    return (
      <Box flexDirection="column" marginTop={1}>
        <Text inverse>{' CLAUDE '}</Text>
        {drawn}
      </Box>
    )
  })

  // No frame at the sides, so that copied lines are only the code.
  on('ui.render', { component: 'CodeBlock' }, async ($, e, next) => {
    if (!e.props.isClosed || e.props.language === 'diff') return next(e)
    const { Box, Text } = $.ui.resolve(e)
    const name = e.props.language || 'text'

    return (
      <Box flexDirection="column">
        <Text dimColor>{`── ${name} ${'─'.repeat(Math.max(2, 36 - name.length))}`}</Text>
        <Text color={CODE}>{e.props.source.replace(/\n$/, '')}</Text>
        <Text dimColor>{'─'.repeat(40)}</Text>
      </Box>
    )
  })

  // ---- the sidebars
  on('ui.render', { component: 'Pane', requestId: CHATS }, async ($, e) => {
    const { Box, Button, Text } = $.ui.resolve(e)
    const list = await read($, chats)
    const command = await read($, elsewhere)
    const online = await read($, web)
    const here = await $.session.id()
    const top = await read($, pins)
    const root = await $.session.root()
    const now = await $.clock.now()
    const room = Math.max(10, e.props.bodyColumns - 14)
    const folders = [root, ...new Set(list.map(one => one.folder).filter(one => one !== root))]
    let n = 0
    const row = (chat: Chat) => {
      const title = chat.title.length > room ? `${chat.title.slice(0, room - 1)}…` : chat.title
      if (chat.id === here) return <Text color={YOU}>{`> ${title}`}</Text>
      n += 1
      return (
        <Button key={chat.id} plain {...(n < 10 ? { hotkey: String(n) } : {})} label={`${title}  ${ago(now - chat.at)}`}
          onPress={() => chat.folder === root ? go($, { id: chat.id }) : update($, elsewhere, () => `cd '${chat.folder.replace(/'/g, "'\\''")}'\nclaude --resume ${chat.id}`)} />
      )
    }
    const above = top.map(id => list.find(one => one.id === id)).filter(one => one !== undefined)

    return (
      <Box flexDirection="column">
        <Text bold>CHATS</Text>
        <Text dimColor>Tab and Enter, or 1 to 9. Esc: back</Text>
        <Button key="new" plain hotkey="n" label="New chat" onPress={() => go($, { messages: [] })} />
        <Button key="pin" plain hotkey="p" label={top.includes(here) ? 'Unpin this chat' : 'Pin this chat'} onPress={() => pin($, here)} />
        {above.length > 0 && (
          <Box flexDirection="column" marginTop={1}>
            <Text color={CODE}>Pinned</Text>
            {above.map(row)}
          </Box>
        )}
        <Box flexDirection="column" marginTop={1}>
          <Text color={CODE}>claude.ai/code</Text>
          {online.state === 'asking' && <Text dimColor>Asking ...</Text>}
          {online.state === 'failed' && <Text color="red">{`Not reached: ${online.why}`}</Text>}
          {online.state === 'there' && online.list.length === 0 && <Text dimColor>None listed</Text>}
          {[...online.list].sort((a, b) => Number(a.status === 'offline') - Number(b.status === 'offline') || Number(a.kind !== 'cloud') - Number(b.kind !== 'cloud')).map(one => {
            const title = one.name.length > room ? `${one.name.slice(0, room - 1)}…` : one.name
            const label = `${title}  ${one.kind === 'cloud' ? '' : 'PC, '}${one.status}`
            if (one.status === 'offline') return <Text dimColor>{label}</Text>
            n += 1
            return (
              <Button key={`web-${one.ref}`} plain {...(n < 10 ? { hotkey: String(n) } : {})} label={label} onPress={async () => {
                const id = /^(?:session|cse)_(\w+)$/.exec(one.id)?.[1]
                await update($, elsewhere, () => id === undefined ? '' : `https://claude.ai/code/session_${id}`)
                const { isFilled } = await $.prompt.fill({ text: `Send to my chat "${one.name}" [${one.ref}]: ` })
                $.ui.toast(isFilled ? 'Write your message after the colon, then Enter' : 'The prompt is busy, try again')
              }} />
            )
          })}
        </Box>
        {folders.map(folder => (
          <Box flexDirection="column" marginTop={1}>
            <Text color={CODE} wrap="truncate-start">{folder === root ? `${folder} (here)` : folder}</Text>
            {list.filter(one => one.folder === folder && !top.includes(one.id)).map(row)}
          </Box>
        ))}
        {command !== '' && (
          <Box flexDirection="column" marginTop={1}>
            <Text dimColor>{command.startsWith('https:') ? 'To read it, open in Firefox:' : 'In another folder. Type in a terminal:'}</Text>
            <Text color={CODE}>{command}</Text>
          </Box>
        )}
      </Box>
    )
  })

  on('ui.render', { component: 'Pane', requestId: DETAILS }, async ($, e) => {
    const { Box, Text } = $.ui.resolve(e)
    await read($, turns)
    const changed = await read($, files)
    const { context, rateLimits } = await $.session.usage()
    const model = await $.session.model()
    const root = await $.session.root()
    const names: Record<string, string> = { five_hour: '5 hours', seven_day: '7 days' }

    return (
      <Box flexDirection="column">
        <Text bold>DETAILS</Text>
        <Text><Text dimColor>{'model    '}</Text>{model}</Text>
        <Text><Text dimColor>{'folder   '}</Text>{root}</Text>
        <Text><Text dimColor>{'context  '}</Text>{context.percent === undefined ? 'not known yet' : `${context.percent}% used`}</Text>
        {rateLimits.map(one => (
          <Text><Text dimColor>{(names[one.kind] ?? one.kind).padEnd(9)}</Text>{`${one.percentUsed}% used`}</Text>
        ))}
        <Text> </Text>
        <Text bold>CHANGED FILES</Text>
        {changed.length === 0 && <Text dimColor>None with Edit or Write yet</Text>}
        {changed.map(path => <Text color={CODE} wrap="truncate-start">{path}</Text>)}
      </Box>
    )
  })
}
