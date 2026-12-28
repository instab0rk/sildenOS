// FILES tab: a file manager with a preview on the right. Your own files belong in /home.
import "silden" for Screen, Sys, Color, Rect, Text, File, Tabs, Commands, Session, Key

class Files {
  construct new() {
    var saved = Session.get("files.dir")
    _dir = (saved != null && File.isDir(saved)) ? saved : "/home"
    _sel = 0
    _top = 0
    _clip = null        // path waiting to be pasted
    _cutting = false
    _clipAt = 0         // Sys.clipNumber then: a picture that was copied later goes first
    _mode = null        // "folder", "file", "rename", "delete" while asking something
    _input = ""
    _message = ""
    _before = []        // earlier states of _input, for Ctrl+Z
    _bin = null         // what is in the trash, while that is shown
    _binSel = 0
    _undo = null        // [text, function] that takes back the last thing done here
    _entries = []
    _checked = 0
    load(null)
  }

  dir { _dir }

  path(name) { _dir == "/" ? "/" + name : _dir + "/" + name }

  load(keep) {
    _entries = File.list(_dir)
    if (_entries == null) _entries = []
    _checked = Sys.ticks
    if (keep != null) {
      for (i in 0..._entries.count) {
        if (_entries[i].name == keep) _sel = i
      }
    }
    _sel = _sel.min(_entries.count - 1).max(0)
  }

  open(dir) {
    _dir = dir
    _sel = 0
    _top = 0
    load(null)
  }

  up() {
    if (_dir == "/") return
    var parts = _dir.split("/")
    var was = parts[-1]
    parts.removeAt(-1)
    _dir = parts.join("/")
    if (_dir == "") _dir = "/"
    _top = 0
    load(was)
  }

  selected { _entries.count > 0 ? _entries[_sel] : null }

  // lines for the list. In a narrow, high window the preview is below it
  below(v) { v.w <= 100 && v.h >= 36 }
  lines(v) { below(v) ? ((v.h - 5) * 0.45).floor : v.h - 5 }

  draw(v) {
    if (_bin != null) return binDraw(v)
    if (_mode == null && Sys.ticks - _checked > 2000) load(selected == null ? null : selected.name)   // notice changes made elsewhere
    var listWidth = v.w > 100 ? (v.w / 2).floor : v.w
    var nameWidth = listWidth - 34
    var h = lines(v)
    Screen.clear(v)
    Screen.text(v.x + 1, v.y, Color.hi, _dir)
    if (_clip != null) Screen.text(v.x + listWidth - 32, v.y, Color.gw, (_cutting ? "moving: " : "copying: ") + Text.cut(_clip.split("/")[-1], 22))
    Screen.text(v.x + 1, v.y + 1, Color.sub, "  " + Text.left("NAME", nameWidth) + " " + Text.right("SIZE", 9) + "  CHANGED")
    if (_sel < _top) _top = _sel
    if (_sel >= _top + h) _top = _sel - h + 1
    if (_entries.count == 0) Screen.text(v.x + 3, v.y + 3, Color.sub, "empty")
    Screen.scrollBegin(v.x + 1, v.y + 2, listWidth - 2, h, _top, _entries.count)
    var i = (_top - 1).max(0)
    while (i < _entries.count && i <= _top + h) {
      var e = _entries[i]
      var on = i == _sel
      var bg = on ? Color.input : Color.back
      var fg = on ? Color.hi : (e.isDir ? Color.pc : Color.text)
      var y = v.y + 2 + i - _top
      Screen.fill(v.x + 1, y, listWidth - 2, 1, " ", fg, bg)
      Screen.text(v.x + 1, y, fg, bg, (on ? "> " : "  ") + Text.left(e.name, nameWidth))
      Screen.text(v.x + listWidth - 30, y, fg, bg, Text.right(e.isDir ? "dir" : Text.size(e.size), 9) + "  " + e.changed)
      i = i + 1
    }
    Screen.scrollEnd()
    if (listWidth < v.w) {
      for (y in 0...v.h - 3) Screen.put(v.x + listWidth, v.y + y, "│", Color.line, Color.back)
      preview(Rect.new(v.x + listWidth + 2, v.y, v.w - listWidth - 3, v.h - 3))
    } else if (below(v)) {
      for (x in 0...v.w) Screen.put(v.x + x, v.y + h + 2, "─", Color.line, Color.back)
      preview(Rect.new(v.x + 1, v.y + h + 3, v.w - 2, v.h - h - 6))
    }
    for (x in 0...v.w) Screen.put(v.x + x, v.y + v.h - 3, "─", Color.line, Color.back)
    var y = v.y + v.h - 2
    if (_mode == "delete") {
      Screen.text(v.x + 1, y, Color.bad, "Delete for good: %(selected.name)%(selected.isDir ? " and everything in it" : "")? Press Y")
    } else if (_mode != null) {
      var question = {"folder": "New folder:", "file": "New text file:", "rename": "New name:"}[_mode]
      Screen.text(v.x + 1, y, Color.hi, question + " " + Color.ink(Color.text) + _input + "_")
    } else {
      Screen.text(v.x + 1, y, Color.gw, _message)
    }
    var keys = [["Enter", "open"], ["Backspace", "up"], ["N", "folder"], ["T", "text file"], ["R", "rename"], ["C", "copy"], ["X", "cut"], ["V", "paste"], ["Del", "delete"], ["^Z", "undo"], ["B", "trash"], ["H", "home"]]
    Screen.text(v.x + 1, y + 1, Color.sub, keys.map {|k| Color.ink(Color.hi) + k[0] + Color.ink(Color.sub) + " " + k[1] }.join(" "))
  }

  // Del: /home and /src have a trash, so nobody has to be asked. Elsewhere, and with Shift, it is for good
  discard(good) {
    var e = selected
    var p = path(e.name)
    var id = good ? null : File.trash(p)
    if (id == null) {
      _mode = "delete"
      return
    }
    _undo = ["delete", Fn.new { File.untrash(id) != null }]
    _message = "In the trash: %(e.name). Ctrl+Z brings it back"
    load(null)
  }

  // the trash: Enter puts back, Del and E delete for good
  binDraw(v) {
    var h = v.h - 5
    Screen.clear(v)
    Screen.text(v.x + 1, v.y, Color.hi, "TRASH" + Color.ink(Color.sub) + "   %(_bin.count) in it. They go by themselves after 30 days")
    Screen.text(v.x + 1, v.y + 1, Color.sub, "  DELETED           WHERE IT WAS")
    if (_bin.count == 0) Screen.text(v.x + 3, v.y + 3, Color.sub, "empty")
    var top = (_binSel - h + 1).max(0)
    for (i in top...(top + h).min(_bin.count)) {
      var b = _bin[i]
      var on = i == _binSel
      var id = b[0]
      var bg = on ? Color.input : Color.back
      Screen.fill(v.x + 1, v.y + 2 + i - top, v.w - 2, 1, " ", Color.text, bg)
      Screen.text(v.x + 1, v.y + 2 + i - top, on ? Color.hi : Color.text, bg, (on ? "> " : "  ") + "%(id[0..3])-%(id[4..5])-%(id[6..7]) %(id[9..10]):%(id[11..12])  " + Text.cut(b[1] + (b[2] ? "/" : ""), v.w - 24))
    }
    for (x in 0...v.w) Screen.put(v.x + x, v.y + v.h - 3, "─", Color.line, Color.back)
    if (_mode == "drop") {
      Screen.text(v.x + 1, v.y + v.h - 2, Color.bad, "Delete %(_bin[_binSel][1]) for good? Press Y")
    } else if (_mode == "empty") {
      Screen.text(v.x + 1, v.y + v.h - 2, Color.bad, "Delete everything in the trash for good? Press Y")
    } else {
      Screen.text(v.x + 1, v.y + v.h - 2, Color.gw, _message)
    }
    var keys = [["Enter", "put back"], ["Del", "delete for good"], ["E", "empty the trash"], ["Esc", "to the files"]]
    Screen.text(v.x + 1, v.y + v.h - 1, Color.sub, keys.map {|k| Color.ink(Color.hi) + k[0] + Color.ink(Color.sub) + " " + k[1] }.join("  "))
  }

  binKey(k) {
    var last = (_bin.count - 1).max(0)
    var y = k.char == "y" || k.char == "Y"
    if (_mode != null) {
      if (k.isMouse) return true
      if (y) {
        report(File.trashDrop(_mode == "empty" ? "" : _bin[_binSel][0]), "Deleted for good")
        _bin = File.trashList
        _binSel = _binSel.min((_bin.count - 1).max(0))
        _undo = null
      }
      _mode = null
      return true
    }
    var enter = k.name == "enter"
    if (k.name == "click" || k.name == "doubleclick") {
      var v = Screen.view
      var i = (_binSel - v.h + 6).max(0) + Sys.mouseY - v.y - 2
      if (Sys.mouseY < v.y + 2 || Sys.mouseY >= v.y + v.h - 3 || i < 0 || i >= _bin.count) return true
      enter = k.name == "doubleclick"
      _binSel = i
      if (!enter) return true
    }
    if (k.name == "up" || k.name == "wheelup") {
      _binSel = (_binSel - 1).max(0)
    } else if (k.name == "down" || k.name == "wheeldown") {
      _binSel = (_binSel + 1).min(last)
    } else if (k.name == "home") {
      _binSel = 0
    } else if (k.name == "end") {
      _binSel = last
    } else if (enter && _bin.count > 0) {
      var to = File.untrash(_bin[_binSel][0])
      report(to != null, to == null ? "Putting it back" : "Back again: " + to)
      _bin = File.trashList
      _binSel = _binSel.min((_bin.count - 1).max(0))
      _undo = null
    } else if (k.name == "delete" && _bin.count > 0) {
      _mode = "drop"
    } else if ((k.char == "e" || k.char == "E") && !k.ctrl && _bin.count > 0) {
      _mode = "empty"
    } else if (k.name == "escape" || k.name == "backspace" || k.name == "left" || k.char == "b" || k.char == "B") {
      _bin = null
      load(null)
    } else {
      return false
    }
    return true
  }

  preview(r) {
    var e = selected
    if (e == null) return
    var p = path(e.name)
    if (e.isDir) {
      var inside = File.list(p)
      if (inside == null) return
      Screen.text(r.x, r.y, Color.sub, "%(inside.count) items")
      for (i in 0...inside.count.min(r.h - 2)) Screen.text(r.x, r.y + 2 + i, inside[i].isDir ? Color.pc : Color.text, Text.cut(inside[i].name + (inside[i].isDir ? "/" : ""), r.w - 1))
      return
    }
    var shown = Screen.picture(r.x, r.y + 2, r.w, r.h - 2, p, "%(e.size) %(e.changed)")
    if (shown != null) {
      Screen.text(r.x, r.y, Color.sub, shown == "" ? "opening the picture ..." : "%(shown), %(Text.size(e.size))")
      return
    }
    var data = e.size < 4194304 ? File.read(p, 6000) : null
    if (data == null) {
      Screen.text(r.x, r.y, Color.sub, "no preview")
      return
    }
    var bytes = data.bytes
    if (bytes.contains(0)) {                       // binary: show bytes
      var hex = "0123456789abcdef"
      for (line in 0...r.h) {
        if (line * 16 >= bytes.count) break
        var s = ""
        for (i in 0...16) {
          var at = line * 16 + i
          if (at < bytes.count) s = s + " " + hex[bytes[at] >> 4] + hex[bytes[at] & 15]
        }
        Screen.text(r.x, r.y + line, Color.text, Text.cut(s, r.w - 1))
      }
      return
    }
    var y = 0
    for (line in data.split("\n")) {
      if (y >= r.h) break
      Screen.text(r.x, r.y + y, Color.text, Text.cut(line.replace("\r", "").replace("\t", "    "), r.w - 1))
      y = y + 1
    }
  }

  report(ok, what) { _message = ok ? what : (Sys.readonly ? "Read-only disc: install sildenOS first" : what + " failed") }

  // the mouse: click a row to select it, double-click to open it; the wheel or two fingers scroll the list
  mouse(k) {
    var v = Screen.view
    if (k.name == "wheelup" || k.name == "wheeldown") {      // the list moves; the selected line stays in sight
      var h = lines(v)
      _top = (_top + (k.name == "wheelup" ? -Sys.scrollLines : Sys.scrollLines)).min(_entries.count - h).max(0)
      _sel = _sel.max(_top).min(_top + h - 1).min(_entries.count - 1).max(0)
    } else if (k.name == "click" || k.name == "doubleclick") {
      var listWidth = v.w > 100 ? (v.w / 2).floor : v.w
      var i = _top + Sys.mouseY - (v.y + 2)
      if (Sys.mouseX < v.x || Sys.mouseX >= v.x + listWidth || Sys.mouseY < v.y + 2 || Sys.mouseY >= v.y + 2 + lines(v)) return true
      if (i < 0 || i >= _entries.count) return true
      var again = Sys.touch && i == _sel            // a finger: one tap selects, the next one opens
      _sel = i
      if (again || k.name == "doubleclick") return key(Key.new_("", "enter", false, false, false))
    }
    return true
  }

  key(k) {
    if (_mode == "delete") {
      _mode = null
      if (k.char == "y" || k.char == "Y") {
        var e = selected
        if (_dir == "/" && ["silden", "efi", "src"].contains(e.name.trim())) {
          _message = "sildenOS needs that folder"
        } else {
          report(File.remove(path(e.name)), "Deleted for good: " + e.name)
          load(null)
        }
      }
      return true
    }
    if (_bin != null) return binKey(k)
    if (_mode != null) return k.isMouse || askKey(k)
    if (k.isMouse) return mouse(k)

    _message = ""
    var h = Screen.view.h - 5
    if (k.name == "up") {
      _sel = (_sel - 1).max(0)
    } else if (k.name == "down") {
      _sel = (_sel + 1).min(_entries.count - 1).max(0)
    } else if (k.name == "pageup") {
      _sel = (_sel - h).max(0)
    } else if (k.name == "pagedown") {
      _sel = (_sel + h).min(_entries.count - 1).max(0)
    } else if (k.name == "home") {
      _sel = 0
    } else if (k.name == "end") {
      _sel = (_entries.count - 1).max(0)
    } else if (k.name == "left" || k.name == "backspace") {
      up()
    } else if (k.name == "delete") {
      if (selected != null) discard(k.shift)
    } else if (k.char == "b" || k.char == "B") {
      _message = ""
      _binSel = 0
      _bin = File.trashList
    } else if (k.name == "enter" || k.name == "right") {
      var e = selected
      if (e == null) return true
      var p = path(e.name)
      if (e.isDir) {
        open(p)
      } else if (p.endsWith(".html") || p.endsWith(".htm")) {
        Sys.run("web \"%(p)\"")
      } else if (Screen.isPicture(p)) {
        Sys.run("web \"%(p)\"")
      } else if (p.endsWith(".mp3") || p.endsWith(".wav")) {
        _message = Sys.play(p)
      } else {
        Sys.edit(p)
      }
    } else if (k.name == "paste" || (k.ctrl && k.char == "v")) {
      paste()
    } else if (k.ctrl && k.char == "z") {
      undo()
    } else if (k.ctrl && k.char != "c" && k.char != "x") {
      return false
    } else if (k.char == "h" || k.char == "H") {
      open("/home")
    } else if (k.char == "n" || k.char == "N") {
      ask("folder", "")
    } else if (k.char == "t" || k.char == "T") {
      ask("file", "")
    } else if ((k.char == "r" || k.char == "R") && selected != null) {
      ask("rename", selected.name)
    } else if ((k.char == "c" || k.char == "C" || k.char == "x" || k.char == "X") && selected != null) {
      _clip = path(selected.name)
      _cutting = k.char == "x" || k.char == "X"
      _message = (_cutting ? "Cut " : "Copied ") + selected.name + ": Ctrl+V puts it in the folder you go to"
      if (!_cutting && !selected.isDir) Sys.copyPicture(_clip)
      _clipAt = Sys.clipNumber
    } else if (k.char == "v" || k.char == "V") {
      paste()
    } else {
      return false
    }
    return true
  }

  ask(mode, start) {
    _mode = mode
    _input = start
    _before = []
  }

  askKey(k) {
    if (k.name == "escape") {
      _mode = null
    } else if (k.name == "backspace") {
      if (_input.count > 0) change(_input.take(_input.count - 1).join())
    } else if (k.name == "paste") {
      change((_input + Sys.clipboard.split("\n")[0].trim().where {|c| !"/\\:*?\"<>|".contains(c) }.join()).take(100).join())
    } else if (k.ctrl && k.char == "z") {
      if (_before.count > 0) _input = _before.removeAt(-1)
    } else if (k.name == "enter") {
      var mode = _mode
      _mode = null
      if (_input == "" || _input.contains("/")) return true
      var p = path(_input)
      if (mode == "folder") {
        report(File.makeDir(p), "Folder made")
        _undo = ["new folder", Fn.new { File.list(p) != null && File.list(p).count == 0 && File.remove(p) }]
      } else if (File.exists(p) != 0) {
        _message = "That name is taken"
      } else if (mode == "file") {
        if (File.write(p, "")) {
          load(_input)
          Sys.edit(p)
          return true
        }
        report(false, "New file")
      } else {
        var old = path(selected.name)
        report(File.copy(old, p) && File.remove(old), "Renamed")
        _undo = ["rename", Fn.new { File.exists(old) == 0 && File.copy(p, old) && File.remove(p) }]
      }
      load(_input)
    } else if (k.isChar && !k.ctrl && !"\\:*?\"<>|".contains(k.char) && _input.count < 100) {
      change(_input + k.char)
    }
    return true
  }

  change(to) {
    _before.add(_input)
    _input = to
  }

  // takes back the last new folder, rename, copy or move (not a deletion: that is final)
  undo() {
    if (_undo == null) {
      _message = "Nothing to undo"
      return
    }
    report(_undo[1].call(), "Undone: " + _undo[0])
    _undo = null
    load(null)
  }

  paste() {
    if (Sys.hasPicture && (_clip == null || Sys.clipNumber > _clipAt)) {
      var c = Sys.time
      var start = "picture-" + c.date + "-" + c.clock.replace(":", "")
      var p = path(start + ".png")
      if (File.exists(p) != 0) p = path(start + "-2.png")
      var ok = Sys.savePicture(p)
      report(ok, "Saved the picture from the clipboard")
      if (ok) _undo = ["picture", Fn.new { File.remove(p) }]
      load(p.split("/")[-1])
      return
    }
    if (_clip == null) {
      _message = "Nothing to paste: C copies a file, X cuts it"
      return
    }
    var name = _clip.split("/")[-1]
    var target = path(name)
    if (File.exists(target) != 0) target = path("copy of " + name)
    var ok = File.copy(_clip, target) && (!_cutting || File.remove(_clip))
    report(ok, _cutting ? "Moved" : "Copied")
    var from = _clip
    if (ok) _undo = _cutting ? ["move", Fn.new { File.exists(from) == 0 && File.copy(target, from) && File.remove(target) }] : ["copy", Fn.new { File.remove(target) }]
    if (_cutting) _clip = null
    load(target.split("/")[-1])
  }
}

var files = Files.new()
Tabs.add("FILES", files)
Commands.add("files", "open the file manager, optionally in a folder") {|args|
  if (args.count > 0 && File.isDir(args[0])) files.open(args[0])
  Sys.goTab("FILES")
}
Session.onSleep { Session.set("files.dir", files.dir) }
