// Everything in one text file: for the operator, or to compare with later.
import "silden" for File, Net, Sys, Text
import "Modules/Core/draw" for Draw
import "Modules/Core/store" for Events, Store
import "Modules/Network/identify" for Identify
import "Modules/Network/monitor" for Monitor
import "Modules/Tools/base" for Base

class ReportTool is Base {
  construct new(text, out) {
    super(text, out)
    var e = Base.engine
    var t = []
    var head = Fn.new {|s|
      t.add("")
      t.add(s)
      t.add("-" * s.count)
    }
    var i = Net.info
    t.add("NETWORK_TOOL, %(e.name), %(Sys.time)")
    head.call("Connection")
    t.add("Address %(i.ip)  mask %(i.mask)  router %(i.gateway)  name server %(i.dns)  by %(i.kind) (%(i.adapter))")
    if (e.public != null) t.add("Public address %(e.public[0]) %(e.public[1])")
    for (w in Net.wifi) if (w.connected) t.add("Wi-Fi %(w.name)  channel %(w.channel)  %(w.signal) dBm  %(w.security)")
    for (x in e.monitor.targets) {
      var s = x.stats(900)
      t.add("%(Text.left(x.name, 12)) %(Text.left(x.ip, 16)) average %(Draw.ms(s[0]))  worst %(Draw.ms(s[1]))  jitter %(Draw.ms(s[2]))  lost %((s[3] * 10).round / 10)\%")
    }
    var l = e.monitor.history
    if (l.count > 0) t.add("Worked in %((l.count {|x| x[3] == "ok" } * 1000 / l.count).round / 10)\% of the last %(l.count) minutes watched")
    head.call("When it did not work (%(e.monitor.outages.count))")
    for (o in e.monitor.outages) t.add("%(o[0])  %(Text.left(Monitor.time(o[1]), 12)) %(o[2] == "router" ? "the router did not answer" : "no internet, the router answered")")
    head.call("When it was slow (%(e.monitor.slow.count))")
    for (o in e.monitor.slow) t.add("%(o[0])  %(Text.left(Monitor.time(o[1]), 12)) %(o[2]) ms, usually %(o[3]). %(o[4])")
    head.call("Speed tests")
    for (r in e.speed.results) t.add("%(r[0])  %(Draw.speed(r[1])) down  %(Draw.speed(r[2])) up  answers in %(Draw.ms(r[3])), while busy %(Draw.ms(r[4]))")
    head.call("Devices")
    for (d in e.discovery.devices) {
      var s = Identify.system(d)
      t.add("%(Text.left(d.ip, 16)) %(Text.left(d.title, 28)) %(d.what[1])%(d.online ? "" : "  (not here now)")")
      t.add("                 %(d.mac)  %(d.maker)%(s == null ? "" : "  " + s[0])%(d.room == "" ? "" : "  in " + d.room)%(d.ports.count == 0 ? "" : "  ports " + d.ports.join(" "))")
    }
    head.call("Security" + (e.checks.when == "" ? ": not checked since the tool started" : ": grade %(e.checks.grade), %(e.checks.when)"))
    for (f in e.checks.list) if (f.level > 0) t.add("%(["", "i ", "! ", "!!"][f.level]) %(f.title). %(f.text)")
    head.call("What happened lately")
    for (x in Events.list.skip((Events.list.count - 60).max(0))) t.add(x.join("  "))
    var f = "/home/documents/network-%(Store.network)-%(Sys.time.date).txt"
    File.makeDir("/home/documents")
    if (File.write(f, t.join("\n") + "\n")) {
      say("  written to %(f)")
      say("  It has the names and hardware addresses of your devices in it: think of that before you send it to somebody.")
    } else {
      say("  could not write %(f)")
    }
  }
  tick() { true }
}
