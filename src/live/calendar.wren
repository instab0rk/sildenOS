// The calendar (Start+C, or the clock in the top bar) and reminders. They are lines in /home/reminders.txt, which can be edited by hand:
//   2026-12-27 09:00 text     or     2026-12-27 09:00 every week text     (also day, month, year)
// When the time comes, a message comes up; what was due while the PC was off comes up after the start.
import "silden" for Screen, Sys, Color, Text, Term, File, Commands, Timer, Windows, Window, Input, Notes, Day

class Reminder {
  construct new(day, minute, every, text) {
    _day = day
    _minute = minute
    _every = every                                    // "", "day", "week", "month" or "year"
    _text = text
  }
  day { _day }
  minute { _minute }
  every { _every }
  text { _text }
  clock { "%((_minute / 60).floor):%(Text.two(_minute % 60))" }

  isOn(z) {
    if (z < _day || _every == "") return z == _day
    if (z == _day || _every == "day") return true
    if (_every == "week") return (z - _day) % 7 == 0
    var p = Day.parts(z)
    var q = Day.parts(_day)
    if (_every == "year" && p[1] != q[1]) return false
    return p[2] == q[2].min(Day.inMonth(p[0], p[1]))
  }
  line(z) {
    var p = Day.parts(z)
    return "%(p[0])-%(Text.two(p[1]))-%(Text.two(p[2])) %(Text.right(clock, 5).replace(" ", "0")) " + (_every == "" ? "" : "every %(_every) ") + _text
  }
  before(o) { _day < o.day || (_day == o.day && _minute < o.minute) }
}

// Reads what people write: "tomorrow 9:00 every week text", "27.12 text", "in 10 minutes text"
class Reader {
  construct new(text) { _s = text.trim() }
  rest { _s }
  // takes the word w from the front, if it is there
  word(w) {
    var l = Text.lower(_s)
    if (l != w && !l.startsWith(w + " ")) return false
    _s = _s[w.bytes.count..-1].trimStart()
    return true
  }
  first { _s.split(" ")[0] }
  skip(w) { _s = _s[w.bytes.count..-1].trimStart() }
  static digits(s, most) {                            // a number of 1 to most digits and nothing else, or null
    if (s == "" || s.bytes.count > most) return null
    for (b in s.bytes) {
      if (b < 48 || b > 57) return null
    }
    return Num.fromString(s)
  }
  time() {                                            // "9:30" as minutes, or null
    var w = first.split(":")
    if (w.count != 2 || w[1].count != 2) return null
    var h = Reader.digits(w[0], 2)
    var m = Reader.digits(w[1], 2)
    if (h == null || m == null || h > 23 || m > 59) return null
    skip(first)
    return h * 60 + m
  }
  every() {
    var was = _s
    if (word("every")) {
      for (u in ["day", "week", "month", "year"]) {
        if (word(u)) return u
      }
    }
    _s = was
    return ""
  }
  static valid(y, m, d) { y > 1970 && y < 3000 && m > 0 && m < 13 && d > 0 && d <= Day.inMonth(y, m) }
  // a date at the front: the day, null when there is none, or false when there is no such day
  date(today) {
    if (word("today")) return today
    if (word("tomorrow")) return today + 1
    for (i in 0..6) {
      if (word(Text.lower(Day.names[i]))) return today + (i - Day.weekday(today) + 6) % 7 + 1
    }
    var w = first
    var p = w.split("-")
    var y = null
    var m = null
    var d = null
    if (p.count == 3 && p[0].count == 4) {
      y = Reader.digits(p[0], 4)
      m = Reader.digits(p[1], 2)
      d = Reader.digits(p[2], 2)
    } else {
      p = w.split(".")
      if (p.count == 2 || p.count == 3) {
        d = Reader.digits(p[0], 2)
        m = Reader.digits(p[1], 2)
        y = p.count == 3 && p[2] != "" ? Reader.digits(p[2], 4) : 0
      }
    }
    if (y == null || m == null || d == null) return null
    if (y == 0) {
      y = Day.parts(today)[0]
      if (Reader.valid(y, m, d) && Day.number(y, m, d) < today) y = y + 1
    }
    if (!Reader.valid(y, m, d)) return false
    skip(w)
    return Day.number(y, m, d)
  }
}

class Reminders {
  static path { "/home/reminders.txt" }
  static now {                                        // minutes since 1970
    var t = Sys.time
    return Day.number(t.year, t.month, t.day) * 1440 + t.hour * 60 + t.minute
  }
  static all { __all == null ? load() : __all }
  static load() {
    __all = []
    var text = File.read(path)
    if (text != null) {
      for (line in text.replace("\r", "").split("\n")) {
        var r = Reader.new(line)
        if (r.first.split("-").count != 3) continue
        var day = r.date(0)
        if (!(day is Num)) continue
        var at = r.time()
        var every = r.every()
        if (__all.count < 500) __all.add(Reminder.new(day, at == null ? 540 : at, every, r.rest))
      }
    }
    return sort_()
  }
  static sort_() { __all = __all.sort {|a, b| a.before(b) } }
  static save() {
    sort_()
    var old = Day.today - 60
    var out = ""
    for (r in __all) {
      if (r.every != "" || r.day >= old) out = out + r.line(r.day) + "\n"
    }
    return File.write(path, out)
  }
  static on(z) { all.where {|r| r.isOn(z) }.toList }
  static add(r) {
    load()
    __all.add(r)
    if (!save()) return false
    Sys.log("reminder: %(r.clock) %(r.text)")
    return true
  }
  static drop(r) {
    __all = __all.where {|x| x != r }.toList
    return save()
  }
  // a reminder from what somebody wrote, or null. day: when they say no date; fixed: that day was chosen in the calendar
  static understand(text, day, fixed) {
    var r = Reader.new(text)
    var time = Sys.time
    var today = Day.today
    var now = time.hour * 60 + time.minute
    var at = null
    var every = ""
    var got = fixed
    if (r.word("in")) {
      var n = Reader.digits(r.first, 4)
      if (n == null) return null
      r.skip(r.first)
      var unit = r.first == "" ? "" : Text.lower(r.first)[0]
      var size = { "m": 1, "h": 60, "d": 1440, "w": 10080 }[unit]
      if (size == null) return null
      r.skip(r.first)
      n = today * 1440 + now + n * size
      day = (n / 1440).floor
      at = n % 1440
      got = true
    } else {
      for (i in 1..3) {                               // the day, the time and "every", in any order
        var t = at == null ? r.time() : null
        if (t != null) {
          at = t
          continue
        }
        var e = every == "" ? r.every() : ""
        if (e != "") {
          every = e
          continue
        }
        if (got) break
        r.word("on")
        var d = r.date(today)
        if (d == false) return null
        if (d == null) break
        day = d
        got = true
      }
    }
    if (r.rest == "") return null
    var minute = at == null ? 540 : at
    if (!got && minute <= now) day = today + 1
    return Reminder.new(day, minute, every, Text.cut(r.rest, 150))
  }

  // every three seconds: is it time?
  static tick() {
    var t = now
    if (__last == null) {
      var f = File.read("/silden/reminders.last")
      __last = f == null ? null : Num.fromString(f.trim())
      if (__last == null || __last > t) __last = t - 1
    }
    if (t <= __last) {
      if (__last - t > 2) __last = t                  // the clock was put back
      return
    }
    var from = __last.max(t - 40 * 1440)
    __last = t
    load()
    if (__all.count == 0) return
    var today = (t / 1440).floor
    for (r in __all) {
      var d = today
      while (d >= (from / 1440).floor) {              // only the newest one of those that repeat
        var due = d * 1440 + r.minute
        if (r.isOn(d) && due > from && due <= t) {
          var p = Day.parts(d)
          var late = t - due <= 2 ? "" : (d == today ? "At %(r.clock): " : "%(p[2]) %(Day.months[p[1] - 1]), %(r.clock): ")
          Notes.send(Color.bad, "calendar", "Reminder", late + r.text)
          break
        }
        d = d - 1
      }
    }
    if (!Sys.readonly) File.write("/silden/reminders.last", "%(t)\n")
  }
}

class Calendar is Window {
  construct new() {
    super()
    _input = Input.new(150)
  }
  open(text) {
    Reminders.load()
    _day = Day.today
    _sel = 0
    _asking = false
    _note = ""
    Sys.log("menu: calendar")
  }
  ask() {
    _asking = true
    _input.text = ""
    _note = ""
  }
  go(d) {
    _day = _day + d
    _sel = 0
  }
  months(k) {
    var p = Day.parts(_day)
    var n = p[0] * 12 + p[1] - 1 + k
    var y = (n / 12).floor
    var m = n % 12 + 1
    if (y > 1970 && y < 2999) _day = Day.number(y, m, p[2].min(Day.inMonth(y, m)))
    _sel = 0
  }

  draw(view) {
    var w = Screen.cols < 78 ? Screen.cols - 2 : 76
    var h = 16
    var node = Color.node
    var r = frame((Screen.cols - w) / 2, (Screen.rows - h) / 2, w, h, "CALENDAR")
    var x = r.x + 2
    var p = Day.parts(_day)
    var today = Day.today
    var title = "%(Day.months[p[1] - 1]) %(p[0])"
    Screen.text(x, r.y + 2, Color.hi, node, "◄")
    Screen.text(x + 28, r.y + 2, Color.hi, node, "►")
    Screen.text(x + 4 + ((23 - title.count) / 2).floor, r.y + 2, Color.hi, node, title)
    Screen.text(x, r.y + 4, Color.sub, node, "wk   Mo  Tu  We  Th  Fr  Sa  Su")
    var first = Day.number(p[0], p[1], 1)
    var z = first - Day.weekday(first)
    for (i in 0..41) {
      var y = r.y + 5 + (i / 7).floor
      var q = Day.parts(z)
      var on = z == _day
      if (i % 7 == 0) Screen.text(x, y, Color.line, node, Text.right("%(Day.week(z))", 2))
      var c = on ? Color.back : (z == today ? Color.hi : (q[1] != p[1] ? Color.line : (i % 7 == 6 ? Color.gw : Color.text)))
      var e = Screen.text(x + 4 + i % 7 * 4, y, c, on ? Color.text : node, Text.right("%(q[2])", 3))
      if (Reminders.all.any {|a| a.isOn(z) }) Screen.put(e, y, "•", Color.ok, node)
      z = z + 1
    }

    x = r.x + 36
    w = w - 38
    for (i in 1...h - 1) Screen.put(x - 2, r.y + i, "│", Color.line, node)
    Screen.text(x, r.y + 2, Color.hi, node, "%(Day.names[Day.weekday(_day)]) %(p[2]) %(Day.months[p[1] - 1])" + (_day == today ? Color.ink(Color.sub) + "  today" : ""))
    var list = Reminders.on(_day)
    _sel = _sel.min(list.count - 1).max(0)
    if (list.count == 0) Screen.text(x, r.y + 4, Color.sub, node, "Nothing yet. N makes a reminder")
    var top = (_sel - 6).max(0)
    for (i in 0...(list.count - top).min(7)) {
      var on = top + i == _sel
      var a = list[top + i]
      Screen.fill(x, r.y + 4 + i, w, 1, " ", Color.text, on ? Color.input : node)
      Screen.text(x, r.y + 4 + i, on ? Color.hi : Color.text, on ? Color.input : node, Text.cut(Text.right(a.clock, 5) + "  " + a.text + (a.every == "" ? "" : " (repeats)"), w))
    }
    if (_asking) {
      Screen.text(x, r.y + h - 5, Color.sub, node, "Time and text, such as 18:30 dinner")
      Screen.fill(x, r.y + h - 4, w, 1, " ", Color.hi, Color.input)
      Screen.text(x, r.y + h - 4, Color.hi, Color.input, Text.tail(_input.text, w - 3) + "_")
    }
    Screen.text(x, r.y + h - 3, Color.gw, node, Text.cut(_note, w))
    Screen.text(r.x + 2, r.y + h - 2, Color.sub, node, _asking ? "Enter keeps it  Esc stops" : "Arrows, PgUp PgDn, Home: today")
    if (!_asking) Screen.text(x, r.y + h - 2, Color.sub, node, Text.cut("N new  D delete  Tab next  Esc closes", w))
  }

  click(double) {
    if (!hit) return false
    var x = Sys.mouseX - rect.x - 2
    var y = Sys.mouseY - rect.y
    _note = ""
    if (y == 2 && x < 3) {
      months(-1)
    } else if (y == 2 && x > 25 && x < 31) {
      months(1)
    } else if (y >= 5 && y < 11 && x >= 4 && x < 32) {
      var p = Day.parts(_day)
      var first = Day.number(p[0], p[1], 1)
      _day = first - Day.weekday(first) + (y - 5) * 7 + ((x - 4) / 4).floor
      _sel = 0
      _asking = false
      if (double) ask()
    } else if (x > 33 && y >= 4 && y < 11) {
      if (y - 4 < Reminders.on(_day).count) _sel = y - 4 else ask()
    }
    return true
  }
  key(k) {
    if (k.name == "click" || k.name == "doubleclick") return click(k.name == "doubleclick")
    if (_asking) {
      if (k.name == "escape") {
        _asking = false
        _note = ""
      } else if (k.name == "enter") {
        var r = Reminders.understand(_input.text, _day, true)
        if (r == null) {
          _note = "Please also write what it is about"
        } else if (!Reminders.add(r)) {
          _note = "It could not be saved"
        } else {
          _day = r.day
          _asking = false
          _note = "Kept"
        }
      } else if (_input.key(k)) {
        _note = ""
      }
      return !(k.ctrl && k.char == "c")
    }
    if (k.ctrl) return false
    _note = ""
    var c = Text.lower(k.char)
    var list = Reminders.on(_day)
    var days = { "left": -1, "right": 1, "up": -7, "down": 7 }[k.name]
    if (days != null) {
      go(days)
    } else if (k.name == "pageup" || k.name == "wheelup") {
      months(-1)
    } else if (k.name == "pagedown" || k.name == "wheeldown") {
      months(1)
    } else if (k.name == "home") {
      go(Day.today - _day)
    } else if (k.name == "tab") {
      if (list.count > 0) _sel = (_sel + 1) % list.count
    } else if (c == "n" || k.name == "enter") {
      ask()
    } else if (c == "d" || k.name == "delete") {
      if (_sel < list.count) _note = Reminders.drop(list[_sel]) ? "Deleted" : "It could not be saved"
    } else {
      return false
    }
    return true
  }
}

Windows.add("calendar", Calendar.new())
Timer.every(3000) { Reminders.tick() }
Commands.add("calendar", "the calendar with your reminders") {|args| Windows.open("calendar") }
Commands.add("remind", "reminders: remind 18:30 dinner, remind friday 9:00 every week meeting") {|args|
  var now = Reminders.now
  if (args.count == 0) {
    var none = true
    var i = 0
    for (r in Reminders.load()) {
      i = i + 1
      var d = r.day
      if (r.every != "") {                            // the next time
        d = d.max((now / 1440).floor)
        while (!r.isOn(d) || d * 1440 + r.minute <= now) d = d + 1
      } else if (d * 1440 + r.minute <= now) {
        continue
      }
      none = false
      Term.print(Color.ink(Color.hi) + Text.right("%(i)", 3) + Color.ink(Color.text) + "  " + r.line(d))
    }
    if (none) Term.print("No reminders. " + Color.ink(Color.sub) + "remind 18:30 dinner   remind tomorrow 9:00 call home   remind in 10 minutes tea   remind 24.12 every year presents" + Color.ink(Color.text))
    return
  }
  if (args.count == 2 && args[0] == "delete") {
    var n = Num.fromString(args[1])
    var all = Reminders.load()
    if (n == null || !n.isInteger || n < 1 || n > all.count) {
      Term.print("There is no reminder %(args[1]).")
    } else {
      Term.print("Deleted: %(all[n - 1].text)")
      Reminders.drop(all[n - 1])
    }
    return
  }
  var r = Reminders.understand(args.join(" "), Day.today, false)
  if (r == null) {
    Term.print("When, and what? For example: remind 18:30 dinner, remind friday 9:00 every week meeting, remind in 2 hours call home")
  } else if (!Reminders.add(r)) {
    Term.print(Color.ink(Color.bad) + "It could not be saved." + Color.ink(Color.text))
  } else {
    Term.print("I will remind you: " + Color.ink(Color.hi) + r.line(r.day) + Color.ink(Color.text) + ", " + Day.names[Day.weekday(r.day)])
  }
}
