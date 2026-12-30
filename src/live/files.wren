// FILES tab: a file manager with a preview on the right. Your own files belong in /home.
import "silden" for Screen, Sys, Color, Rect, Text, File, Tabs, Commands, Session, Key, Popup, Jobs, Drives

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
    _seen = null        // [which file, what the preview needs of it]: a drive is not asked again and again
    _jobs = Jobs.count  // work in the background that has ended already
    _after = null       // what Ctrl+Z does about the one that is going on
    load(null)
  }

  dir { _dir }

  path(name) { _dir == "/" ? "/" + name : _dir + "/" + name }

  load(keep) {
    _entries = File.list(_dir)
    if (_entries == null) {                          // gone: a drive that was pulled out, or deleted elsewhere
      while (_dir != "/" && !File.isDir(_dir)) _dir = _dir.count > 1 && _dir.split("/").count > 2 ? _dir.split("/")[0...-1].join("/") : "/"
      if (_dir == "/") _dir = "/home"
      _entries = File.list(_dir)
      if (_entries == null) _entries = []
    }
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

  // the folder of a file, with that one chosen
  show(file) {
    var parts = file.split("/")
    if (parts.count > 1) {
      open(parts.count == 2 ? "/" : parts[0...-1].join("/"))
      load(parts[-1])
    } else {
      load(file)
    }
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

  // where the drives themselves stand in a list
  shelf { _dir == "/usb" || _dir == "/drives" }

  // the USB drive we are on, or null
  drive {
    if (!_dir.startsWith("/usb/")) return null
    var name = _dir.split("/")[2]
    for (d in Drives.list) if (Text.lower(d[0]) == Text.lower(name)) return d
    return null
  }

  // work in the background has ended: show what it made
  ended() {
    _jobs = Jobs.count
    var l = Jobs.last
    _message = l[1]
    var made = l[2]
    if (l[0] && _after != null && !Jobs.busy) {
      var back = _after[1]
      _undo = [_after[0], Fn.new { back.call(made) }]
    }
    if (!Jobs.busy) _after = null
    var parts = made.split("/")
    load(made != "" && parts[0...-1].join("/") == _dir ? parts[-1] : (selected == null ? null : selected.name))
  }
  // a: what Ctrl+Z says and does, with what was made
  start(ok, a) {
    _message = ok ? "" : "Too much is waiting already"
    if (ok) _after = a
    if (ok) _undo = null
  }

  selected { _entries.count > 0 ? _entries[_sel] : null }

  // lines for the list. In a narrow, high window the preview is below it
  below(v) { v.w <= 100 && v.h >= 36 }
  lines(v) { below(v) ? ((v.h - 5) * 0.45).floor : v.h - 5 }

  draw(v) {
    if (_bin != null) return binDraw(v)
    if (Jobs.count != _jobs) ended()
    if (_mode == null && Sys.ticks - _checked > 2000) load(selected == null ? null : selected.name)   // notice changes made elsewhere
    var listWidth = v.w > 100 ? (v.w / 2).floor : v.w
    var nameWidth = listWidth - 34
    var h = lines(v)
    Screen.clear(v)
    var d = drive
    Screen.text(v.x + 1, v.y, Color.hi, _dir + (d == null || d[2] < 0 ? "" : Color.ink(Color.sub) + "   %(Text.size(d[2])) free of %(Text.size(d[1]))" + (d[4] ? ", read-only" : "")))
    if (_clip != null) Screen.text(v.x + listWidth - 32, v.y, Color.gw, (_cutting ? "moving: " : "copying: ") + Text.cut(_clip.split("/")[-1], 22))
    Screen.text(v.x + 1, v.y + 1, Color.sub, "  " + Text.left("NAME", nameWidth) + " " + Text.right("SIZE", 9) + "  CHANGED")
    if (_sel < _top) _top = _sel
    if (_sel >= _top + h) _top = _sel - h + 1
    if (_entries.count == 0) Screen.text(v.x + 3, v.y + 3, Color.sub, _dir == "/usb" ? "No USB drive is plugged in" : _dir == "/drives" ? "No drive in this PC was added yet. The command drives shows them" : "empty")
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
      Screen.text(v.x + 1, y, Color.gw, Jobs.busy ? Jobs.line + Color.ink(Color.sub) + "  Esc stops it" : _message)
    }
    var keys = [["Enter", "open"], ["Backspace", "up"], ["M", "menu"], ["N", "folder"], ["T", "text file"], ["R", "rename"], ["C", "copy"], ["X", "cut"], ["V", "paste"], ["Del", "delete"], ["^Z", "undo"], ["B", "trash"], ["H", "home"], ["U", "USB"]]
    var x = v.x + 1
    for (k in keys) {                                  // as many as there is room for; the menu (M, or a right-click) has all of them
      if (x + k[0].count + k[1].count + 1 > v.x + v.w) break
      x = Screen.text(x, y + 1, Color.sub, Color.ink(Color.hi) + k[0] + Color.ink(Color.sub) + " " + k[1]) + 2
    }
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
      var id = p + " %(_checked)"
      if (_seen == null || _seen[0] != id) _seen = [id, File.list(p)]
      var inside = _seen[1]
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
    var id = "%(p) %(e.size) %(e.changed)"
    var zip = isZip(e)
    if (_seen == null || _seen[0] != id) _seen = [id, zip ? Jobs.zipList(p, 200) : (e.size < 4194304 ? File.read(p, 6000) : null)]
    var data = _seen[1]
    if (zip) return zipDraw(r, data)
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

  isZip(e) { !e.isDir && Text.lower(e.name).endsWith(".zip") }

  // what is in a zip file
  zipDraw(r, list) {
    if (list.startsWith("!")) {
      Screen.text(r.x, r.y, Color.sub, Text.cut("This zip file cannot be opened: " + list[1..-1], r.w - 1))
      return
    }
    var lines = list.split("\n")
    var head = lines[0].split("\t")
    Screen.text(r.x, r.y, Color.sub, Text.cut("%(head[0]) in it, %(Text.size(Num.fromString(head[1]))) unpacked" + (head[2] == "1" ? ", with a password" : ". Enter unpacks it"), r.w - 1))
    for (i in 1...(lines.count - 1).min(r.h - 1)) {
      var f = lines[i].split("\t")
      var dir = f[1].endsWith("/")
      Screen.text(r.x, r.y + 1 + i, dir ? Color.pc : Color.text, Text.left(f[1], r.w - 11) + Text.right(dir ? "" : Text.size(Num.fromString(f[0])), 9))
    }
  }

  readOnly { Jobs.readOnly(_dir) }
  report(ok, what) { _message = ok ? what : (readOnly ? (_dir.startsWith("/usb") || _dir.startsWith("/drives") ? "This drive can only be read" : "Read-only disc: install sildenOS first") : what + " failed") }

  // ---- the menu: right mouse button, a finger that rests, or M ----
  menu(x, y, on) {
    var e = on ? selected : null
    var items = []
    var press = Fn.new {|name| Fn.new { key(Key.new_(name.count == 1 ? name : "", name.count == 1 ? "" : name, false, false, false)) } }
    if (e != null) {
      var p = path(e.name)
      items.add([Text.cut(e.name, 36), null])
      if (isZip(e)) {
        items.add(["Unpack into a folder", Fn.new { unpack(true) }])
        items.add(["Unpack here", Fn.new { unpack(false) }])
      } else {
        items.add(["Open", press.call("enter")])
      }
      if (!e.isDir && !isZip(e)) items.add(["Open in the editor", Fn.new { Sys.edit(p) }])
      items.add(null)
      if (_dir == "/usb") {
        items.add(["Eject", Fn.new { eject(e.name) }])
      } else if (!shelf) {
        items.add(["Copy", press.call("c")])
        items.add(["Cut", press.call("x")])
      }
      if (!shelf && _dir != "/" && !isZip(e)) items.add(["Pack as a zip file", Fn.new { pack() }])
      if (!shelf) {
        items.add(null)
        items.add(["Rename ...", press.call("r")])
        items.add([_dir.startsWith("/home") || _dir.startsWith("/src") ? "Into the trash" : "Delete ...", press.call("delete")])
      }
      items.add(null)
    }
    if (!shelf) {
      if (_clip != null || Sys.hasPicture) items.add(["Paste" + (_clip == null ? " the picture" : ""), Fn.new { paste() }])
      items.add(["New folder ...", press.call("n")])
      items.add(["New text file ...", press.call("t")])
      items.add(null)
    }
    if (drive != null) {
      var name = drive[0]
      items.add(["Eject " + name, Fn.new { eject(name) }])
    }
    if (_dir != "/usb") items.add(["USB drives", press.call("u")])
    if (_dir != "/drives") items.add(["Drives in this PC", Fn.new { open("/drives") }])
    items.add(["Trash", press.call("b")])
    if (_undo != null) items.add(["Undo: " + _undo[0], Fn.new { undo() }])
    Popup.show(items, x, y)
  }

  unpack(folder) {
    var p = path(selected.name)
    if (readOnly) return report(false, "")
    if (folder) {
      start(Jobs.unzip(p, Jobs.zipFolder(p)), ["unpacking", Fn.new {|made| File.remove(made) }])
    } else {
      start(Jobs.unzip(p, _dir), null)
    }
  }
  pack() {
    var p = path(selected.name)
    if (readOnly) return report(false, "")
    start(Jobs.zip(p, p + ".zip"), ["packing", Fn.new {|made| File.remove(made) }])
  }
  eject(name) {
    if (Jobs.busy) {
      _message = "Files are still being copied. Wait until that is done"
      return
    }
    if (_dir.startsWith("/usb/")) open("/usb")
    var wrong = Drives.eject(name)
    _message = wrong == null ? "%(name) can be pulled out" : "%(name): %(wrong)"
    load(null)
  }

  // the mouse: click a row to select it, double-click to open it; the wheel or two fingers scroll the list
  mouse(k) {
    var v = Screen.view
    if (k.name == "wheelup" || k.name == "wheeldown") {      // the list moves; the selected line stays in sight
      var h = lines(v)
      _top = (_top + (k.name == "wheelup" ? -Sys.scrollLines : Sys.scrollLines)).min(_entries.count - h).max(0)
      _sel = _sel.max(_top).min(_top + h - 1).min(_entries.count - 1).max(0)
    } else if (k.name == "rightclick" || k.name == "hold") {
      var listWidth = v.w > 100 ? (v.w / 2).floor : v.w
      var row = Sys.mouseY - (v.y + 2)
      var on = Sys.mouseX >= v.x && Sys.mouseX < v.x + listWidth && row >= 0 && row < lines(v) && _top + row < _entries.count
      if (on) _sel = _top + row
      menu(Sys.mouseX + 1, Sys.mouseY, on)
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
      } else if (isZip(e)) {
        unpack(true)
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
    } else if (k.name == "escape" && Jobs.busy) {
      Jobs.stop()
    } else if (k.char == "u" || k.char == "U") {
      open("/usb")
      if (_entries.count == 1) open("/usb/" + _entries[0].name)
    } else if (k.char == "m" || k.char == "M") {
      var v = Screen.view
      menu(v.x + 12, v.y + 3 + _sel - _top, selected != null)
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
      } else if (File.exists(p) != 0 && (mode != "rename" || Text.lower(_input) != Text.lower(selected.name))) {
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
        report(File.rename(old, p), "Renamed")
        _undo = ["rename", Fn.new { File.rename(p, old) }]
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
    if (readOnly) return report(false, "")
    // to and from a drive, whole folders and large files: in the background
    var from = _clip
    var size = 0
    for (e in File.list(from.split("/").count > 2 ? from.split("/")[0...-1].join("/") : "/") || []) if (e.name == name) size = e.size
    if (from.startsWith("/usb/") || from.startsWith("/drives/") || target.startsWith("/drives/") || target.startsWith("/usb/") || File.isDir(from) || size > 32000000) {
      if (_cutting && target == from) return
      start(Jobs.copy(from, target, _cutting), _cutting ? ["move", Fn.new {|made| File.exists(from) == 0 && Jobs.copy(made, from, true) }] : ["copy", Fn.new {|made| File.remove(made) }])
      if (_cutting) _clip = null
      return
    }
    if (File.exists(target) != 0) target = path("copy of " + name)
    var ok = File.copy(_clip, target) && (!_cutting || File.remove(_clip))
    report(ok, _cutting ? "Moved" : "Copied")
    if (ok) _undo = _cutting ? ["move", Fn.new { File.exists(from) == 0 && File.copy(target, from) && File.remove(target) }] : ["copy", Fn.new { File.remove(target) }]
    if (_cutting) _clip = null
    load(target.split("/")[-1])
  }
}

var files = Files.new()
Tabs.add("FILES", files)
Commands.add("files", "open the file manager, optionally in a folder") {|args|
  if (args.count > 0 && File.isDir(args[0])) files.open(args[0])
  if (args.count > 0 && File.exists(args[0]) == 1) files.show(args[0])
  Sys.goTab("FILES")
}
Session.onSleep { Session.set("files.dir", files.dir) }
