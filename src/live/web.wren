// WEB tab: the browser. The page itself is laid out and drawn by the system (class Page, src/web); the frame around it, the
// address bar, the keys and the start page are here. Scripts on pages (JavaScript) run in src/web/js.c.
import "silden" for Screen, Sys, Color, Text, File, Web, Page, Tabs, Commands, Session

var START = "about:start"
var MARKS = "/home/bookmarks.txt"
var SEARCH = "https://html.duckduckgo.com/html/?q="
var KEPT = "/silden/session.web"
var DEFAULT_MARKS = [
  "DuckDuckGo=https://html.duckduckgo.com/html/", "Wikipedia=https://en.wikipedia.org/wiki/Main_Page",
  "Wikipedia (norsk)=https://no.wikipedia.org/wiki/Portal:Forside", "NRK=https://www.nrk.no/", "yr.no=https://www.yr.no/",
  "Hacker News=https://news.ycombinator.com/", "ArchWiki=https://wiki.archlinux.org/", "OSDev Wiki=https://wiki.osdev.org/",
  "Wren language=https://wren.io/", "example.com=http://example.com/"
]

class Url {
  // search words: letters and digits stay, spaces become +, the rest %XX
  static encode(s) {
    var hex = "0123456789ABCDEF"
    var out = []
    for (b in s.bytes) {
      if ((b >= 48 && b <= 57) || (b >= 65 && b <= 90) || (b >= 97 && b <= 122) || b == 45 || b == 95 || b == 46 || b == 42) {
        out.add(String.fromByte(b))
      } else if (b == 32) {
        out.add("+")
      } else {
        out.add("\%" + hex[b >> 4] + hex[b & 15])
      }
    }
    return out.join()
  }

  // what was typed -> an address. Anything that does not look like one is searched for
  static from(s) {
    s = s.trim()
    if (s.startsWith("about:") || s.contains("://")) return s
    if (s.startsWith("/")) return "file://" + s
    if (!s.contains(" ") && (s.contains(".") || s.startsWith("localhost"))) return "https://" + s
    return SEARCH + encode(s)
  }
}

class Browser {
  construct new() {
    _begun = false
    _editing = null    // "address" or "find"
    _edit = ""
    _before = []       // earlier states of _edit, for Ctrl+Z
    _found = true
    _buttons = []
  }

  color(c) {
    var v = Sys.themeColor(c)
    var hex = "0123456789abcdef"
    var s = "#"
    for (i in [20, 16, 12, 8, 4, 0]) s = s + hex[(v >> i) & 15]
    return s
  }

  startPage() {
    var marks = File.read(MARKS)
    if (marks == null) {
      marks = DEFAULT_MARKS.join("\n") + "\n"
      File.write(MARKS, marks)
    }
    var list = marks.split("\n").where {|l| l.contains("=http") }.map {|l|
      var at = l.indexOf("=http")
      var url = l[at + 1..-1].trim()
      return "<a href=\"%(url)\"><b>%(l[0...at])</b><span>%(url.split("/")[2])</span></a>"
    }.join()
    return "<!doctype html><title>Start</title><style>body{margin:0;padding:36px 48px;background:%(color(Color.back));color:%(color(Color.text));font:15px monospace}" +
      "h1{color:%(color(Color.hi));font-size:34px;letter-spacing:6px;margin:0 0 4px}p{color:%(color(Color.sub));margin:0 0 26px}form{display:flex;gap:10px;margin-bottom:34px}" +
      "input{flex:1;font:18px monospace;padding:10px 14px;background:%(color(Color.input));color:%(color(Color.hi));border:2px solid %(color(Color.line));border-radius:3px}" +
      "button{font:bold 16px monospace;padding:0 22px;background:%(color(Color.gw));color:%(color(Color.back));border:0;border-radius:3px}" +
      "div{display:grid;grid-template-columns:repeat(auto-fill,minmax(230px,1fr));gap:12px}a{display:block;padding:14px 16px;border:2px solid %(color(Color.line));border-radius:3px;color:%(color(Color.text));text-decoration:none}" +
      "a b{display:block;color:%(color(Color.gw));font-size:16px;margin-bottom:4px}a span{color:%(color(Color.sub));font-size:13px}</style>" +
      "<h1>SILDENWEB</h1><p>Network: %(Web.network)</p><form action=\"https://html.duckduckgo.com/html/\"><input name=q placeholder=\"Search with DuckDuckGo\" autofocus><button>SEARCH</button></form><div>%(list)</div>"
  }

  showStart(remember) { Page.show(START, startPage(), 0, remember) }

  go(to) {
    if (to.trim() == "") return
    var u = Url.from(to)
    _begun = true
    if (u.startsWith("about:")) showStart(true) else Page.open(u)
  }

  move(d) {
    if (Page.move(d) == 2) showStart(false)
  }

  // the first time that the tab is shown: the page from before sleeping, or the start page
  begin() {
    _begun = true
    var u = Session.get("web.url")
    var html = u != null ? File.read(KEPT) : null
    if (html != null && html != "") {
      Page.show(u, html, Num.fromString(Session.get("web.at") || "0") || 0, true)
    } else {
      showStart(true)
    }
  }

  remember() {
    if (!_begun || Page.url == "" || Page.url == START) {
      Session.set("web.url", "")
      File.remove(KEPT)
      return
    }
    if (Page.save(KEPT)) {
      Session.set("web.url", Page.url)
      Session.set("web.at", "%(Page.at)")
    }
  }

  draw(v) {
    if (!Page.ready) {
      Screen.clear(v)
      Screen.text(v.x + 2, v.y + 1, Color.bad, "The letters for web pages are missing (/silden/fonts).")
      Screen.text(v.x + 2, v.y + 2, Color.sub, "Start the PC from a SildenOS USB stick and type  upgrade  to get them.")
      return
    }
    bar(v)
    Page.view(v.x, v.y + 1, v.w, v.h - 2)
    if (!_begun) begin()
    foot(v)
  }

  button(x, y, label, on, key) {
    var to = Screen.text(x, y, on ? Color.hi : Color.line, Color.node, label)
    if (on) _buttons.add([x, to, key])
    return to
  }

  bar(v) {
    _buttons = []
    Screen.fill(v.x, v.y, v.w, 1, " ", Color.text, Color.node)
    var x = button(v.x, v.y, " ← ", Page.past(-1) != "", "back")
    x = button(x, v.y, " → ", Page.past(1) != "", "forward")
    x = button(x, v.y, Page.loading ? " STOP   " : " RELOAD ", true, Page.loading ? "stop" : "reload")
    x = button(x, v.y, " START ", true, "start") + 1
    if (_editing == "address") {
      Screen.text(x, v.y, Color.hi, Color.input, Text.left(" " + Text.tail(_edit, v.w - x - 4) + (Sys.cursorShown ? "█" : " "), v.w - x + v.x - 1))
      return
    }
    var url = Page.url
    var from = x
    if (Page.reader && url.startsWith("http")) x = Screen.text(x, v.y, Color.gw, Color.node, "reader ")
    if (url.startsWith("https://")) x = Screen.text(x, v.y, Color.ok, Color.node, "secure ")
    if (url.startsWith("http://")) x = Screen.text(x, v.y, Color.bad, Color.node, "not encrypted ")
    x = Screen.text(x, v.y, Color.text, Color.node, Text.cut(url, v.w - (x - v.x) - 14))
    _buttons.add([from, v.x + v.w - 12, "address"])
    if (Page.loading) {
      var n = (Page.progress / 10).floor.clamp(0, 10)
      Screen.text(v.x + v.w - 12, v.y, Color.gw, Color.node, "■" * n + "·" * (10 - n))
    }
  }

  foot(v) {
    var y = v.y + v.h - 1
    Screen.fill(v.x, y, v.w, 1, " ", Color.sub, Color.back)
    if (_editing == "find") {
      Screen.text(v.x + 1, y, _found ? Color.hi : Color.bad, Color.back, "Find: " + _edit + (Sys.cursorShown ? "█" : " ") + (_found ? "" : "  not on this page") + Color.ink(Color.sub) + "   Enter next  Shift+Enter previous  Esc done")
      return
    }
    var keys = [["G", "address"], ["Backspace", "back"], ["Tab", "next link"], ["/", "find"], ["R", "reload"], ["B", "bookmark"], ["S", "save"], ["H", "start"], ["J", Page.scripts ? "scripts off" : "scripts on"], ["V", "reader"], ["I", "info"]]
    if (Page.typing) keys = [["Enter", "send"], ["Tab", "next field"], ["Esc", "leave the field"]]
    if (Page.menu) keys = [["↑↓", "choose"], ["Enter", "take it"], ["Esc", "close"]]
    var x = v.x + 1
    for (k in keys) {
      if (x + k[0].count + k[1].count + 4 > v.x + v.w - 5) break
      x = Screen.text(x, y, Color.hi, Color.back, k[0]) + 1
      x = Screen.text(x, y, Color.sub, Color.back, k[1]) + 2
    }
    Screen.text(v.x + v.w - 5, y, Color.sub, Text.right("%(Page.percent)\%", 4))
  }

  mouse(k) {
    if (k.name != "click") return true
    var v = Screen.view
    if (Sys.mouseY == v.y) {
      for (b in _buttons) {
        if (Sys.mouseX >= b[0] && Sys.mouseX < b[1]) return act(b[2])
      }
      return true
    }
    _editing = null
    if (Sys.mouseY > v.y && Sys.mouseY < v.y + v.h - 1) Page.click()
    return true
  }

  act(what) {
    if (what == "back") move(-1)
    if (what == "forward") move(1)
    if (what == "reload") reload()
    if (what == "stop") Page.stop()
    if (what == "start") showStart(true)
    if (what == "address" && _editing != "address") edit("address", "")
    return true
  }

  reload() {
    if (Page.url.startsWith("about:")) showStart(false) else Page.move(0)
  }

  edit(what, text) {
    _editing = what
    _edit = text
    _before = []
    _found = true
  }

  key(k) {
    if (k.isMouse) return mouse(k)
    if (_editing != null) return editKey(k)
    if (Page.key()) return true
    if (k.name == "paste") {                         // pasted onto the page: into the address bar
      edit("address", "")
      return editKey(k)
    }
    var c = k.char
    if (k.ctrl) {
      if (c == "l") edit("address", "") else if (c == "f") edit("find", "") else if (c == "r") reload() else return false
      return true
    }
    var page = Page.height - Screen.height / 15
    if (k.name == "up") {
      Page.glide(k.alt ? 0 : -Screen.height / 12)
    } else if (k.name == "down") {
      Page.glide(Screen.height / 12)
    } else if (k.name == "left") {
      if (k.alt) move(-1) else Page.side(-80)
    } else if (k.name == "right") {
      if (k.alt) move(1) else Page.side(80)
    } else if (k.name == "pageup" || (c == " " && k.shift)) {
      Page.glide(-page)
    } else if (k.name == "pagedown" || c == " ") {
      Page.glide(page)
    } else if (k.name == "home") {
      Page.glide(-10000000)
    } else if (k.name == "end") {
      Page.glide(10000000)
    } else if (k.name == "tab") {
      Page.next(k.shift ? -1 : 1)
    } else if (k.name == "enter") {
      Page.enter()
    } else if (k.name == "backspace") {
      move(-1)
    } else if (k.name == "escape") {
      if (Page.loading) Page.stop()
    } else if (c == "g" || c == "G") {
      edit("address", "")
    } else if (c == "/" || c == "f" || c == "F") {
      edit("find", "")
    } else if (c == "h" || c == "H") {
      showStart(true)
    } else if (c == "r" || c == "R") {
      reload()
    } else if (c == "j" || c == "J") {
      toggleScripts()
    } else if (c == "v" || c == "V") {
      toggleReader()
    } else if (c == "i" || c == "I") {
      Sys.status(Color.text, Page.numbers)
    } else if (c == "s" || c == "S") {
      save()
    } else if ((c == "b" || c == "B") && Page.url.contains("://")) {
      var marks = File.read(MARKS) || ""
      var name = Page.title != "" ? Page.title : Page.url
      Sys.status(File.write(MARKS, marks + name.replace("=", "-") + "=" + Page.url + "\n") ? Color.ok : Color.bad, "Bookmarked. The list is in %(MARKS)")
    } else {
      return false
    }
    return true
  }

  // JavaScript for all pages, on or off (kept in /silden/nojs); the page is loaded again
  toggleScripts() {
    Page.scripts = !Page.scripts
    if (Page.url.startsWith("http") || Page.url.startsWith("file")) Page.move(0)
    Sys.status(Color.text, Page.scripts ? "JavaScript is on" : "JavaScript is off: pages are lighter, but many buttons and menus do nothing")
  }

  // pages through Jina Reader (r.jina.ai, 20 a minute without a key), which opens them in a browser of its own: for pages
  // that do not work here. It sees the addresses you read through it, not your cookies.
  toggleReader() {
    Page.reader = !Page.reader
    if (Page.url.startsWith("http")) Page.move(0)
    if (Page.reader) {
      Sys.status(Color.gw, "Reader on: pages come through r.jina.ai, which runs JavaScript and sees the addresses (V turns it off)")
    } else {
      Sys.status(Color.text, "Reader off: pages come straight from the sites")
    }
  }

  save() {
    var name = Page.url.split("?")[0].split("/")[-1]
    if (name == "" || name.startsWith("about")) name = "page"
    if (!name.endsWith(".html")) name = name + ".html"
    for (c in "?*:|<>\"\\&=\%#".codePoints) name = name.replace(String.fromCodePoint(c), "_")
    File.makeDir("/home/downloads")
    var p = "/home/downloads/" + name
    if (Page.save(p)) Sys.status(Color.ok, "Saved as " + p) else Sys.status(Color.bad, "Could not save " + p)
  }

  editKey(k) {
    if (k.name == "escape") {
      _editing = null
    } else if (k.name == "backspace") {
      if (_edit.count > 0) change(_edit.take(_edit.count - 1).join())
    } else if (k.ctrl && k.char == "u") {
      change("")
    } else if (k.ctrl && k.char == "z") {
      if (_before.count > 0) _edit = _before.removeAt(-1)
    } else if (k.name == "paste") {
      change(_edit + Sys.clipboard.trim().replace("\r", "").replace("\n", " "))
    } else if (k.name == "enter") {
      if (_editing == "find") {
        if (_edit != "") _found = Page.find(_edit, k.shift ? -1 : 1)
      } else {
        _editing = null
        go(_edit)
      }
    } else if (k.isChar && !k.ctrl && _edit.count < 900) {
      change(_edit + k.char)
    }
    return true
  }

  change(to) {
    _before.add(_edit)
    if (_before.count > 200) _before.removeAt(0)
    _edit = to
    if (_editing == "find" && to != "") _found = Page.find(to, 1)
  }
}

var browser = Browser.new()
if (!Sys.firefoxTab) {                                 // else the tab is Firefox (src/kernel/linux.c); "browser silden" changes that
  Tabs.add("WEB", browser)
  Commands.add("web", "open the browser: web <address or search words>") {|args|
    Sys.goTab("WEB")
    Screen.redraw()
    if (args.count > 0) browser.go(args.join(" "))
  }
}
Session.onSleep {
  if (!Sys.firefoxTab) browser.remember()
}
