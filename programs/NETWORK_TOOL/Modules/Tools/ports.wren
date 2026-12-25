// Which ports are open: a small greeting to each, no more.
import "silden" for Net

class Ports {
  static names { {
    20: "ftp data", 21: "ftp", 22: "ssh", 23: "telnet", 25: "mail", 53: "dns", 80: "web", 81: "web", 88: "kerberos", 110: "mail pop3", 111: "rpc", 135: "windows rpc", 139: "netbios", 143: "mail imap", 161: "snmp", 389: "ldap", 443: "web, encrypted", 445: "shared folders", 515: "printer",
    548: "apple files", 554: "camera video", 587: "mail", 631: "printer", 993: "mail imaps", 995: "mail pop3s", 1080: "proxy", 1400: "sonos", 1433: "sql server", 1723: "vpn pptp", 1883: "mqtt", 1900: "upnp", 2049: "nfs", 3000: "web app", 3128: "proxy", 3306: "mysql", 3389: "remote desktop", 5000: "web / upnp",
    5001: "web, encrypted", 5060: "ip phone", 5357: "windows devices", 5432: "postgres", 5555: "android debug", 5900: "vnc screen", 6379: "redis", 7000: "airplay", 7547: "operator's remote control", 8000: "web", 8008: "chromecast", 8009: "chromecast", 8080: "web", 8081: "web", 8123: "home assistant", 8443: "web, encrypted",
    8883: "mqtt, encrypted", 8888: "web", 9000: "web", 9090: "web", 9100: "printer", 9200: "elasticsearch", 27017: "mongodb", 32400: "plex", 49152: "upnp", 62078: "iphone sync"
  } }
  // open to everybody at home, and why that is worth a thought: [how bad 1-3, why]
  static risky { {
    21: [2, "FTP sends passwords in the clear"], 23: [3, "Telnet has no encryption at all; often how devices are taken over"], 135: [1, "Windows' inner services"], 139: [1, "old Windows file sharing"], 445: [1, "shared folders: check who may open them"],
    554: [2, "a camera's picture may be open to anybody at home"], 1883: [2, "MQTT without encryption"], 3389: [2, "remote desktop"], 5555: [3, "Android debugging: gives full control"], 5900: [2, "VNC: often a weak password or none"],
    6379: [3, "Redis usually has no password"], 7547: [1, "the operator can manage this router"], 9200: [3, "Elasticsearch usually has no password"], 27017: [3, "MongoDB may have no password"], 2049: [2, "NFS trusts addresses, not people"], 1080: [2, "an open proxy"], 3128: [2, "an open proxy"]
  } }
  static name(p) { names[p] || "" }

  // list: ports to try
  construct new(ip, list) {
    _ip = ip
    _left = list.toList
    _total = _left.count
    _going = []
    _open = []
    _closed = 0
    _silent = 0
  }
  static common(ip) { new(ip, names.keys.toList) }
  ip { _ip }
  open { _open }
  closed { _closed }
  silent { _silent }
  progress { _total == 0 ? 1 : 1 - (_left.count + _going.count) / _total }
  done {
    var still = []
    for (p in _going) {
      if (!p.done) {
        still.add(p)
      } else if (p.what == "ok") {
        _open.add(p.port)
      } else if (p.what == "closed") {
        _closed = _closed + 1
      } else {
        _silent = _silent + 1
      }
    }
    _going = still
    while (_going.count < 60 && _left.count > 0) _going.add(Net.tcp(_ip, _left.removeAt(-1), 1200))
    if (_going.count > 0) return false
    _open.sort()
    return true
  }
  stop() {
    for (p in _going) p.cancel()
    _going = []
    _left = []
  }
}
