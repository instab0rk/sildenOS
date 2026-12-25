// What is kept: settings and, for every network, a folder with its devices, events, outages and speed tests.
// Everything is plain text in Data, a line for each thing, the parts separated by tabs.
import "silden" for File, Sys, Programs

class Store {
  static folder { Programs.folder + "/Data" }

  static load {
    __set = {"scan": "60", "targets": "1.1.1.1 8.8.8.8", "speed": "https://speed.cloudflare.com", "publicip": "on", "trace": "1.1.1.1"}
    var t = File.read(folder + "/settings.txt")
    if (t == null) {
      saveSettings()
    } else {
      for (l in t.replace("\r", "").split("\n")) {
        var i = l.indexOf("=")
        if (i > 0 && !l.startsWith("#")) __set[l[0...i].trim()] = l[i + 1..-1].trim()
      }
    }
  }
  static settingsFile { folder + "/settings.txt" }
  static saveSettings() {
    File.makeDir(folder)
    var s = "# scan: seconds between looking for devices. targets: what is pinged to see whether the internet works.\n# speed: the speed test server. publicip: ask Cloudflare for the public address (on or off). trace: where Path goes.\n"
    for (k in ["scan", "targets", "speed", "publicip", "trace"]) s = s + "%(k)=%(__set[k])\n"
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
    if (clean != "") File.makeDir(folder + "/Networks/" + clean)
  }
  static path(file) { folder + "/Networks/" + __net + "/" + file }
  static read(file) {
    if (__net == null) return []
    var t = File.read(path(file))
    if (t == null) return []
    return t.replace("\r", "").split("\n").where {|l| l != "" }.map {|l| l.split("\t") }.toList
  }
  static write(file, rows) {
    if (__net == null || Sys.readonly) return
    var parts = []
    for (r in rows) parts.add(r.map {|x| "%(x)".replace("\t", " ").replace("\n", " ") }.join("\t"))
    File.write(path(file), parts.join("\n") + "\n")
  }
}

// What happened, the newest last.
class Events {
  static load() { __list = Store.read("events.txt") }
  static list { __list == null ? [] : __list }
  // kind: "device", "internet", "security", "speed", "info"
  static add(kind, text) {
    if (__list == null) __list = []
    __list.add([Sys.time.toString, kind, text])
    while (__list.count > 500) __list.removeAt(0)
    Store.write("events.txt", __list)
  }
}
