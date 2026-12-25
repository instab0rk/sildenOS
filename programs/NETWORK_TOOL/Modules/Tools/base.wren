// What every tool is made from. It gets what was typed and a function that takes lines; tick() goes on until it says it is finished.
import "silden" for Net
import "Modules/Core/bytes" for Ip
import "Modules/Network/dns" for Lookup

class Base {
  construct new(text, out) {
    _words = text.split(" ").where {|w| w != "" }.toList
    _say = out
    _step = 0
  }
  words { _words }
  static engine { __engine }                         // for the tools that look at what is known already
  static engine=(e) { __engine = e }
  say(s) { _say.call(s) }
  step { _step }
  step=(v) { _step = v }
  // finds the address of a name first; ready is true when ip is there, failed when there is none
  resolve(name) {
    if (Ip.valid(name)) {
      _ip = name
    } else {
      _look = Lookup.new(Net.info.dns, name, 1)
    }
  }
  ip { _ip }
  ready {
    if (_ip == null && _look != null && _look.done) {
      _ip = _look.value
      if (_ip == null) {
        say("There is no address for that name: %(_look.error)")
        _failed = true
      } else {
        say("Its address is %(_ip)")
      }
      _look = null
    }
    return _ip != null
  }
  failed { _failed == true }
}
