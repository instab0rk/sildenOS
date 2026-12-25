// See network_tool.sh
import "silden" for Rect, Key, File, Net, Sys, Text
import "Modules/App/window" for Window
import "Modules/Core/bytes" for Bytes
import "Modules/Core/json" for Json
import "Modules/Core/store" for Store, Events
import "Modules/Core/text" for Words, Xml, Url
import "Modules/Network/discovery" for Device
import "Modules/Network/dns" for Dns, Services
import "Modules/Network/identify" for Identify
import "Modules/Network/presence" for Presence
import "Modules/Network/snmp" for Snmp
import "Modules/Network/upnp" for Description
import "Modules/Tools/tools" for Tool

class Test {
  foreign static shown
  foreign static wait(ms)
  foreign static area(x, y, w, h, px, py, pw, ph)    // where it may draw: the view and the panel
  static same(a, b, what) {
    if (a.toString != b.toString) Fiber.abort("%(what): %(a) and not %(b)")
  }
  static ok(s) { System.print("ok %(s)") }
}

// ---- what comes from the network
Test.same(Words.clean("  a\x01b\tc \n d\x7f", 80), "ab c d", "clean")
Test.same(Words.clean("æøå" * 10, 4), "æøåæ", "clean, cut")
Test.same(Words.plain("TP-Link Systems, Inc."), " tp link systems inc ", "plain")
Test.same(Words.wrap("one two three", 7).join("|"), "one two|three", "wrap")
Test.same(Json.at(Json.read("{\"a\": [1, -2.5, {\"b\": \"x\\u00e6\\\"\\n\"}], \"c\": null, \"d\": true, \"e\": {}}"), ["a", 2, "b"]), "xæ\" ", "json")
for (s in ["", "{", "{\"a\"", "[1,", "[}", "{\"a\":}", "\"abc", "{]", "[[[[", "tru", "{\"a\" 1}", "\"\\u12", "\"\\"]) Json.read(s)
var xml = "<root><device><deviceType>urn:schemas-upnp-org:device:ZonePlayer:1</deviceType><friendlyName>192.168.1.20 - Sonos One</friendlyName><manufacturer>Sonos, Inc.</manufacturer><modelNumber>S18</modelNumber><modelName>Sonos One &amp; more</modelName><presentationURL>/index.html</presentationURL></device></root>"
var u = Description.read("http://192.168.1.20:1400/xml/d.xml", xml)
Test.same([u["model"], u["type"], u["maker"], u["page"]], ["Sonos One & more S18", "ZonePlayer", "Sonos, Inc.", "http://192.168.1.20:1400/index.html"], "upnp")
for (s in ["", "<friendlyName", "<friendlyName>", "<friendlyName></friendlyName>", "<friendlyName>x"]) Test.same(Xml.tag(s, "friendlyName"), "", "xml that is broken")
Test.same(Url.join("http://192.168.1.1:5000/a", "http://10.0.0.1/evil"), "", "a link to somewhere else")
Test.same(Url.ip("https://x/"), "", "no http address")
var q = Snmp.ask(Snmp.about, false)
Test.same(q.bytes[0] == 48 && q.bytes[1] == q.bytes.count - 2 || q.bytes[1] > 127, true, "snmp question")
var part = Fn.new {|t, s| Bytes.make([t, s.bytes.count]) + s }
var oid = "\x2b\x06\x01\x02\x01\x01\x05\0"
var answer = part.call(48, "\x02\x01\x01" + part.call(4, "public") + part.call(162, "\x02\x01\x07\x02\x01\0\x02\x01\0" + part.call(48, part.call(48, part.call(6, oid) + part.call(4, "Skriver")) + part.call(48, part.call(6, oid) + "\x02\x01" + String.fromByte(253)))))
Test.same(Snmp.read(answer), "[[1.3.6.1.2.1.1.5.0, 4, Skriver], [1.3.6.1.2.1.1.5.0, 2, -3]]", "snmp answer")
for (i in 0...answer.bytes.count) Snmp.read(Bytes.make(answer.bytes.take(i).toList))
Test.same(Services.type_("Brother._ipp._tcp.local"), "_ipp._tcp", "kind of service")
Test.ok("text, JSON, XML, SNMP and DNS, also when broken")

// ---- which device is it
var device = Fn.new {|mac, name, ports, facts|
  var d = Device.new(mac)
  d.seen("192.168.1.9")
  d.name = name
  d.ports = ports
  for (f in facts) d.fact(f.key, f.value)
  return d
}
for (t in [
  ["DE:AD:BE:EF:00:40", "iPhone-til-Kari", [62078], {}, "phone", "iPhone"], ["DE:AD:BE:EF:00:41", "", [], {}, "", "phone, tablet or PC that hides its hardware address"], ["00:0E:58:AA:00:20", "Stua", [1400], {"model": "Sonos One S18", "maker": "Sonos, Inc."}, "speaker", "Sonos One S18 (speaker)"],
  ["44:19:B6:AA:00:66", "", [23, 80, 554], {}, "camera", "camera"], ["00:11:32:AA:00:30", "DISKSTATION", [445, 5000], {"model": "DS220+", "maker": "Synology"}, "nas", "Synology DS220+ (NAS)"], ["30:05:5C:AA:00:21", "Brother HL-L2350", [631, 9100], {}, "printer", "printer"],
  ["DE:AD:BE:EF:00:42", "Kontor", [], {"model": "AudioAccessory5,1"}, "speaker", "HomePod mini (speaker)"], ["DE:AD:BE:EF:00:43", "Kevs", [], {"model": "MacBookPro18,3"}, "pc", "MacBook Pro (PC)"], ["DE:AD:BE:EF:00:44", "x", [3389], {}, "pc", "PC with Windows"], ["DE:AD:BE:EF:00:45", "x", [8009], {}, "tv", "Chromecast or Google TV"]
]) {
  var d = device.call(t[0], t[1], t[2], t[3])
  Test.same(d.what[0..1], [t[4], t[5]], "%(t[1]) %(t[0])")
}
var d = device.call("DE:AD:BE:EF:00:45", "x", [], {})
d.says("speaker", 6)
d.says("tv", 3)
d.says("speaker", 7)
Test.same(d.kind, "tv", "the surest counts")
d.fact("kind", "game")
d.fact("room", "Stua\tog\nkjøkken")
Test.same(Device.load(d.row).kind + Device.load(d.row).room, "gameStua og kjøkken", "kept and read again")
Test.same(Device.load(["28:87:BA:11:22:33", "192.168.1.1", "router", "", "router", "a", "b", "", "", "53 80"]).ports, [53, 80], "a line from before 1.22")
Test.same(Identify.factory(device.call("44:19:B6:AA:00:66", "", [80], {})), "hikvision", "a password everybody knows")
Test.ok("devices are recognised")

Test.same(Presence.sum("  ##..#...#".toList), [4, 5, 2, 3], "presence")

// ---- the whole window; nobody answers, so devices are put in by hand
var w = Window.new()
var key = Fn.new {|c| w.key(c.count == 1 ? Key.new_(c, "", false, false, false) : Key.new_("", c, false, false, false)) }
var show = Fn.new {|what|
  Test.area(0, 0, 105, 46, 106, 0, 48, 46)
  w.draw(Rect.new(0, 0, 105, 46))
  System.print("\n==== %(what)")
  System.print(Test.shown)
  return Test.shown
}
for (i in 0..40) {
  w.tick()
  Test.wait(200)
}
Test.same(w.engine.name, "Cable-unknown", "the network")
var e = w.engine
Test.same([e.discovery.rounds, e.scanning, e.monitor.on, e.path.target], [0, false, false, null], "nothing is asked before R")
var s = show.call("topology, not scanned yet")
for (x in ["Press R", "R scan", "DEVICE"]) if (!s.contains(x)) Fiber.abort("an empty map lacks %(x)")
key.call("r")
Test.same(e.scanning, true, "R scans")
for (i in 0..90) {
  w.tick()
  Test.wait(200)
}
Test.same([e.discovery.rounds, e.scanning, e.monitor.on], [1, false, true], "once")
for (i in 0..600) {
  w.tick()
  Test.wait(200)
}
Test.same(e.discovery.rounds, 1, "and not again by itself")
key.call("v")
for (i in 0..600) {
  w.tick()
  Test.wait(200)
}
if (e.discovery.rounds < 2) Fiber.abort("V does not scan again")
key.call("v")
Test.ok("scans when R is pressed and not before, V goes on")
for (t in [["28:87:BA:11:22:33", "192.168.1.1", "router", [53, 80], {"model": "Archer AX55", "maker": "TP-Link", "firmware": "1.2.3"}], ["00:0E:58:AA:00:20", "192.168.1.20", "Stua", [1400], {"model": "Sonos One S18", "maker": "Sonos, Inc.", "room": "Stua"}], ["44:19:B6:AA:00:66", "192.168.1.66", "", [23, 80, 554], {"title": "Login", "page": "http://192.168.1.66/", "ttl": "64"}], ["DE:AD:BE:EF:00:40", "192.168.1.40", "iPhone-til-Kari", [62078], {}], ["30:05:5C:AA:00:21", "192.168.1.21", "Brother HL-L2350", [80, 631, 9100], {"description": "Brother NC-8300w, Firmware Ver.1.26 (17.08.09), MID 8CE-116, FID 2 and more of this very long text"}]]) {
  var x = Device.new(t[0])
  x.seen(t[1])
  x.name = t[2]
  x.ports = t[3]
  for (f in t[4]) x.fact(f.key, f.value)
  x.router = t[1].endsWith(".1")
  for (i in 0..30) x.time(i == 7 ? null : 1 + i % 5)
  e.discovery.devices.add(x)
}
e.discovery.sort()
e.discovery.save()
s = show.call("topology")
for (x in ["Archer AX55", "Sonos One S18", "iPhone", "camera", "ON THE NETWORK"]) if (!s.contains(x)) Fiber.abort("the map lacks %(x)")
// the arrow keys go to the one that is there
var at = Fn.new { w.device.ip.split(".")[-1] }
key.call("up")
Test.same(at.call(), "1", "up to the router")
key.call("down")
var from = at.call()
key.call("right")
Test.same(from == at.call(), false, "to the right")
key.call("left")
Test.same(at.call(), from, "and back")
key.call("down")
Test.same(["1", from].contains(at.call()), false, "down")
key.call("g")
show.call("topology, in groups")
key.call("2")
key.call("down")
s = show.call("devices")
for (x in ["WHAT IT IS", "Sonos One S18", "192.168.1.66", "Stua"]) if (!s.contains(x)) Fiber.abort("the list lacks %(x)")
key.call("enter")
show.call("one device")
key.call("escape")
for (k in "zzzzz") key.call(k)
key.call("f")
for (c in "kari") key.call(c)
key.call("enter")
s = show.call("devices, found")
if (s.contains("192.168.1.66 ")) Fiber.abort("found too much")
key.call("f")
for (i in 0..5) key.call("backspace")
key.call("enter")
for (k in ["a", "m", "k"]) key.call(k)
for (c in "tablet") key.call(c)
key.call("enter")
key.call("e")
Test.same(File.read("/home/documents/devices-%(Sys.time.date).csv").split("\r\n").count, 8, "the file for a spreadsheet")
key.call("8")
key.call("enter")
for (i in 0..60) {
  w.tick()
  Test.wait(200)
}
s = show.call("security").replace("\n", " ")
for (f in e.checks.list) if (e.checks.list.indexOf(f) < 8) for (word in f.text.split(" ")) if (!s.contains(word)) Fiber.abort("security does not show %(word) of %(f.text)")
key.call("a")
var names = {"3": "ping", "4": "path", "5": "wi-fi", "6": "speed", "7": "health", "9": "tools", "0": "events", "t": "timeline", "h": "help"}
for (k in "3456790th") {
  key.call(k)
  show.call(names[k])
}
key.call("h")
Test.ok("all pages are drawn, nothing outside the window")

// ---- every tool, with nobody answering
for (t in Tool.all) if (t.count > 1) {
  w.page("TOOLS").start(t[0], t[2] == "" && t[1] != "" ? (t[1].contains("hardware") ? "44:19:B6:AA:00:66" : "192.168.1.66") : t[2])
  for (i in 0..200) {
    w.page("TOOLS").tick()
    Test.wait(500)
  }
}
key.call("9")
show.call("tools, used")
if (File.read("/home/documents/network-Cable-unknown-%(Sys.time.date).txt") == null) Fiber.abort("no report")
System.print(File.read("/home/documents/network-Cable-unknown-%(Sys.time.date).txt"))
Test.area(0, 0, 80, 25, 0, 0, 0, 0)
w.draw(Rect.new(0, 0, 80, 25))
for (k in "1234567890t") {
  key.call(k)
  w.draw(Rect.new(0, 0, 80, 25))
  System.print("\n==== small, %(k)")
  System.print(Test.shown)
  for (m in ["down", "pagedown", "wheeldown", "end", "up", "home"]) {
    key.call(m)
    w.draw(Rect.new(0, 0, 80, 25))
  }
}
w.save()
Test.ok("every tool, the report, and a small window")
System.print("ALL PASSED")
