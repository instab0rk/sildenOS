export type Chat = { id: string; title: string; at: number; folder: string }
export type Online = { name: string; ref: string; kind: string; status: string; id: string }
export type Web = { state: 'asking' | 'there' | 'failed'; list: Online[]; why: string }
export type Step = { id: string; text: string; at: number }
export type Doing = { steps: Step[]; last: string; now: number }
export type Picture = { file: string; width: number; height: number }
export type Sent = { text: string; pictures: Picture[] }

declare module 'claude-code' {
  interface PluginState {
    'silden-chat': {
      chats: Shaped<Chat[]>
      files: Shaped<string[]>
      turns: number
      pins: Shaped<string[]>
      elsewhere: string
      web: Shaped<Web>
      doing: Shaped<Doing>
      sent: Shaped<Sent[]>
      opened: Shaped<Picture[]>
    }
  }
}
