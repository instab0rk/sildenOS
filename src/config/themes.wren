// sildenOS themes, in the NETWORK_TOOL colours. Save this file and they apply at once.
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
  "back": 0x12062a, "node": 0x210b45, "text": 0xff7edb, "sub": 0xc08bf0, "line": 0x8a35c4, "inet": 0xffd9f5, "gw": 0xffb02e,
  "pc": 0x36f9f6, "ok": 0x72f1b8, "unk": 0x47206e, "bad": 0xff4766, "hi": 0xfff3fc, "input": 0x3d1870
})
Themes.add("vaporwave", 20, {
  "back": 0x1b1238, "node": 0x2a1c54, "text": 0xa6f3ee, "sub": 0xc9a2f2, "line": 0x7453b5, "inet": 0xfff0fb, "gw": 0xff9ed2,
  "pc": 0x9fd0ff, "ok": 0x8ff7c8, "unk": 0x43326f, "bad": 0xff6f91, "hi": 0xffe6f7, "input": 0x3d2b70
})
Themes.add("miami", 24, {
  "back": 0x05181d, "node": 0x0a262d, "text": 0xff9f7d, "sub": 0x45bdb5, "line": 0x217a7d, "inet": 0xffe7d6, "gw": 0xffd166,
  "pc": 0xff6fae, "ok": 0x2ee6c5, "unk": 0x164a50, "bad": 0xff4d5e, "hi": 0xfff4ea, "input": 0x124047
})
Themes.add("neon", 36, {
  "back": 0x0a0a10, "node": 0x16161f, "text": 0xfcee0a, "sub": 0x19b9c9, "line": 0x5c5714, "inet": 0xfffbb0, "gw": 0xff2a6d,
  "pc": 0x05d9e8, "ok": 0x05d9e8, "unk": 0x38361a, "bad": 0xff5a36, "hi": 0xfffde0, "input": 0x2e2c10
})
Themes.add("aurora", 0, {
  "back": 0x050c16, "node": 0x0b1826, "text": 0xa5f3cd, "sub": 0x6fa9bd, "line": 0x2c5f70, "inet": 0xe2fff2, "gw": 0xc09aff,
  "pc": 0x64d8ff, "ok": 0x4dffa6, "unk": 0x1c3d4a, "bad": 0xff6b81, "hi": 0xf1fff9, "input": 0x143044
})
Themes.add("sixtyfour", 20, {
  "back": 0x352879, "node": 0x2b2066, "text": 0xb9b1ff, "sub": 0x9d93ea, "line": 0x6c5eb5, "inet": 0xffffff, "gw": 0xdfea85,
  "pc": 0x8fe6ee, "ok": 0xa4e8a5, "unk": 0x4b3e94, "bad": 0xff9c8c, "hi": 0xffffff, "input": 0x43348f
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
Themes.add("blueprint", 0, {
  "back": 0x0b2f5e, "node": 0x0f3a72, "text": 0xdcebff, "sub": 0x94bcec, "line": 0x4d7fbf, "inet": 0xffffff, "gw": 0xffd54a,
  "pc": 0x9fe0ff, "ok": 0xa8f0c0, "unk": 0x2a558c, "bad": 0xff8f80, "hi": 0xffffff, "input": 0x1a4c8c
})
Themes.add("noir", 0, {
  "back": 0x000000, "node": 0x0f0f0f, "text": 0xcfcfcf, "sub": 0x8c8c8c, "line": 0x444444, "inet": 0xffffff, "gw": 0xff3b3b,
  "pc": 0xffffff, "ok": 0xe6e6e6, "unk": 0x2b2b2b, "bad": 0xff3b3b, "hi": 0xffffff, "input": 0x262626
})
Themes.add("paper", 0, {
  "back": 0xf4f1ea, "node": 0xffffff, "text": 0x1d2a38, "sub": 0x5b6b7a, "line": 0xc9c2b4, "inet": 0x000000, "gw": 0xb35c00,
  "pc": 0x0063b1, "ok": 0x1d7a3a, "unk": 0xd9d3c6, "bad": 0xc62828, "hi": 0x000000, "input": 0xffffff
})
Themes.add("sakura", 0, {
  "back": 0xfdf1f4, "node": 0xffffff, "text": 0x4a2a3a, "sub": 0x8a5a70, "line": 0xe6b7c8, "inet": 0x1f0d16, "gw": 0xbf3a75,
  "pc": 0x2a6796, "ok": 0x2f7339, "unk": 0xf0d3dc, "bad": 0xc62828, "hi": 0x1f0d16, "input": 0xffffff
})
Themes.add("pocket", 12, {
  "back": 0x9bbc0f, "node": 0x8fb00d, "text": 0x0f380f, "sub": 0x23541c, "line": 0x4a7a1c, "inet": 0x082408, "gw": 0x6b2400,
  "pc": 0x0f380f, "ok": 0x0f380f, "unk": 0x7f9f0e, "bad": 0x7a1200, "hi": 0x051a05, "input": 0xb4d23a
})
