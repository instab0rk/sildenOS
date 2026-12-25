// Words from elsewhere: what devices and servers send is cleaned before it is shown or kept, and pieces are picked out of it.
class Words {
  // one line of plain text, at most n characters: no signs that change colours, no line breaks
  static clean(s, n) {
    if (s == null) return ""
    var o = []
    var gap = false
    for (c in s.codePoints) {
      if (c == 32 || c == 9 || c == 10 || c == 13) {
        gap = o.count > 0
      } else if (c > 32 && c != 127 && !(c >= 128 && c < 160)) {
        if (gap) o.add(" ")
        gap = false
        o.add(String.fromCodePoint(c))
        if (o.count >= n) break
      }
    }
    return o.join()
  }
  static lower(s) { s.codePoints.map {|c| String.fromCodePoint(c < 0 ? 63 : (c >= 65 && c <= 90 ? c + 32 : c)) }.join() }
  static upper(s) { s.codePoints.map {|c| String.fromCodePoint(c < 0 ? 63 : (c >= 97 && c <= 122 ? c - 32 : c)) }.join() }
  // small letters and figures with single spaces between, and one at each end: " tp link systems "
  static plain(s) {
    var o = [" "]
    for (c in s.codePoints) {
      if (c >= 65 && c <= 90) c = c + 32
      if ((c >= 97 && c <= 122) || (c >= 48 && c <= 57) || c > 160) {
        o.add(String.fromCodePoint(c))
      } else if (o[-1] != " ") {
        o.add(" ")
      }
    }
    if (o[-1] != " ") o.add(" ")
    return o.join()
  }
  // is w in s (from plain)? Words of up to four letters, and those with "=" in front, must stand alone: "ring" is not in "engineering"
  static has(s, w) { w.startsWith("=") ? s.contains(" " + w[1..-1] + " ") : (w.count < 5 ? s.contains(" " + w + " ") : s.contains(w)) }
  static wrap(s, w) {
    var l = []
    var line = ""
    for (word in s.split(" ")) {
      while (word.count > w) {
        if (line != "") l.add(line)
        line = ""
        l.add(word.take(w).join())
        word = word.skip(w).join()
      }
      if (line == "") {
        line = word
      } else if (line.count + 1 + word.count <= w) {
        line = line + " " + word
      } else {
        l.add(line)
        line = word
      }
    }
    if (line != "" || l.count == 0) l.add(line)
    return l
  }
}

class Xml {
  // what is between <name> and </name>, looked for from i on; "" when it is not there
  static tag(s, name) { tag(s, name, 0) }
  static tag(s, name, i) { Words.clean(raw(s, name, i).replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", "\"").replace("&#39;", "'").replace("&apos;", "'").replace("&amp;", "&"), 80) }
  static raw(s, name, i) {
    while (i < s.bytes.count) {
      i = s.indexOf("<" + name, i)
      if (i < 0) return ""
      i = i + 1 + name.bytes.count
      if (i >= s.bytes.count) return ""
      var c = s.bytes[i]
      if (c == 62 || c == 32) {
        var a = s.indexOf(">", i)
        if (a < 0 || a + 1 >= s.bytes.count) return ""
        var b = s.indexOf("</" + name, a)
        return b <= a + 1 ? "" : s[a + 1...b]
      }
    }
    return ""
  }
}

class Url {
  // "192.168.1.1:5000" of http://192.168.1.1:5000/x.xml, "" when it is no plain http address
  static host(u) {
    if (!u.startsWith("http://")) return ""
    var e = u.indexOf("/", 7 < u.bytes.count ? 7 : 0)
    return e < 7 ? u[7..-1] : u[7...e]
  }
  static ip(u) { host(u).split(":")[0] }
  // a link in a device's description, only if it stays with the device
  static join(base, link) {
    if (link.startsWith("http://")) return ip(link) == ip(base) ? link : ""
    if (link.contains("://") || link == "") return ""
    return "http://" + host(base) + (link.startsWith("/") ? "" : "/") + link
  }
}
