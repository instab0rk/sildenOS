// Bytes and addresses. Messages on the network are strings of bytes here.
class Bytes {
  static make(list) {
    var s = ""
    for (b in list) s = s + String.fromByte(b)
    return s
  }
  static u16(b, i) { b[i] * 256 + b[i + 1] }
  static u32(b, i) { u16(b, i) * 65536 + u16(b, i + 2) }
  // the bytes from i, n of them, as text; anything that is not a letter or sign is left out
  static text(b, i, n) {
    var s = ""
    for (k in i...(i + n).min(b.count)) if (b[k] >= 32 && b[k] != 127) s = s + String.fromByte(b[k])
    return s
  }
}

class Ip {
  static num(s) {
    var p = s.split(".")
    if (p.count != 4) return null
    var n = 0
    for (x in p) {
      var v = Num.fromString(x)
      if (v == null || v < 0 || v > 255 || !v.isInteger) return null
      n = n * 256 + v
    }
    return n
  }
  static text(n) { "%((n / 16777216).floor).%((n / 65536).floor % 256).%((n / 256).floor % 256).%(n % 256)" }
  static valid(s) { num(s) != null }
  static bits(mask) {
    var n = num(mask)
    var k = 0
    while (n != null && n >= 1) {
      k = k + n % 2
      n = (n / 2).floor
    }
    return k
  }
  static network(ip, mask) { num(ip) & num(mask) }
  // every address of the own network; a very large one: only the 256 around this PC
  static hosts(info) {
    var bits = Ip.bits(info.mask).max(24)
    var size = 2.pow(32 - bits)
    var first = (num(info.ip) / size).floor * size
    var l = []
    for (i in 1...(size - 1).max(2)) l.add(text(first + i))
    return l
  }
  static inside(ip, info) { num(ip) != null && network(ip, info.mask) == network(info.ip, info.mask) }
  static private(ip) {
    var n = num(ip)
    if (n == null) return false
    var a = (n / 16777216).floor
    var b = (n / 65536).floor % 256
    return a == 10 || a == 127 || (a == 172 && b >= 16 && b < 32) || (a == 192 && b == 168) || (a == 169 && b == 254)
  }
  static shared(ip) {                                // 100.64.0.0/10: the operator shares one address between customers
    var n = num(ip)
    return n != null && (n / 4194304).floor == 401
  }
}
