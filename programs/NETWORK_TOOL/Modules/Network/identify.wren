// What a device is: weighed from what it says about itself, its name and maker, the ports it has open, and how it answers.
import "silden" for Sys
import "Modules/Core/text" for Words

class Identify {
  static kinds { ["phone", "tablet", "watch", "pc", "server", "nas", "printer", "tv", "speaker", "game", "camera", "light", "home", "network", "router", "other"] }

  // [kind, what it is, words that say so]; the first that fits counts. See Words.has for how they are compared
  static words { [
    ["game", "PlayStation", ["playstation", "sony interactive", "ps4", "ps5"]], ["game", "Nintendo console", ["nintendo"]], ["game", "Xbox", ["xbox"]], ["game", "Steam Deck", ["steamdeck", "steam deck"]],
    ["watch", "watch", ["apple watch", "galaxy watch", "garmin", "fitbit"]], ["tablet", "iPad", ["ipad"]], ["tablet", "tablet", ["galaxy tab", "tablet"]],
    ["speaker", "HomePod", ["homepod", "audioaccessory"]], ["speaker", "Sonos speaker", ["sonos"]], ["speaker", "Amazon Echo", ["echo", "alexa"]], ["speaker", "Google Home speaker", ["google home", "nest mini", "nest audio"]], ["speaker", "speaker or amplifier", ["bose", "denon", "marantz", "yamaha", "soundbar", "speaker", "harman", "bang olufsen"]],
    ["tv", "Chromecast", ["chromecast"]], ["tv", "Apple TV", ["appletv", "apple tv"]], ["tv", "Fire TV", ["fire tv", "firetv"]], ["tv", "TV or TV box", ["bravia", "tv", "roku", "nvidia shield", "vizio", "hisense", "webos", "tcl"]],
    ["phone", "iPhone", ["iphone"]], ["phone", "Android phone", ["galaxy", "=pixel", "android", "oneplus", "xiaomi", "fairphone", "phone"]],
    ["nas", "network disk (NAS)", ["synology", "qnap", "nas", "diskstation", "truenas", "western digital", "my cloud"]],
    ["printer", "printer", ["printer", "epson", "canon", "brother", "laserjet", "officejet", "deskjet", "kyocera", "lexmark", "ricoh", "xerox"]],
    ["camera", "camera", ["hikvision", "dahua", "axis comm", "reolink", "ring", "arlo", "wyze", "foscam", "ipcam", "doorbell", "camera"]],
    ["light", "Philips Hue", ["hue", "signify", "philips lighting"]], ["light", "light", ["lifx", "nanoleaf", "yeelight", "elgato"]],
    ["home", "robot vacuum cleaner", ["roborock", "irobot", "ecovacs", "vacuum"]], ["home", "heating or indoor climate", ["netatmo", "tado", "thermostat", "=nest", "mill", "adax", "ecobee"]], ["home", "charger or energy meter", ["easee", "zaptec", "tibber"]],
    ["home", "smart plug or relay", ["shelly", "allterco", "tasmota", "sonoff", "tuya", "meross", "kasa"]], ["home", "household appliance", ["miele", "electrolux", "bsh"]], ["home", "smart home from IKEA", ["ikea"]], ["home", "small home-made or smart home device (Espressif chip)", ["espressif"]], ["home", "something from Philips", ["philips"]],
    ["server", "Home Assistant", ["home assistant", "homeassistant"]], ["server", "Raspberry Pi", ["raspberry"]], ["server", "virtual machine", ["vmware", "virtualbox", "qemu", "proxmox", "hyper v"]],
    ["pc", "MacBook", ["macbook"]], ["pc", "Mac", ["imac", "macmini", "mac mini", "macpro"]], ["pc", "laptop", ["laptop", "thinkpad", "=yoga", "latitude"]],
    ["network", "network equipment", ["ubiquiti", "unifi", "tp link", "netgear", "zyxel", "mikrotik", "routerboard", "cisco", "aruba", "asustek", "eero", "d link", "arcadyan", "sagemcom", "inteno", "technicolor", "huawei", "repeater", "router", "switch", "access point", "accesspoint"]],
    ["pc", "PC", ["desktop", "lenovo", "dell", "=intel", "micro star", "gigabyte", "asrock", "hewlett", "liteon", "realtek", "azurewave", "pc"]], ["apple", "something from Apple", ["apple"]]
  ] }
  static match(s) {
    s = Words.plain(s)
    if (__words == null) __words = words
    for (k in __words) for (w in k[2]) if (Words.has(s, w)) return k
    return null
  }

  // Apple's names for its models, as devices give them over mDNS
  static apple(model) {
    for (k in [["AppleTV14,", "Apple TV 4K (3rd generation)"], ["AppleTV11,", "Apple TV 4K (2nd generation)"], ["AppleTV6,", "Apple TV 4K"], ["AppleTV5,", "Apple TV HD"], ["AppleTV", "Apple TV"], ["AudioAccessory5,", "HomePod mini"], ["AudioAccessory", "HomePod"], ["MacBookPro", "MacBook Pro"], ["MacBookAir", "MacBook Air"], ["Macmini", "Mac mini"], ["MacPro", "Mac Pro"], ["iMac", "iMac"], ["Mac1", "Mac"], ["iPhone", "iPhone"], ["iPad", "iPad"], ["Watch", "Apple Watch"]]) if (model.startsWith(k[0])) return k[1]
    return null
  }

  // UPnP's own words for what a device is
  static upnp(type) {
    return {"MediaRenderer": ["tv", "TV or media player"], "MediaServer": ["nas", "media server"], "ZonePlayer": ["speaker", "Sonos speaker"], "Printer": ["printer", "printer"], "InternetGatewayDevice": ["router", "another router"], "WLANAccessPointDevice": ["network", "Wi-Fi access point"], "DigitalSecurityCamera": ["camera", "camera"], "BinaryLight": ["light", "light"], "DimmableLight": ["light", "light"], "HVAC_System": ["home", "heating or indoor climate"]}[type]
  }

  // [kind, what it is, how we know]
  static look(d) {
    var model = d.fact("model")
    var maker = d.maker
    var r = weigh_(d, model, maker)
    if (d.chosen != "" && !d.own && !d.router) r = [d.chosen, r[0] == d.chosen ? r[1] : d.chosen, "you said so"]
    // the model says more than the kind, if there is one
    var name = apple(model)
    if (name == null && model != "") {
      var first = maker.split(" ")[0].replace(",", "")
      name = first != "" && maker != "private address" && !Words.lower(model).contains(Words.lower(first)) ? first + " " + model : model
    }
    if (name != null) {
      var kind = {"tv": "TV", "nas": "NAS", "pc": "PC", "home": "smart home", "network": "network equipment", "apple": "", "other": "", "": ""}[r[0]]
      if (kind == null) kind = r[0]
      r = [r[0], kind == "" || Words.lower(name).contains(Words.lower(kind)) ? name : "%(name) (%(kind))", r[2]]
    }
    return r
  }
  static weigh_(d, model, maker) {
    var ports = d.ports
    if (d.own) return ["this PC", "this PC, SildenOS %(Sys.version)", "it is where this runs"]
    if (d.router) return ["router", "router, the way out to the internet", "it is where everything for the internet is sent"]
    // what it calls itself
    var m = match(model + " " + d.fact("upnp name") + " " + d.name)
    var said = d.said
    var u = upnp(d.fact("upnp type"))
    if (m != null && ["speaker", "light", "game", "camera", "nas", "tv", "tablet", "phone", "watch", (model == "" ? "" : "pc")].contains(m[0]) && (model != "" || said == "" || said == "apple")) return [m[0], m[1], model != "" ? "it gives its model" : "from its name"]
    if (said != "" && said != "apple") return [said, {"tv": "TV, TV box or media player", "nas": "network disk (NAS)", "home": "smart home device", "pc": "PC with Linux", "light": "light", "server": "server"}[said] || said, "it offers %(d.services.join(", "))"]
    if (u != null) return [u[0], u[1], "it says so itself (UPnP)"]
    if (m != null) return [m[0], m[1], "from its name"]
    // who made it, and what it has open
    var v = match(maker)
    if (ports.contains(9100) || ((ports.contains(631) || ports.contains(515)) && (v == null || v[0] == "printer"))) return ["printer", "printer", "it takes print jobs (port %(ports.contains(9100) ? 9100 : (ports.contains(631) ? 631 : 515)))"]
    if (ports.contains(62078)) return ["phone", "iPhone or iPad", "only those have port 62078 open"]
    if (ports.contains(8009) && (v == null || v[0] != "nas")) return ["tv", "Chromecast or Google TV", "port 8009 is open"]
    if (ports.contains(554) && (v == null || v[0] != "nas")) return ["camera", "camera", "it sends video (port 554)"]
    if (v != null && v[0] != "apple") return [v[0], v[1], "from its maker, %(maker)"]
    if (said == "apple" || v != null) return ports.contains(445) || ports.contains(22) || ports.contains(5900) ? ["pc", "Mac", "from Apple, and it shares something"] : (ports.contains(7000) ? ["tv", "Apple TV, HomePod or Mac", "from Apple, and it takes AirPlay"] : ["apple", "something from Apple", said == "apple" ? "it offers %(d.services.join(", "))" : "from its maker"])
    for (p in [[8123, "server", "Home Assistant"], [32400, "server", "Plex media server"], [3389, "pc", "PC with Windows"], [5357, "pc", "PC with Windows"], [135, "pc", "PC with Windows"], [1883, "home", "smart home hub (MQTT)"], [445, "pc", "PC or server with shared folders"], [139, "pc", "PC or server with shared folders"], [22, "server", "PC, server or small device with Linux"]]) if (ports.contains(p[0])) return [p[1], p[2], "port %(p[0]) is open"]
    if (maker == "private address") return ["", "phone, tablet or PC that hides its hardware address", "its hardware address is made up, as phones do"]
    if (ports.contains(80) || ports.contains(443) || ports.contains(8080)) return ["", "something with a web page of its own", "port %(ports.contains(80) ? 80 : (ports.contains(443) ? 443 : 8080)) is open"]
    return ["", "not known", ""]
  }

  // the system that runs on it: [name, how we know] or null
  static system(d) {
    if (d.own) return ["SildenOS %(Sys.version)", ""]
    if (d.fact("system") != "") return [d.fact("system"), "it says so"]
    var s = Words.plain(d.name + " " + d.fact("model"))
    for (k in [["iphone", "iOS"], ["ipad", "iPadOS"], ["android", "Android"], ["macbook", "macOS"], ["imac", "macOS"], ["appletv", "tvOS"], ["synology", "Synology DSM"]]) if (s.contains(k[0])) return [k[1], "from its name"]
    if (d.ports.contains(62078)) return ["iOS or iPadOS", "port 62078"]
    if (d.ports.contains(3389) || d.ports.contains(5357) || d.ports.contains(135)) return ["Windows", "its open ports"]
    var ttl = Num.fromString(d.fact("ttl"))
    if (ttl == null) return null
    if (ttl > 128) return ["a small system of its own", "how it answers a ping"]
    if (ttl > 64) return ["Windows", "how it answers a ping"]
    return ["Linux, Android or from Apple", "how it answers a ping"]
  }

  // makers whose older devices came with a password that everybody knows
  static factory(d) {
    if (d.own || !d.ports.any {|p| [80, 443, 8080, 8443, 8000, 8081, 22, 23].contains(p) }) return null
    var s = Words.plain(d.maker + " " + d.vendor + " " + d.fact("model"))
    for (w in ["hikvision", "dahua", "foscam", "amcrest", "uniview", "axis comm", "tp link", "d link", "netgear", "linksys", "belkin", "zyxel", "tenda", "huawei", "zte", "sagemcom", "technicolor", "arris", "ubiquiti", "mikrotik", "routerboard", "cisco", "edimax", "qnap", "brother", "kyocera", "ricoh"]) if (Words.has(s, w)) return w
    return null
  }
}
