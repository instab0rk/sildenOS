// What is kept: settings and, for every network, a folder with its devices, events, outages and speed tests.
// All that is known about networks is encrypted, with a key that never leaves this PC (src/kernel/vault.c); the folders have names that tell nothing.
// Inside it is text, a line for each thing, the parts separated by tabs: cat shows it. Only settings.txt can be read by everybody.
import "silden" for File, Sys, Programs

class Store {
  static folder { Programs.folder + "/Data" }

  static networks { folder + "/Networks" }
  static sealed_(name) { name.count == 16 && name.all {|c| "0123456789abcdef".contains(c) } }
  // before 1.38 all this was plain text: it is encrypted, read back to be sure, and the old files are overwritten and removed
  static move_() {
    if (Sys.readonly) return
    var l = File.list(networks)
    if (l == null) return
    for (e in l) {
      if (!e.isDir || sealed_(e.name)) continue
      var id = File.sealedName(e.name)
      if (id == null) return
      var from = networks + "/" + e.name
      var to = networks + "/" + id
      File.makeDir(to + "/presence")
      var good = File.writeSealed(to + "/name.txt", e.name)
      var old = []
      for (sub in ["", "/presence"]) {
        var files = File.list(from + sub)
        if (files != null) for (f in files) {
          if (f.isDir) continue
          var t = File.read(from + sub + "/" + f.name)
          old.add([from + sub + "/" + f.name, t == null ? 0 : t.bytes.count])
          if (t == null || !File.writeSealed(to + sub + "/" + f.name, t) || File.readSealed(to + sub + "/" + f.name) != t) good = false
        }
      }
      if (!good) continue
      for (o in old) File.write(o[0], " " * o[1])
      File.remove(from)
    }
  }
  // [[name, folder], ...]
  static known {
    var l = File.list(networks)
    var o = []
    if (l != null) for (e in l) {
      var n = e.isDir ? File.readSealed(networks + "/" + e.name + "/name.txt") : null
      if (n != null) o.add([n, networks + "/" + e.name])
    }
    return o
  }

  static load {
    move_()
    __set = {"scan": "60", "targets": "1.1.1.1 8.8.8.8", "speed": "https://speed.cloudflare.com", "publicip": "on", "trace": "1.1.1.1", "look": "on", "alerts": "on"}
    var t = File.read(folder + "/settings.txt")
    if (t == null) {
      saveSettings()
    } else {
      var had = []
      for (l in t.replace("\r", "").split("\n")) {
        var i = l.indexOf("=")
        if (i > 0 && !l.startsWith("#")) {
          had.add(l[0...i].trim())
          __set[had[-1]] = l[i + 1..-1].trim()
        }
      }
      // settings that came with a newer version
      var more = ["look", "alerts"].where {|k| !had.contains(k) }.map {|k| "%(k)=%(__set[k])\n" }.join()
      if (more != "") File.write(settingsFile, t.trimEnd() + "\n# look: ask every device once a day what it is. alerts: tell about new and watched devices, slow and lost internet on the bottom line.\n" + more)
    }
  }
  static settingsFile { folder + "/settings.txt" }
  static saveSettings() {
    File.makeDir(folder)
    var s = "# scan: seconds between scans after V was pressed; otherwise only R scans. targets: what is pinged to see whether the internet works.\n# speed: the speed test server. publicip: ask Cloudflare for the public address (on or off). trace: where Path goes.\n# look: ask every device once a day what it is (on or off). alerts: tell about new and watched devices, slow and lost internet on the bottom line (on or off).\n"
    for (k in ["scan", "targets", "speed", "publicip", "trace", "look", "alerts"]) s = s + "%(k)=%(__set[k])\n"
    File.write(settingsFile, s)
  }
  static get(k) { __set[k] }
  static num(k, least) {
    var n = Num.fromString(__set[k])
    return n == null ? least : n.max(least)
  }
  static set(k, v) {
    __set[k] = v
    saveSettings()
  }

  // the folder of the network we are on; null until it is known
  static network { __net }
  static network=(name) {
    var clean = ""
    for (c in name) clean = clean + ("/\\:*?\"<>|".contains(c) ? "_" : c)
    __net = clean
    __id = clean == "" ? null : File.sealedName(clean)
    if (clean != "" && __id == null) Sys.status(6, "NETWORK_TOOL saves nothing: the firmware of this PC does not keep a key")
    if (__id == null || Sys.readonly) return
    File.makeDir(networks + "/" + __id)
    if (File.readSealed(path("name.txt")) != clean) File.writeSealed(path("name.txt"), clean)
  }
  static saves { __id != null && !Sys.readonly }
  static path(file) { networks + "/" + (__id == null ? "none" : __id) + "/" + file }
  static read(file) {
    if (__id == null) return []
    var t = File.readSealed(path(file))
    if (t == null) return []
    return t.replace("\r", "").split("\n").where {|l| l != "" }.map {|l| l.split("\t") }.toList
  }
  static write(file, rows) {
    if (!saves) return
    var parts = []
    for (r in rows) parts.add(r.map {|x| "%(x)".replace("\t", " ").replace("\n", " ") }.join("\t"))
    File.writeSealed(path(file), parts.join("\n") + "\n")
  }
}

// What happened, the newest last.
class Events {
  static load() { __list = Store.read("events.txt") }
  static list { __list == null ? [] : __list }
  static save() {                                    // once for all that happened at the same time
    if (__new == true) Store.write("events.txt", __list)
    __new = false
  }
  static alert(kind, text) {                         // also on the bottom line of the screen
    add(kind, text)
    if (Store.get("alerts") != "off") Sys.status(6, "NETWORK_TOOL: " + text)
  }
  // kind: "device", "internet", "security", "speed", "info"
  static add(kind, text) {
    if (__list == null) __list = []
    __list.add([Sys.time.toString, kind, text])
    while (__list.count > 500) __list.removeAt(0)
    __new = true
  }
}
