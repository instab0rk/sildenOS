// The SildenOS interface: title bar, tabs, LIVE_STATS and the status line.
// Save this file and the screen changes at once. If it stops with an error, the built-in one takes over.
import "silden" for Screen, Sys, Color, Rect, Text, Tabs, Interface

class UI {
  construct new() {}

  draw() {
    var cols = Screen.cols
    var rows = Screen.rows
    var tabs = Sys.tabs
    var active = Sys.tab
    var side = (cols >= 120 && active != "EDITOR" && active != "WEB") ? (Tabs.panel > 0 ? Tabs.panel : 36) : 0

    // title bar
    Screen.fill(0, 0, cols, 1, " ", Color.text, Color.node)
    Screen.text(1, 0, Color.hi, Color.node, "SILDEN_OS " + Color.ink(Color.sub) + "//" + Color.ink(Color.text) + " %(Sys.user)@sildenOS")
    Screen.text(cols - 20, 0, Color.text, Color.node, Sys.time.toString)
    var heat = Sys.temperature                           // null without a sensor
    if (heat != null) Screen.text(cols - 40, 0, heat >= 90 ? Color.bad : (heat >= 70 ? Color.gw : Color.text), Color.node, Text.right("%(heat)", 3) + "°C")
    var bat = Sys.battery                                // null on a PC without a battery
    if (bat != null) {
      var c = bat.low ? Color.bad : (bat.charging ? Color.ok : (bat.percent <= 25 ? Color.gw : Color.text))
      Screen.text(cols - 33, 0, c, Color.node, "BAT " + Text.right("%(bat.percent)\%", 4) + (bat.charging ? " ↑" : (bat.onMains ? "" : " ↓")))
    }

    // tabs
    Screen.fill(0, 1, cols, 1, " ", Color.text, Color.back)
    var x = 1
    for (i in 0...tabs.count) {
      var on = tabs[i] == active
      var start = x
      x = Screen.text(x, 1, on ? Color.back : Color.sub, on ? Color.text : Color.back, "[ F%(i + 1) %(tabs[i]) ]") + 1
      if (i < 12) Screen.hotspot(start, 1, x - start, 1, "f%(i + 1)")   // clicking a tab name switches to it
    }

    // the frame the active tab draws in
    var main = Rect.new(0, 2, cols - side, rows - 3)
    Screen.box(main, Color.line, active)
    Screen.view = main.inner
    if (side > 0 && Tabs.panel == 0) stats(Rect.new(cols - side, 2, side, rows - 3))   // a program may have something of its own there

    // status line with a blinking cursor
    Screen.fill(0, rows - 1, cols, 1, " ", Color.text, Color.node)
    var end = Screen.text(1, rows - 1, Sys.statusColor, Color.node, Text.cut(Sys.statusText, cols - 44))
    if (Sys.cursorShown) Screen.put(end + 1, rows - 1, "_", Color.text, Color.node)
    Screen.text(cols - 40, rows - 1, Color.sub, Color.node, "F1-F%(tabs.count) or Start+Shift+←→ tabs  F12 theme")
  }

  row(x, y, label, color, value) {
    Screen.text(x, y, Color.sub, Text.left(label, 9))
    Screen.text(x + 10, y, color, Text.cut(value, 22))
  }

  // a meter made of blocks, red above 85 %
  meter(x, y, w, percent) {
    var filled = (w * percent / 100).floor.min(w)
    for (i in 0...w) {
      var on = i < filled
      Screen.put(x + i, y, on ? "█" : "░", on ? (percent > 85 ? Color.bad : Color.ok) : Color.unk, Color.back)
    }
  }

  stats(r) {
    var x = r.x + 2
    var y = r.y + 2
    var w = r.w - 4
    Screen.clear(r)
    Screen.box(r, Color.line, "LIVE_STATS")

    var source = Sys.readonly ? "read-only disc" : (Sys.dirty ? "unsaved changes" : "clean")
    var sourceColor = Sys.readonly ? Color.sub : (Sys.dirty ? Color.gw : Color.ok)
    var up = (Sys.ticks / 1000).floor
    var net = Sys.network
    row(x, y, "HOST", Color.pc, "%(Sys.user)@sildenOS")
    row(x, y + 1, "SNAPSHOT", Color.hi, Sys.snapshot)
    row(x, y + 2, "SOURCE", sourceColor, source)
    row(x, y + 3, "LIVE", Color.text, "%(Sys.modules) loaded")
    row(x, y + 4, "UPTIME", Color.text, "%((up / 86400).floor)d %(Text.two((up / 3600).floor % 24)):%(Text.two((up / 60).floor % 60)):%(Text.two(up % 60))")
    row(x, y + 5, "NETWORK", "0123456789".contains(net[0]) ? Color.ok : Color.sub, net)
    var wall = Sys.firewall
    row(x, y + 6, "FIREWALL", wall == "OFF" ? Color.bad : Color.ok, wall)

    // processor: load now, the last minute as a graph, and the name
    y = y + 8
    var load = Sys.cpuUsage
    Screen.text(x, y, Color.sub, "CPU     " + Color.ink(load > 85 ? Color.bad : Color.text) + Text.right("%(load)\%", 4) + Color.ink(Color.sub) + "  %(Sys.cpusBusy) of %(Sys.cpus) threads")
    var history = Sys.cpuHistory(w)
    var levels = [" ", "▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"]
    for (i in 0...history.count) {
      var v = history[i]
      Screen.put(x + w - history.count + i, y + 1, levels[((v * 8 + 50) / 100).floor], v > 85 ? Color.bad : Color.ok, Color.back)
    }
    Screen.text(x, y + 2, Color.sub, Text.cut(Sys.cpu, w))

    y = y + 4
    var mb = 1048576
    Screen.text(x, y, Color.sub, "MEMORY  " + Color.ink(Color.text) + "%((Sys.memUsed / mb).floor) / %((Sys.memTotal / mb).floor) MB")
    meter(x, y + 1, w, Sys.memTotal > 0 ? (Sys.memUsed * 100 / Sys.memTotal).floor : 0)
    y = y + 3
    var used = Sys.diskTotal - Sys.diskFree
    Screen.text(x, y, Color.sub, "DISK    " + Color.ink(Color.text) + "%((used / mb).floor) / %((Sys.diskTotal / mb).floor) MB")
    meter(x, y + 1, w, Sys.diskTotal > 0 ? (used * 100 / Sys.diskTotal).floor : 0)

    y = y + 3
    row(x, y, "SCREEN", Color.text, "%(Screen.width)x%(Screen.height)")
    row(x, y + 1, "TEXT", Color.text, "%(Screen.cols)x%(Screen.rows)")
    row(x, y + 2, "THEME", Color.text, Sys.theme)
    row(x, y + 3, "KEYBOARD", Color.text, Sys.keymap)
    y = y + 4
    var heat = Sys.temperature
    if (heat != null) {
      var fan = Sys.fanSpeed
      row(x, y, "TEMP", heat >= 90 ? Color.bad : (heat >= 70 ? Color.gw : Color.text), "%(heat)°C" + (fan == null ? "" : "  fan %(fan)"))
      y = y + 1
    }
    var bat = Sys.battery
    if (bat != null) {
      var m = bat.minutes
      var info = m >= 0 ? "%(bat.percent)\% " + (bat.charging ? "full in " : "left ") + "%((m / 60).floor):%(Text.two(m % 60))" :
                          "%(bat.percent)\% " + (bat.charging ? "charging" : (bat.onMains ? "on mains" : "on battery"))
      row(x, y, "BATTERY", bat.low ? Color.bad : (bat.charging ? Color.ok : Color.text), info)
    }
  }
}

Interface.set(UI.new())
