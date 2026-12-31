// The sildenOS interface: top bar, LIVE_STATS and the status line. The first tab is the desktop: only terminals, as tiles.
// The search window (Start+Space) comes on top of it: search.wren.
// Save this file and the screen changes at once. If it stops with an error, the built-in one takes over.
import "silden" for Screen, Sys, Color, Rect, Text, Tabs, Interface, Keys

class UI {
  construct new() {}

  draw() {
    var cols = Screen.cols
    var rows = Screen.rows
    var active = Sys.tab
    var desktop = active == "TERMINAL" || Sys.tiles != 1  // tiles have frames of their own
    var side = (cols >= 120 && !desktop && active != "EDITOR" && active != "WEB" && active != "STEAM" && active != "DISCORD") ? (Tabs.panel > 0 ? Tabs.panel : 36) : 0

    // top bar: who, then from the right, with a line between them: power, quick settings, time, battery, heat, memory, processor, sound, Bluetooth, network.
    // A click on a part opens its menu (menus.wren)
    Screen.fill(0, 0, cols, 1, " ", Color.text, Color.node)
    Screen.hotspot(0, 0, cols, 1, "bar")                 // what comes later lies on top
    _end = cols + 2
    part(1, Color.hi, "⏻", "power")
    part(1, Color.hi, "≡", "quick")
    var time = Sys.time.toString
    var news = Sys.unread > 0                            // there are notifications: the clock's menu has them
    part(time.count + (news ? 2 : 0), Color.text, (news ? Color.ink(Color.gw) + "• " + Color.ink(Color.text) : "") + time, "clock")
    var bat = Sys.battery                                // null on a PC without a battery
    if (bat != null) {
      var c = bat.low ? Color.bad : (bat.charging ? Color.ok : (bat.percent <= 25 ? Color.gw : Color.text))
      var way = bat.charging ? " ↑" : (bat.onMains ? "" : " ↓")
      part(8 + way.count, Color.sub, "BAT " + Color.ink(c) + Text.right("%(bat.percent)\%", 4) + way, "battery")
    }
    var heat = Sys.temperature                           // null without a sensor
    if (heat != null) part(5, heat >= 90 ? Color.bad : (heat >= 70 ? Color.gw : Color.text), Text.right("%(heat)", 3) + "°C", "heat")
    var card = Sys.card                                  // null, or an NVIDIA card is in use for Steam (gpu.c): how hot, 0 to 2, and temperature, fan and power
    if (card != null) part(card[1].count, [Color.text, Color.gw, Color.bad][card[0]], card[1], "heat")
    if (cols >= 110) {
      var mem = Sys.memTotal > 0 ? (Sys.memUsed * 100 / Sys.memTotal).floor : 0
      var cpu = Sys.cpuUsage
      part(8, Color.sub, "MEM " + Color.ink(mem > 85 ? Color.bad : Color.text) + Text.right("%(mem)\%", 4), "load")
      part(8, Color.sub, "CPU " + Color.ink(cpu > 85 ? Color.bad : Color.text) + Text.right("%(cpu)\%", 4), "load")
      var vol = Sys.volume                               // null without sound, -1 muted
      if (vol != null) part(7, Color.sub, "VOL " + Color.ink(vol < 0 ? Color.gw : Color.text) + (vol < 0 ? "off" : Text.right("%(vol)", 3)), "quick")
    }
    var tooth = Sys.bluetooth                            // 0 not in use, 1 on, 2 something is connected
    if (tooth >= 0) part(1, [Color.line, Color.text, Color.hi][tooth], "ᛒ", "bluetooth")
    var mic = Sys.listens                                // something listens: never without this sign
    if (mic > 0) part(3, mic == 1 ? Color.bad : Color.gw, "MIC", "quick")
    var test = Sys.testLink                              // another PC may use this one (testlink.c): 1 on, 2 it does so now
    if (test > 0) part(9, test == 2 ? Color.hi : Color.gw, "TEST LINK", "network")
    var link = Sys.link
    var name = Text.cut(link[1], cols < 110 ? 14 : 30)
    var bars = link[2] >= 0                              // Wi-Fi: how strong the signal is
    part(name.count + (bars ? 5 : 0), [Color.sub, Color.gw, Color.ok][link[0]], name, "network")
    if (bars) {
      for (i in 0..3) Screen.put(_end + name.count + 1 + i, 0, "▂▄▆▇"[i * 3], link[2] > i * 25 ? Color.ok : Color.line, Color.node)
    }
    if (_end > 24 + Sys.user.count) {                    // a small screen has only room for the name
      Screen.text(1, 0, Color.hi, Color.node, "sildenOS " + Color.ink(Color.sub) + "//" + Color.ink(Color.text) + " %(Sys.user)@sildenOS")
      // the workspaces that are in use; a click goes there
      var x = 23 + Sys.user.count
      for (i in 1..9) {
        var state = Sys.workspace(i)
        if (state > 0 && x < _end - 4) {
          Screen.text(x, 0, state == 2 ? Color.back : (state == 3 ? Color.hi : Color.text), state == 2 ? Color.hi : Color.node, " %(i) ")
          Screen.hotspot(x, 0, 3, 1, "workspace%(i)")
          x = x + 3
        }
      }
    } else {
      Screen.text(1, 0, Color.text, Color.node, Text.cut(Sys.user, (_end - 2).max(1)))
    }

    // the frame the active tab draws in
    var main = Rect.new(0, 1, cols - side, rows - 2)
    if (!desktop) Screen.box(main, Color.line, active)
    Screen.view = desktop ? main : main.inner            // on the desktop every terminal has a frame of its own
    if (side > 0 && Tabs.panel == 0) stats(Rect.new(cols - side, 1, side, rows - 2))   // a program may have something of its own there

    // status line with a blinking cursor
    Screen.fill(0, rows - 1, cols, 1, " ", Color.text, Color.node)
    var last = Screen.text(1, rows - 1, Sys.statusColor, Color.node, Text.cut(Sys.statusText, cols - 72))
    if (Sys.cursorShown) Screen.put(last + 1, rows - 1, "_", Color.text, Color.node)
    var hint = Fn.new {|name, what| Keys.of(name) == "none" ? "" : "%(Keys.of(name)) %(what)" }
    var keys = (desktop ? [hint.call("search", "search"), hint.call("terminal", "new terminal"), hint.call("close", "close"), hint.call("shortcuts", "keys")] : [hint.call("search", "search"), hint.call("desktop", "terminals"), hint.call("close", "close"), hint.call("shortcuts", "keys")]).where {|k| k != "" }.join("  ")
    Screen.text(cols - 1 - keys.count, rows - 1, Color.sub, Color.node, keys)
    Screen.hotspot(cols - 1 - keys.count, rows - 1, 18, 1, "search")    // a click does the same as the keys
  }

  // one part of the top bar, w wide, to the left of the one before
  part(w, color, text, name) {
    if (_end < Screen.cols) Screen.put(_end - 2, 0, "│", Color.line, Color.node)
    _end = _end - 3 - w
    Screen.text(_end, 0, color, Color.node, text)
    Screen.hotspot(_end - 1, 0, w + 2, 1, name)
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
