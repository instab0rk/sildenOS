// Who made it: the first half of a hardware address belongs to a company (the IEEE's list, in Lists/vendors.txt).
import "silden" for File, Programs

class Vendors {
  static find(mac) {
    if (mac == null || mac.count < 8) return ""
    // phones and PCs that make up an address for every network have the second digit 2, 6, A or E
    if ("26AE".contains(mac[1])) return "private address"
    if (__list == null) __list = File.read(Programs.folder + "/Lists/vendors.txt")
    if (__list == null) return ""
    var i = __list.indexOf("\n" + mac[0..1] + mac[3..4] + mac[6..7] + " ")
    if (i < 0) return ""
    var e = __list.indexOf("\n", i + 1)
    return __list[i + 8...e]
  }
  // a guess at what it is, from the maker and the name
  static kind(vendor, name) {
    var s = lower_(vendor + " " + (name == null ? "" : name))
    for (k in [
      ["phone", ["iphone", "galaxy", "pixel", "android", "oneplus", "xiaomi", "huawei", "phone"]], ["tv", ["chromecast", "bravia", "appletv", "apple-tv", " tv", "tv-", "roku", "nvidia shield", "vizio", "hisense"]],
      ["printer", ["printer", "epson", "canon", "brother", "hewlett", "laserjet", "kyocera", "lexmark"]], ["speaker", ["sonos", "bose", "denon", "yamaha", "speaker", "echo"]],
      ["nas", ["synology", "qnap", "nas", "western digital"]], ["game", ["nintendo", "playstation", "xbox", "sony interactive"]], ["camera", ["camera", "hikvision", "dahua", "axis comm", "reolink", "ring"]],
      ["home", ["espressif", "tuya", "shelly", "philips", "signify", "ikea", "tasmota", "nest", "hue", "sonoff", "allterco", "robo", "miele", "electrolux"]],
      ["network", ["ubiquiti", "tp-link", "netgear", "zyxel", "mikrotik", "cisco", "aruba", "asustek", "eero", "d-link", "arcadyan", "sagemcom", "inteno", "technicolor", "repeater", "router", "switch"]],
      ["pc", ["ipad", "macbook", "laptop", "desktop", "lenovo", "dell", "intel", "micro-star", "gigabyte", "raspberry", "pc"]], ["apple", ["apple"]]
    ]) for (w in k[1]) if (s.contains(w)) return k[0]
    return ""
  }
  static lower_(s) {
    var o = ""
    for (c in s.codePoints) o = o + String.fromCodePoint(c >= 65 && c <= 90 ? c + 32 : c)
    return o
  }
}
