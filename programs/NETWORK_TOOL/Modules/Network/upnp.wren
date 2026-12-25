// UPnP: the description a device gives of itself, and what the router tells about the line and the ports it has opened.
import "silden" for Net, Sys
import "Modules/Core/text" for Xml, Url

class Description {
  // name, maker, model, type, serial, firmware, page: all "" when the device does not say
  static read(base, s) {
    var model = Xml.tag(s, "modelName")
    var n = Xml.tag(s, "modelNumber")
    if (n != "" && !model.contains(n)) model = model == "" ? n : model + " " + n
    var type = Xml.tag(s, "deviceType").split(":")
    return {"name": Xml.tag(s, "friendlyName"), "maker": Xml.tag(s, "manufacturer"), "model": model, "about": Xml.tag(s, "modelDescription"), "type": type.count > 3 ? type[3] : "", "firmware": Xml.tag(s, "softwareVersion"), "page": Url.join(base, Xml.tag(s, "presentationURL"))}
  }
}

// Asks a router everything it tells without a password. Looks at done now and then; afterwards read value(...) and maps.
class Igd {
  construct new(location) {
    _at = location
    _values = {}
    _maps = []
    _ask = []
    _error = ""
    _f = Net.get(location)
    _from = Sys.ticks
  }
  value(k) { _values[k] || "" }                      // like "NewExternalIPAddress"
  maps { _maps }                                     // the ports it lets in: [protocol, outer port, address, inner port, what for]
  about { _about }                                   // see Description
  error { _error }
  found { _wan != null }
  done {
    if (_over) return true
    if (!_f.done) {
      if (Sys.ticks - _from < 6000) return false
      _f.cancel()
      if (_about == null) _error = "the router does not answer"
      return next_()
    }
    if (_about == null) {
      if (!_f.ok) {
        _error = _f.error == "" ? "status %(_f.status)" : _f.error
        _over = true
        return true
      }
      var s = _f.body
      _about = Description.read(_at, s)
      _wan = service_(s, "WANIPConnection") || service_(s, "WANPPPConnection")
      _line = service_(s, "WANCommonInterfaceConfig")
      if (_wan != null) for (a in ["GetExternalIPAddress", "GetStatusInfo"]) _ask.add([_wan, a, ""])
      if (_line != null) for (a in ["GetCommonLinkProperties", "GetTotalBytesReceived", "GetTotalBytesSent"]) _ask.add([_line, a, ""])
      if (_wan != null) _ask.add([_wan, "GetGenericPortMappingEntry", 0])
      return next_()
    }
    if (_f.ok) {
      var s = _f.body
      if (_now[1] == "GetGenericPortMappingEntry") {
        if (s.contains("NewExternalPort")) {
          _maps.add([Xml.tag(s, "NewProtocol"), Xml.tag(s, "NewExternalPort"), Xml.tag(s, "NewInternalClient"), Xml.tag(s, "NewInternalPort"), Xml.tag(s, "NewPortMappingDescription")])
          if (_maps.count < 64) _ask.insert(0, [_wan, _now[1], _maps.count])
        }
      } else {
        for (k in ["NewExternalIPAddress", "NewConnectionStatus", "NewUptime", "NewWANAccessType", "NewPhysicalLinkStatus", "NewLayer1DownstreamMaxBitRate", "NewLayer1UpstreamMaxBitRate", "NewTotalBytesReceived", "NewTotalBytesSent"]) {
          var v = Xml.tag(s, k)
          if (v != "") _values[k] = v
        }
      }
    }
    return next_()
  }
  next_() {
    if (_ask.count == 0) {
      _over = true
      return true
    }
    _now = _ask.removeAt(0)
    var s = _now[0]
    var arg = _now[2] == "" ? "" : "<NewPortMappingIndex>%(_now[2])</NewPortMappingIndex>"
    var body = "<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:%(_now[1]) xmlns:u=\"%(s[0])\">%(arg)</u:%(_now[1])></s:Body></s:Envelope>"
    _f = Net.post(s[1], body, "Content-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"%(s[0])#%(_now[1])\"\r\n")
    _from = Sys.ticks
    return false
  }
  service_(s, name) {                                // [type, where to ask]
    var i = s.indexOf("service:" + name + ":")
    if (i < 0) return null
    var u = Url.join(_at, Xml.tag(s, "controlURL", i))
    return u == "" ? null : ["urn:schemas-upnp-org:service:%(name):%(s[i + 9 + name.bytes.count])", u]
  }
}
