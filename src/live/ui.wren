// The SildenOS interface: top bar, LIVE_STATS and the status line. The first tab is the desktop: only terminals, as tiles.
// The search window (Start+Space) comes on top of it: src/kernel/spot.c.
// Save this file and the screen changes at once. If it stops with an error, the built-in one takes over.
import "silden" for Screen, Sys, Color, Rect, Text, Tabs, Interface

class UI {
  construct new() {}

  draw() {
    var cols = Screen.cols
    var rows = Screen.rows
    var active = Sys.tab
    var desktop = active == "TERMINAL"
    var side = (cols >= 120 && !desktop && active != "EDITOR" && active != "WEB") ? (Tabs.panel > 0 ? Tabs.panel : 36) : 0

    // top bar: who, then from the right: power, quick settings, time, battery, heat, memory, processor, network. A click on a part opens its menu (src/kernel/menu.c)
    var right = cols - 6
    Screen.fill(0, 0, cols, 1, " ", Color.text, Color.node)
    Screen.hotspot(0, 0, cols, 1, "bar")                 // what comes later lies on top
    Screen.text(right + 4, 0, Color.hi, Color.node, "⏻")
    Screen.hotspot(right + 3, 0, 3, 1, "power")
    Screen.text(right + 1, 0, Color.hi, Color.node, "≡")
    Screen.hotspot(right - 1, 0, 4, 1, "quick")
    Screen.text(right - 22, 0, Color.text, Color.node, Sys.time.toString)
    if (Sys.unread > 0) Screen.put(right - 2, 0, "•", Color.gw, Color.node)   // there are notifications: the clock's menu has them
    Screen.hotspot(right - 22, 0, 21, 1, "clock")
    var heat = Sys.temperature                           // null without a sensor
    if (heat != null) {
      Screen.text(right - 40, 0, heat >= 90 ? Color.bad : (heat >= 70 ? Color.gw : Color.text), Color.node, Text.right("%(heat)", 3) + "°C")
      Screen.hotspot(right - 40, 0, 6, 1, "heat")
    }
    var bat = Sys.battery                                // null on a PC without a battery
    if (bat != null) {
      var c = bat.low ? Color.bad : (bat.charging ? Color.ok : (bat.percent <= 25 ? Color.gw : Color.text))
      Screen.text(right - 33, 0, c, Color.node, "BAT " + Text.right("%(bat.percent)\%", 4) + (bat.charging ? " ↑" : (bat.onMains ? "" : " ↓")))
      Screen.hotspot(right - 33, 0, 11, 1, "battery")
    }

    var end = right - 42
    if (cols >= 110) {
      var mem = Sys.memTotal > 0 ? (Sys.memUsed * 100 / Sys.memTotal).floor : 0
      var cpu = Sys.cpuUsage
      Screen.text(end - 9, 0, Color.sub, Color.node, "MEM " + Color.ink(mem > 85 ? Color.bad : Color.text) + Text.right("%(mem)\%", 4))
      Screen.text(end - 19, 0, Color.sub, Color.node, "CPU " + Color.ink(cpu > 85 ? Color.bad : Color.text) + Text.right("%(cpu)\%", 4))
      end = end - 19
      Screen.hotspot(end, 0, 18, 1, "load")
      var vol = Sys.volume                               // null without sound, -1 muted
      if (vol != null) {
        end = end - 9
        Screen.text(end, 0, Color.sub, Color.node, "VOL " + Color.ink(vol < 0 ? Color.gw : Color.text) + (vol < 0 ? "off" : Text.right("%(vol)", 3)))
        Screen.hotspot(end, 0, 8, 1, "quick")
      }
    }
    var from = end
    var link = Sys.link
    if (link[2] >= 0) {                                  // Wi-Fi: how strong the signal is
      end = end - 5
      for (i in 0..3) Screen.put(end + i, 0, "▂▄▆▇"[i * 3], link[2] > i * 25 ? Color.ok : Color.line, Color.node)
    }
    var name = Text.cut(link[1], cols < 110 ? 14 : 30)
    end = end - 2 - name.count
    Screen.text(end, 0, [Color.sub, Color.gw, Color.ok][link[0]], Color.node, name)
    Screen.hotspot(end - 1, 0, from - end, 1, "network")
    if (end > 24 + Sys.user.count) {                     // a small screen has only room for the name
      Screen.text(1, 0, Color.hi, Color.node, "SILDEN_OS " + Color.ink(Color.sub) + "//" + Color.ink(Color.text) + " %(Sys.user)@sildenOS")
    } else {
      Screen.text(1, 0, Color.text, Color.node, Text.cut(Sys.user, (end - 2).max(1)))
    }

    // the frame the active tab draws in
    var main = Rect.new(0, 1, cols - side, rows - 2)
    if (!desktop) Screen.box(main, Color.line, active)
    Screen.view = desktop ? main : main.inner            // on the desktop every terminal has a frame of its own
    if (side > 0 && Tabs.panel == 0) stats(Rect.new(cols - side, 1, side, rows - 2))   // a program may have something of its own there

    // status line with a blinking cursor
    Screen.fill(0, rows - 1, cols, 1, " ", Color.text, Color.node)
    var last = Screen.text(1, rows - 1, Sys.statusColor, Color.node, Text.cut(Sys.statusText, cols - 62))
    if (Sys.cursorShown) Screen.put(last + 1, rows - 1, "_", Color.text, Color.node)
    var keys = desktop ? "Start+Space search  Start+Enter new terminal  Start+Q close" : "Start+Space search  Start+D terminals  F12 theme"
    Screen.text(cols - 1 - keys.count, rows - 1, Color.sub, Color.node, keys)
    Screen.hotspot(cols - 1 - keys.count, rows - 1, 18, 1, "search")    // a click does the same as the keys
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
