// The list of everything that can be changed while the PC runs, sorted. The page SETTINGS, quick settings (/src/live/settings.wren) and the config file
// /home/config/sildenOS.conf (/src/live/config.wren) use it. A new one is a line in Settings.all; what it is now comes from src/kernel/settings.c.
import "silden" for Sys, Text, File, Screen, Programs, Setting, Devices, Screens

class Item {
  // group, name for Setting.get, what people read, the command (% is the new value), the words for it (or a range of numbers), what they are called here, help
  construct new(group, id, name, command, words, shown, help) {
    _group = group
    _id = id
    _name = name
    _command = command
    _words = words is String ? words.split("|") : words
    _shown = shown is String ? shown.split("|") : null
    _help = help
  }
  group { _group }
  id { _id }
  name { _name }
  command { _command }
  words { _words }
  help { _help }
  isNumber { _words is Range }
  isSwitch { _words is List && _words.count == 2 && _words[0] == "on" && (_words[1] == "off" || _words[1] == "mute") }
  isChoice { _words != null || _id == "theme" || _id == "wallpaper" || _id == "resolution" || _id == "output" }
  // its name in /home/config/sildenOS.conf, or null: it cannot be there
  key { Settings.keys[_id] }
  // a value for the file as it comes
  example { _words is Range ? "%(_words.from.max((_words.to / 2).floor))" : (_words != null ? _words[0] : (_id == "theme" ? "amber" : (_id == "resolution" ? "1920x1080" : "sunset"))) }
  // [does this PC have it, the word]
  value { _id == "program" ? [true, Settings.boots(_name) ? "on" : "off"] : Setting.get_(_id) }
  // what the word is called for people
  say(word) {
    if (_id == "size") return word == "auto" ? "auto (%(Sys.fontSize))" : "%(Sys.fontSize)"
    if (_id == "lock-now" && word == "") return "Enter"
    if (_id == "output") return Item.output(word)
    if (Screens.desktop && (_id == "main" || _id == "monitor")) return _id == "monitor" && word == "laptop" ? "only " + Item.desk(word) : Item.desk(word)
    if (!(_words is List) || _shown == null) return word
    var i = _words.indexOf(word)
    return i < 0 ? word : _shown[i]
  }
  // no laptop: the screens have names
  static desk(word) {
    var names = Screens.all.map {|s| s[0] }.toList
    var first = names.count > 0 ? names[0] : "the first one"
    var other = names.count > 1 ? names[1] : "the other one"
    if (word == "beside") return "beside each other"
    if (word == "both") return "the same on every screen"
    if (word == "only") return names.count > 2 ? "all but " + first : "only " + other
    return word == "monitor" ? other : first
  }
  static output(word) {
    for (o in Devices.outputs) {
      if (word == "auto" ? o[2] : o[0] == word) return (word == "auto" ? "auto: " : "") + o[1]
    }
    return word == "auto" ? "auto" : "not there now"
  }
  // the word after or before the one that is in force; null when there is none
  next(d) {
    var now = value[1]
    if (_id == "theme") {
      var l = Sys.themes
      return l[(l.indexOf(now).max(0) + d) % l.count]
    }
    if (_id == "output") {
      var l = ["auto"] + Devices.outputs.map {|o| o[0] }.toList
      return l[(l.indexOf(now).max(0) + d) % l.count]
    }
    if (_id == "wallpaper") return d > 0 ? "next" : "back"
    if (_words is Range) {
      var n = Num.fromString(now) + d * (_words.to >= 100 ? 5 : 1)
      if (_words.to < 100 && (n < _words.from || n > _words.to)) return null
      return "%(n.max(_words.from).min(_words.to))"
    }
    if (_words == null) return null
    var i = _words.indexOf(now)
    if (i < 0) i = d > 0 ? -1 : 0
    while (true) {
      i = (i + d) % _words.count
      // all tab names need 86 columns
      if (_id != "size" || _words[i] == "auto" || Screen.width / (Num.fromString(_words[i]) / 2) >= 86) return _words[i]
    }
  }
  line(word) { _command.replace("\%", word) }
  // changes it. page: SETTINGS shows the answer itself; otherwise it goes to the bottom line
  change(d, page) {
    var word = next(d)
    if (word == null) return
    if (page) {
      Setting.change(line(word))
    } else {
      Setting.change(line(word), "%(_name): %(say(word))")
    }
  }
}

class Settings {
  static groups { ["Appearance", "Screens", "Mouse and touchpad", "Keyboard", "Sound", "Power and cooling", "Network and updates", "Browser", "User and lock", "Startup programs"] }
  static words { ["appearance", "screens", "mouse", "keyboard", "sound", "power", "network", "browser", "lock", "start"] }
  static all {
    if (__all != null) return __all
    __all = [
      Item.new(0, "theme", "Theme", "theme \%", null, null, "The colors of everything. F12 takes the next one; E here opens themes.wren, where you can make your own"),
      Item.new(0, "wallpaper", "Wallpaper", "wallpaper \%", null, null, "Behind the terminals. Start+Shift+W takes the next one; your pictures go into /home/pictures/wallpapers"),
      Item.new(0, "size", "Text size", "font \%", "auto|14|16|18|20|22|24|28|32|36|40|48", null, "In pixels; auto fits it to the screen. Also Ctrl with + - and 0, or two fingers"),
      Item.new(0, "letters", "Letters", "letters \%", "smooth|pixel", "smooth|pixels, like an old terminal", "A font of your own, with letters of the same width: letters /home/documents/Name.ttf, in the terminal"),
      Item.new(0, "scanlines", "Scan lines", "scanlines \%", "on|off", "on, like a glass tube|off", "Dark lines over everything. They belong to the pixel letters, but go with both"),
      Item.new(0, "topbar", "Top bar", "topbar \%", "edges|centered", "its contents at the edges of the screen|its contents in the middle", "For a wide screen: from 200 columns on they stay together in the middle"),
      Item.new(0, "video", "Drawing", "video \%", "fast|safe", "fast|safe, through the firmware", "Safe is slower. Only for a screen that shows rubbish"),
      Item.new(0, "toasts", "Notifications", "notify \%", "on|off", "come up in the corner|only go into the list", "The list is in the menu of the clock. Warnings always come up"),
      Item.new(0, "brightness", "Brightness", "brightness \%", 1..100, null, "Of the screen, if the firmware of the PC offers it"),
      Item.new(1, "monitor", "Monitor", "monitor \%", "beside|both|only|laptop", "beside the laptop|the same on every screen|only the monitor|only the laptop", "A second screen, at USB-C or HDMI. Also Start+M"),
      Item.new(1, "side", "It stands", "monitor beside \%", "right|above|left|below", "to the right|above|to the left|below", "The pointer goes over to it there. In the picture a screen can be moved with the pointer or a finger"),
      Item.new(1, "main", "Main screen", "monitor main \%", "laptop|monitor", "the laptop|the monitor", "The login page and the terminals come there first"),
      Item.new(1, "monitor-window", "In a window", "monitor window", null, null, "Enter opens this as a window; it also looks for a monitor that was plugged in later. Also Start+Shift+M"),
      Item.new(1, "resolution", "Resolution", "res \%", null, null, "Of the screen that this is on. Choose with the arrows, then press Enter. It goes back by itself if the screen stays dark"),
      Item.new(1, "turn-auto", "Turns by itself", "monitor turn auto \%", "on|off", null, "The laptop's own picture, when it is folded into a tent or a tablet and back. By the sensors of the laptop; hardware shows what they say"),
      Item.new(1, "turn", "Upside down", "monitor turn \%", "on|off", null, "The laptop's own screen, standing like a tent or folded; on a desktop PC the monitor that this is on. Each one by itself: in a window, above. Also Start+T"),
      Item.new(1, "monitor-auto", "By itself", "monitor auto \%", "on|off", "it comes on when it is plugged in|it waits for: monitor find", "On laptops with AMD Ryzen 4000 to 7030. It comes back the way the screens stood last time"),
      Item.new(4, "sound", "Sound", "volume \%", "on|mute", "on|off", "Of everything. Also the key for it on the laptop"),
      Item.new(4, "volume", "Volume", "volume \%", 0..100, null, "Also the keys for it on the laptop, and volume in the terminal"),
      Item.new(4, "output", "Comes out of", "sound output \%", null, null, "Auto: headphones when they are plugged in or connected, otherwise the speakers. Also in quick settings, and sound output in the terminal"),
      Item.new(4, "devices", "Devices", "devices window", null, null, "Enter opens the list of everything in and on this PC, with a switch for each"),
      Item.new(4, "blips", "Notifications", "sound blips \%", "on|off", "make a sound|are silent", "The tone when a message comes up in the corner"),
      Item.new(4, "jingle", "Jingle", "sound jingle \%", "on|off", "plays when sildenOS starts|off", "Four seconds like from a synthesizer of the eighties"),
      Item.new(2, "pointer", "Pointer", "mouse \%", "on|off", null, "Off: no mouse, touchpad or touch at all. The keyboard brings it back"),
      Item.new(2, "speed", "Pointer speed", "mouse speed \%", 1..40, null, "How far the pointer goes, for the mouse and the touchpad"),
      Item.new(2, "follow", "Keys follow it", "mouse follow \%", "on|off", "the window that the pointer comes into gets the keys|a click gives a window the keys", "Start+arrows work with both. To another screen the keys always go along"),
      Item.new(2, "scroll", "Scroll direction", "mouse scroll \%", "natural|classic", "natural: the text follows the fingers|classic: the fingers move the window", "For two fingers on the touchpad"),
      Item.new(2, "scroll-speed", "Scroll speed", "mouse scroll \%", 1..40, null, "For two fingers on the touchpad"),
      Item.new(2, "gestures", "Gestures", "mouse gestures \%", "on|off", null, "Two fingers scroll and pinch. Off: the touchpad is a simple mouse"),
      Item.new(2, "touchpad", "Touchpad", "mouse touchpad \%", "on|off", null, "sildenOS's own touchpad driver"),
      Item.new(2, "firmware-mice", "Firmware's mice", "mouse firmware \%", "on|off", null, "Mice that the PC's firmware drives, such as USB mice"),
      Item.new(3, "layout", "Layout", "keymap \%", "no|no-mac|us", "Norwegian|Norwegian, Apple's keyboard|US", "What the keys write. Firefox, Discord and Steam take it from their next start on"),
      Item.new(3, "keyboard", "Laptop keyboard", "keyboard \%", "own|firmware", "sildenOS's own driver|the firmware's driver", "The own driver knows every key of the layout and Start. For USB: keyboard usb own or firmware, in the terminal"),
      Item.new(3, "keys", "Keys for everything", "config", null, null, "Enter opens /home/config/sildenOS.conf: other keys, these settings and colors of your own, all in one file"),
      Item.new(5, "power", "Speed", "power \%", "auto|quiet|full", "auto: quick, but cool|quiet: cool and silent, slower|full: as fast as the heat allows", "What the processor may do"),
      Item.new(5, "fan", "Fan", "fan \%", "auto|max|firmware", "auto: extra cooling when hot|max: extra cooling all the time|only the laptop itself", "The laptop runs its fan by itself; sildenOS can ask for more"),
      Item.new(5, "lid", "Closing the lid", "lid \%", "sleep|nothing", "saves everything and switches off|does nothing", "Opening it starts where you left off, if the firmware has Flip to Start on"),
      Item.new(5, "cores", "Processor threads", "cores \%", "all|cores|off", "all|one on every core|only the main core", "All is the fastest"),
      Item.new(5, "swap", "Swap space", "swap \%", "off|auto|4|8|16|32", "off|automatic|4 GB|8 GB|16 GB|32 GB", "Of the disk, encrypted, for what does not fit into the memory: of Firefox, Steam and programs for Linux. automatic: as much as is needed, and nothing when nothing is"),
      Item.new(6, "wifi", "Wi-Fi", "wifi \%", "on|off", null, "On joins the saved network by itself. Switching it on can take some seconds"),
      Item.new(6, "bluetooth", "Bluetooth", "bluetooth \%", "on|off", null, "For keyboards and mice. What is paired comes back by itself"),
      Item.new(6, "bluetooth-window", "Bluetooth devices", "bluetooth window", null, null, "Enter opens the window for pairing keyboards and mice. Also Start+K"),
      Item.new(6, "wifi-choose", "Choose a network", "!wifi connect", null, null, "Enter looks for networks and asks for the password, in the terminal"),
      Item.new(6, "country", "Wi-Fi country", "wifi country \%", "NO|SE|DK|FI|IS|DE|FR|NL|GB|US", "Norway|Sweden|Denmark|Finland|Iceland|Germany|France|Netherlands|United Kingdom|United States", "Every country has its own rules for channels and power. Another one: wifi country XX"),
      Item.new(6, "firewall", "Firewall", "firewall \%", "on|off", "on|off until the next start", "What may pass: type firewall in the terminal"),
      Item.new(6, "updates", "Look for updates", "update notify \%", "on|off", "once a day|never", "Only says that there is a new version. update installs it"),
      Item.new(7, "browser", "Browser (F5)", "browser \%", "firefox|silden", "Firefox|sildenWEB", "sildenWEB is small and starts at once; Firefox can do everything"),
      Item.new(7, "share", "Firefox may use", "browser share \%", "home|downloads|off", "/home|only /home/downloads|none of your files", "Counts from the next start of Firefox"),
      Item.new(7, "js", "JavaScript in sildenWEB", "js \%", "on|off", null, "From the next page on. Firefox has its own settings"),
      Item.new(7, "claude", "Claude Code connected", "claude stay \%", "on|off", null, "claude.ai/code can choose this PC, after every start too. The first time: claude connect, in the terminal"),
      Item.new(7, "claude-window", "Claude Code", "claude window", null, null, "Enter opens its window: how it is, signing in, and opening it here"),
      Item.new(8, "lock-after", "Lock by itself", "lock after \%", "off|1|2|5|10|15|30|60", "never|after 1 minute|after 2 minutes|after 5 minutes|after 10 minutes|after 15 minutes|after 30 minutes|after an hour", "When nobody uses the PC"),
      Item.new(8, "lock-now", "Lock now", "lock", null, null, "Enter locks the PC. Also Start+L"),
      Item.new(8, "password", "Password", "user password", null, null, "Enter opens the form"),
      Item.new(8, "fingerprint", "Fingerprint", "!fingerprint add", null, null, "Enter adds a finger. It opens the lock screen; after a start the password comes first. fingerprint test | remove"),
      Item.new(8, "name", "User name", "user name", null, null, "Enter opens the form")
    ]
    return __all
  }
  static find(id) { all.where {|i| i.id == id }.toList[0] }
  static group(g) { g == 9 ? programs : all.where {|i| i.group == g }.toList }

  // what starts with the PC: Claude Code, and the programs in /home/programs
  static programs {
    if (__programs == null) {
      __programs = [Item.new(9, "claude-boot", "Claude Code", "claude boot \%", "on|off", "starts with the PC|only when you open it", "In the first terminal, with the last chat, as claude --continue does"),
        Item.new(9, "firefox-boot", "Firefox", "browser boot \%", "on|off", "starts with the PC|only when you open it", "It is ready sooner then, but takes memory"),
        Item.new(9, "steam-boot", "Steam", "steam boot \%", "on|off", "starts with the PC|only when you open it", "After you have signed in, without its window: its icon in the top bar shows it"),
        Item.new(9, "discord-boot", "Discord", "discord boot \%", "on|off", "starts with the PC|only when you open it", "After you have signed in, without its window: its icon in the top bar shows it")] + Programs.names.map {|n| Item.new(9, "program", n, "programs boot \"%(n)\" \%", "on|off", "starts with the PC|only when you open it", "Programs in /home/programs") }.toList
    }
    return __programs
  }
  static boots(name) {
    if (__boots == null) __boots = Text.lower(File.read("/system/programs.cfg") || "").replace("\r", "").split("\n")
    return __boots.contains(Text.lower(name))
  }
  // what the settings are called in the file, under the words above
  static keys {
    if (__keys == null) {
      __keys = {
        "theme": "theme", "wallpaper": "wallpaper", "size": "text size", "letters": "letters", "scanlines": "scan lines", "topbar": "top bar", "video": "drawing", "toasts": "notifications", "brightness": "brightness",
        "monitor": "monitor", "side": "monitor side", "main": "main screen", "resolution": "resolution", "turn-auto": "turns by itself",
        "sound": "sound", "volume": "volume", "blips": "notifications", "jingle": "jingle",
        "pointer": "pointer", "speed": "pointer speed", "scroll": "scroll direction", "scroll-speed": "scroll speed", "gestures": "gestures", "follow": "keys follow it", "touchpad": "touchpad", "firmware-mice": "firmware mice",
        "layout": "layout", "keyboard": "driver", "power": "speed", "fan": "fan", "lid": "lid", "cores": "threads", "swap": "swap",
        "wifi": "wi-fi", "bluetooth": "bluetooth", "country": "country", "firewall": "firewall", "updates": "look for updates",
        "browser": "browser", "firefox-boot": "firefox with the pc", "steam-boot": "steam with the pc", "discord-boot": "discord with the pc", "share": "firefox files", "js": "javascript", "claude": "claude code", "lock-after": "lock after"
      }
    }
    return __keys
  }
  static inFile(word) { all.where {|i| words[i.group] == word && i.key != null }.toList }
  static named(word, key) {
    for (i in inFile(word)) {
      if (i.key == key) return i
    }
    return null
  }
  static forget() {                                   // they may have changed
    __programs = null
    __boots = null
  }
}
