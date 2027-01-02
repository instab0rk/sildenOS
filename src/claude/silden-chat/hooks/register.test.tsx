import { expect, test } from 'claude-code/testing'

import { fit, sizeOf } from './register'
import { cut, step } from './select'

const pane = (id: string) => ({
  plugin: 'silden-chat', component: 'Pane', requestId: id, surface: 'terminal',
  props: { title: id, isFocused: true, bodyColumns: 44, placement: 'dock', scroll: { offset: 0, bodyRows: 30 }, view: {} },
}) as const

test('your messages and the replies get their names', async ($, on) => {
  on('ui.render', ($, e) => { const { Text } = $.ui.resolve(e); return <Text>engine</Text> })
  const you = await $.ui.mount({ plugin: 'silden-chat', component: 'UserMessage', requestId: 'u', surface: 'terminal', props: { text: 'hello', origin: { kind: 'composer' }, isExpanded: false } })
  expect(await you.find({ type: 'Text', text: /YOU/ })).toBeDefined()
  expect(await you.find({ type: 'Text', text: /hello/ })).toBeDefined()
  await you.unmount()
  const reply = await $.ui.mount({ plugin: 'silden-chat', component: 'AssistantMessage', requestId: 'a', surface: 'terminal', props: { text: 'hi', isFirstOfReply: true } })
  expect(await reply.find({ type: 'Text', text: /CLAUDE/ })).toBeDefined()
  expect(await reply.find({ type: 'Text', text: /engine/ })).toBeDefined()
  await reply.unmount()
  const later = await $.ui.mount({ plugin: 'silden-chat', component: 'AssistantMessage', requestId: 'b', surface: 'terminal', props: { text: 'hi', isFirstOfReply: false } })
  expect(await later.find({ type: 'Text', text: /CLAUDE/ })).toBeUndefined()
  await later.unmount()
})

test('code keeps its text as it is', async $ => {
  const code = await $.ui.mount({ plugin: 'silden-chat', component: 'CodeBlock', requestId: 'c', surface: 'terminal', props: { language: 'bash', source: 'cd /home\n  ls -l\n', isClosed: true } })
  expect((await code.find({ type: 'Text', text: /cd/ }))?.text).toBe('cd /home\n  ls -l')
  await code.unmount()
})

test('/chats lists the saved chats and loads the chosen one; again, it closes', async ($, on) => {
  let shown = false, closed = 0, loaded = '', said = ''
  on('ui.panes', () => ({ value: shown ? [{ id: 'chats', title: 'Chats', isShown: true, isFocused: true, isPlaced: true }] : [] }))
  on('ui.open', () => { shown = true; return { value: { isPlaced: true } } })
  on('ui.close', (_, e) => { if (e.id === 'chats') { shown = false; closed += 1 } return { value: undefined } })
  on('session.info', () => ({ value: { transcriptPath: '/p/-home/one.jsonl' } }) as never)
  on('session.id', () => ({ value: 'one' }))
  on('clock.now', () => ({ value: 120000 }))
  on('session.root', () => ({ value: '/home' }))
  on('process.run', () => ({ value: { exitCode: 0, stderr: '', isStdoutTruncated: false, isStderrTruncated: false,
    stdout: '@90 -home/one\n"cwd":"/home"\n{"type":"ai-title","aiTitle":"This one"}\n@60 -home/two\n"cwd":"/home"\n{"type":"ai-title","aiTitle":"Old"}\n{"type":"custom-title","customTitle":"Laptops"}\n@30 -home-projects/three\n"cwd":"/home/projects"\n{"type":"ai-title","aiTitle":"Driver"}\n@20 -home-projects/empty\n'  } }))
  on('tool.call', { tool: 'ListAgents' }, () => ({ result: {
    listing: 'Peer sessions (3):\n  Cloud: one · two [97ef1e]  ·  cloud  ·  idle\n  some-pc [660860]  ·  Remote Control  ·  offline\n  local one [aaaaaa]  ·  interactive  ·  busy',
    sections: [{ kind: 'peers', total: 3, rows: [{ name: 'Cloud: one · two', ref: '97ef1e', id: 'cse_01Ab' }] }] } }) as never)
  let draft = '', kept: unknown = ['three']
  on('store.get', () => ({ value: kept }) as never)
  on('store.set', (_, e) => { kept = e.value; return { value: undefined } as never })
  on('prompt.fill', (_, e) => { draft = e.text; return { isFilled: true } as never })
  on('session.load', (_, e) => { loaded = e.id ?? ''; return { skip: 'a test' } })
  on('ui.toast', (_, e) => { said = JSON.stringify(e); return { value: undefined } })
  await $.command.run({ command: 'chats', args: '' } as never)
  const ui = await $.ui.mount(pane('chats'))
  expect(await ui.find({ type: 'Text', text: /> This one/ })).toBeDefined()
  expect((await ui.find({ key: 'two' }))?.text).toMatch(/Laptops/)
  // the pinned one comes first, and only once
  expect((await ui.find({ key: 'three' }))?.props.hotkey).toBe('1')
  expect((await ui.findAll({ key: 'three' })).length).toBe(1)
  await ui.press({ key: 'pin' })
  expect(kept).toEqual(['three', 'one'])
  expect((await ui.find({ key: 'pin' }))?.text).toMatch(/Unpin/)
  await ui.press({ key: 'pin' })
  expect(kept).toEqual(['three'])
  await ui.press({ key: 'two' })
  expect(loaded).toBe('two')
  expect(said).toMatch(/a test/)
  expect(await ui.find({ type: 'Text', text: /^\/home\/projects$/ })).toBeDefined()
  expect(await ui.find({ key: 'empty' })).toBeUndefined()
  expect((await ui.find({ key: 'web-97ef1e' }))?.text).toMatch(/Cloud: one · two {2}idle/)
  expect(await ui.find({ key: 'web-660860' })).toBeUndefined()
  expect(await ui.find({ type: 'Text', text: /some-pc {2}PC, offline/ })).toBeDefined()
  expect(await ui.find({ type: 'Text', text: /local one/ })).toBeUndefined()
  await ui.press({ key: 'web-97ef1e' })
  expect(draft).toBe('Send to my chat "Cloud: one · two" [97ef1e]: ')
  expect(await ui.find({ type: 'Text', text: /claude.ai\/code\/session_01Ab/ })).toBeDefined()
  loaded = ''
  await ui.press({ key: 'three' })
  expect(loaded).toBe('')
  expect(await ui.find({ type: 'Text', text: /claude --resume three/ })).toBeDefined()
  await ui.unmount()
  await $.command.run({ command: 'chats', args: '' } as never)
  expect(shown).toBe(false)
})

test('details show the context and the limits', async ($, on) => {
  on('session.usage', () => ({ value: { startedAt: 0, context: { window: 200000, percent: 42 }, rateLimits: [{ kind: 'five_hour', percentUsed: 7 }] } }))
  on('session.model', () => ({ value: 'some-model' }))
  on('session.root', () => ({ value: '/home' }))
  const ui = await $.ui.mount(pane('details'))
  expect(await ui.find({ type: 'Text', text: /42% used/ })).toBeDefined()
  expect(await ui.find({ type: 'Text', text: /7% used/ })).toBeDefined()
  await ui.unmount()
})

test('what you type has the color of your messages', async ($, on) => {
  on('prompt.edit', (_, e) => ({ text: e.text + e.inputText, cursor: 5, decorations: [{ start: 0, end: 1, bold: true }] }))
  const box = await $.prompt.edit({ origin: { kind: 'composer' }, text: 'hell', cursor: 4, start: 4, end: 4, inputText: 'o' })
  expect(box.text).toBe('hello')
  expect(box.decorations).toEqual([{ start: 0, end: 5, color: 'magenta' }, { start: 0, end: 1, bold: true }])
})

test('the step that runs is shown above the prompt, and then the last one', async ($, on) => {
  const band = (isWorking: boolean) => ({ plugin: 'silden-chat', component: 'AbovePrompt', requestId: 'band', surface: 'terminal',
    props: { hasSurvey: false, isCollapsed: false, isWorking, maxRows: 10, bodyColumns: 100, scroll: { offset: 0, bodyRows: 10 }, view: {} } }) as const
  let end = () => {}, started = () => {}
  const running = new Promise<void>(done => { started = done })
  on('clock.now', () => ({ value: 65000 }))
  on('ui.render', ($, e) => { const { Text } = $.ui.resolve(e); return <Text>engine</Text> })
  on('tool.call', { tool: 'Bash' }, async () => { started(); await new Promise<void>(done => { end = done }); return { result: {} } as never })
  const call = $.tool.call({ tool: 'Bash', command: 'make', description: 'Build the kernel' } as never)
  await running
  const ui = await $.ui.mount(band(true) as never)
  expect(await ui.find({ type: 'Text', text: /NOW {2}Build the kernel {2}0 s/ })).toBeDefined()
  end()
  await call
  expect(await ui.find({ type: 'Text', text: /Thinking or writing {2}after: Build the kernel/ })).toBeDefined()
  await ui.unmount()
  const rest = await $.ui.mount({ ...band(false), requestId: 'rest' } as never)
  expect(await rest.find({ type: 'Text', text: /NOW/ })).toBeUndefined()
  await rest.unmount()
})

test('a dash and a space make a bullet, and the list goes on and ends', async ($, on) => {
  on('prompt.edit', (_, e) => ({ text: e.text.slice(0, e.start) + e.inputText + e.text.slice(e.end), cursor: e.start + e.inputText.length }))
  const type = async (text: string, inputText: string, at = text.length) => {
    const box = await $.prompt.edit({ origin: { kind: 'composer' }, text, cursor: at, start: at, end: at, inputText })
    return `${box.text.slice(0, box.cursor)}|${box.text.slice(box.cursor)}`
  }
  expect(await type('-', ' ')).toBe('• |')
  expect(await type('one\n  -', ' ')).toBe('one\n  • |')
  expect(await type('-two', ' ', 1)).toBe('• |two')
  expect(await type('a -', ' ')).toBe('a - |')
  expect(await type('1 -', ' ')).toBe('1 - |')
  expect(await type('• one', '\n')).toBe('• one\n• |')
  expect(await type('  • one', '\n')).toBe('  • one\n  • |')
  expect(await type('• one\n• ', '\n')).toBe('• one\n|')
  expect(await type('plain', '\n')).toBe('plain\n|')
  expect(await type('', '- a pasted\n- list')).toBe('- a pasted\n- list|')
})

test('the top bar hears when Claude works, and for whom', async ($, on) => {
  const said: string[] = []
  on('process.run', (_, e) => { said.push(String(e.argv.at(-1))); return { value: { exitCode: 0, stdout: '', stderr: '', isStdoutTruncated: false, isStderrTruncated: false } } as never })
  on('clock.every', () => ({ value: { cancel: () => undefined } }) as never)
  on('prompt.submit', (_, e) => ({ text: e.text }) as never)
  on('turn.start', (_, e) => ({ turnId: e.turnId }))
  on('turn.complete', () => ({ text: '' }))
  for (const kind of ['composer', 'bridge'] as const) {
    await $.prompt.submit({ text: 'x', origin: { kind } } as never)
    await $.turn.start({ text: 'x', turnId: 't' } as never)
    await $.turn.start({ text: 'x', turnId: 'u', agentId: 'a' } as never)
    await $.turn.complete({ turnId: 't', text: '', reason: 'answer' } as never)
  }
  expect(said).toEqual(['local', 'off', 'remote', 'off'])
})

test('pictures: how large they are, and the room they get', async () => {
  const png = new Uint8Array([0x89, 0x50, 0x4e, 0x47, 13, 10, 26, 10, 0, 0, 0, 13, 73, 72, 68, 82, 0, 0, 2, 30, 0, 0, 0, 202])
  expect(sizeOf(png)).toEqual({ width: 542, height: 202 })
  const jpg = new Uint8Array([0xff, 0xd8, 0xff, 0xe0, 0, 4, 1, 2, 0xff, 0xc0, 0, 17, 8, 0, 100, 0, 200, 3])
  expect(sizeOf(jpg)).toEqual({ width: 200, height: 100 })
  expect(sizeOf(new Uint8Array([1, 2, 3]))).toBeUndefined()
  expect(fit({ file: 'x', width: 542, height: 202 }, { width: 12, height: 24 })).toEqual({ columns: 45, rows: 8 })
  expect(fit({ file: 'x', width: 5120, height: 1440 }, { width: 12, height: 24 })).toEqual({ columns: 72, rows: 10 })
  expect(fit({ file: 'x', width: 3, height: 3000 }, undefined)).toEqual({ columns: 1, rows: 18 })
})

test('a picture sent with a message is drawn under it, also in a chat that is opened again', async ($, on) => {
  on('ui.render', ($, e) => { const { Text } = $.ui.resolve(e); return <Text>engine</Text> })
  on('command.register', () => ({ value: undefined }) as never)
  on('session.start', () => ({ cwd: '/' }) as never)
  on('session.id', () => ({ value: 'one' }))
  on('fs.exists', (_, e) => ({ value: (e as unknown as { path: string }).path === '/p/a.png' }) as never)
  on('store.get', (_, e) => ({ value: (e as unknown as { key: string }).key === 'sent-one' ? [{ text: '[Image #1] look', pictures: [{ file: '/p/a.png', width: 542, height: 202 }] }, { text: 'gone', pictures: [{ file: '/p/gone.png', width: 5, height: 5 }] }] : undefined }) as never)
  await $.session.start({ source: 'resume', cwd: '/' } as never)
  const draw = async (text: string) => {
    const ui = await $.ui.mount({ plugin: 'silden-chat', component: 'UserMessage', requestId: text, surface: 'terminal', props: { text, origin: { kind: 'composer' }, isExpanded: false } })
    const found = await ui.find({ type: 'Image' })
    await ui.unmount()
    return found
  }
  expect(await draw('[Image #1] look')).toBeDefined()
  expect(await draw('look')).toBeDefined()
  expect(await draw('something else')).toBeUndefined()
  expect(await draw('gone')).toBeUndefined()
})

test('choosing text: how far a key goes', () => {
  const text = 'one two\nthree  four'
  expect(step(text, 0, 'right', false)).toBe(1)
  expect(step(text, 0, 'left', false)).toBe(0)
  expect(step(text, 0, 'right', true)).toBe(3)
  expect(step(text, 3, 'right', true)).toBe(7)
  expect(step(text, 7, 'right', true)).toBe(13)
  expect(step(text, 19, 'right', true)).toBe(19)
  expect(step(text, 19, 'left', true)).toBe(15)
  expect(step(text, 15, 'left', true)).toBe(8)
  expect(step(text, 10, 'home', false)).toBe(8)
  expect(step(text, 10, 'home', true)).toBe(0)
  expect(step(text, 2, 'end', false)).toBe(7)
  expect(step(text, 2, 'end', true)).toBe(19)
  expect(step(text, 10, 'up', false)).toBe(2)
  expect(step(text, 19, 'up', false)).toBe(7)
  expect(step(text, 2, 'up', false)).toBe(0)
  expect(step(text, 2, 'down', false)).toBe(10)
  expect(step(text, 10, 'down', false)).toBe(19)
  expect(step('a🐟b', 1, 'right', false)).toBe(3)
  expect(step('a🐟b', 3, 'left', false)).toBe(1)
  expect(step('\n\nx', 1, 'up', false)).toBe(0)
  expect(step('\n\nx', 0, 'down', false)).toBe(1)
})

test('choosing text: what is left of it', () => {
  expect(cut('hello there', { anchor: 0, head: 11 })).toEqual({ text: '', cursor: 0 })
  expect(cut('hello there', { anchor: 11, head: 6 })).toEqual({ text: 'hello ', cursor: 6 })
  expect(cut('hello there', { anchor: 0, head: 5 }, 'hi')).toEqual({ text: 'hi there', cursor: 2 })
})

// another plugin that opens its pane, as the one behind /btw does
const side = { name: 'side', register: ((on: any) => {
  on('command.run', { command: 'side' }, async ($: any) => ({ text: String((await $.ui.open({ id: 'btw-1' })).isPlaced) }))
}) as any }
test('the chat of /btw stays away at the start, and comes when it is asked for', { plugins: [side] }, async ($, on) => {
  let now = 1000, opened = 0
  on('clock.now', () => ({ value: now }))
  on('ui.open', () => { opened += 1; return { value: { isPlaced: true } } })
  const ask = async () => ((await $.command.run({ command: 'side', args: '' } as never)) as { text?: string }).text
  expect(await ask()).toBe('false')
  now = 9000
  expect(await ask()).toBe('false')
  expect(opened).toBe(0)
  now = 20000
  expect(await ask()).toBe('true')
  expect(opened).toBe(1)
})
