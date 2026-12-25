// SildenOS themes, in the NETWORK_TOOL colours. Save this file and they apply at once.
// scan = strength of the CRT lines, 0 to 255 (0 = flat). Add your own with Themes.add.
import "silden" for Themes

Themes.clear()

Themes.add("amber", 46, {
  "back": 0x0c0700, "node": 0x1a1000, "text": 0xffb000, "sub": 0xc27f00, "line": 0x7a4f00, "inet": 0xffe2a6, "gw": 0xff6a1a,
  "pc": 0xfff0b8, "ok": 0xffc23d, "unk": 0x5e3d00, "bad": 0xff3b30, "hi": 0xfff4d8, "input": 0x3d2700
})
Themes.add("green", 46, {
  "back": 0x020b05, "node": 0x04160a, "text": 0x35ff6b, "sub": 0x1da34b, "line": 0x127a35, "inet": 0xb8ffcf, "gw": 0xffb000,
  "pc": 0x3df2ff, "ok": 0x35ff6b, "unk": 0x14602b, "bad": 0xff3b30, "hi": 0xd8ffe4, "input": 0x0b3d1a
})
Themes.add("blue", 46, {
  "back": 0x01060d, "node": 0x04101f, "text": 0x5cc8ff, "sub": 0x2f86b8, "line": 0x1a4f73, "inet": 0xcdeeff, "gw": 0xffb000,
  "pc": 0xc4a7ff, "ok": 0x5cc8ff, "unk": 0x164061, "bad": 0xff4d4d, "hi": 0xe6f6ff, "input": 0x0b2a3d
})
Themes.add("cyan", 46, {
  "back": 0x010b0c, "node": 0x03181a, "text": 0x33fff0, "sub": 0x1fa8a0, "line": 0x11706b, "inet": 0xc9fffb, "gw": 0xffb000,
  "pc": 0xff7ae0, "ok": 0x33fff0, "unk": 0x0f4f4b, "bad": 0xff4d4d, "hi": 0xe0fffd, "input": 0x0a3a37
})
Themes.add("red", 46, {
  "back": 0x0d0202, "node": 0x1a0505, "text": 0xff4a3d, "sub": 0xb8322a, "line": 0x6e1d18, "inet": 0xffc9c4, "gw": 0xffb000,
  "pc": 0xff9a8f, "ok": 0xff6a5e, "unk": 0x4d1410, "bad": 0xffe14d, "hi": 0xffe3e0, "input": 0x3d0d0a
})
Themes.add("white", 46, {
  "back": 0x0a0a0a, "node": 0x161616, "text": 0xe8e8e8, "sub": 0x9a9a9a, "line": 0x555555, "inet": 0xffffff, "gw": 0xffb000,
  "pc": 0x6fd3ff, "ok": 0xe8e8e8, "unk": 0x3a3a3a, "bad": 0xff4d4d, "hi": 0xffffff, "input": 0x2c2c2c
})
Themes.add("synthwave", 30, {
  "back": 0x0d0618, "node": 0x1a0d2e, "text": 0xff6ad5, "sub": 0xb07ad9, "line": 0x5a2d82, "inet": 0xffd1f2, "gw": 0xffd319,
  "pc": 0x3df2ff, "ok": 0x72f1b8, "unk": 0x3b1d5c, "bad": 0xff3b5c, "hi": 0xfff0fb, "input": 0x2e1650
})
Themes.add("solarized", 0, {
  "back": 0x002b36, "node": 0x073642, "text": 0x93a1a1, "sub": 0x839496, "line": 0x2a5a66, "inet": 0xfdf6e3, "gw": 0xb58900,
  "pc": 0x268bd2, "ok": 0x859900, "unk": 0x34545e, "bad": 0xdc322f, "hi": 0xeee8d5, "input": 0x0b4452
})
Themes.add("nord", 0, {
  "back": 0x2e3440, "node": 0x3b4252, "text": 0xd8dee9, "sub": 0x9aa5b8, "line": 0x4c566a, "inet": 0xeceff4, "gw": 0xebcb8b,
  "pc": 0x88c0d0, "ok": 0xa3be8c, "unk": 0x4c566a, "bad": 0xbf616a, "hi": 0xeceff4, "input": 0x434c5e
})
Themes.add("dracula", 0, {
  "back": 0x1e1f29, "node": 0x282a36, "text": 0xf8f8f2, "sub": 0x9aa0c8, "line": 0x44475a, "inet": 0xffffff, "gw": 0xffb86c,
  "pc": 0x8be9fd, "ok": 0x50fa7b, "unk": 0x3a3d4e, "bad": 0xff5555, "hi": 0xffffff, "input": 0x383a4a
})
Themes.add("paper", 0, {
  "back": 0xf4f1ea, "node": 0xffffff, "text": 0x1d2a38, "sub": 0x5b6b7a, "line": 0xc9c2b4, "inet": 0x000000, "gw": 0xb35c00,
  "pc": 0x0063b1, "ok": 0x1d7a3a, "unk": 0xd9d3c6, "bad": 0xc62828, "hi": 0x000000, "input": 0xffffff
})
