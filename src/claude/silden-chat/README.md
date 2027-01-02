# silden-chat

The add-on for Claude Code that comes with sildenOS. sildenOS puts it into `/home/.claude/skills/silden-chat` when `claude` starts for the first time after an update; delete the folder to be without it.

- Names and colours for you, Claude and code; they follow the theme of sildenOS.
- Pictures that you paste, and those that Claude opens, are drawn in the chat.
- `/chats` (Ctrl+X, S): your chats, on claude.ai/code and on this PC. `/details` (Ctrl+X, D): model, context, limits and changed files.
- What is being worked on, above the message box. "- " begins a list.
- The sign "Claude active" in the top bar of sildenOS.

It sends nothing anywhere. What it keeps (the pinned chats, which message had a picture) stays in `/home/.claude`. Its copies of the pictures are in `/tmp`, which is memory in sildenOS: they are gone after a restart. Claude Code itself keeps every chat, with its pictures, in `/home/.claude/projects`.
