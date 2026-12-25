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
}
