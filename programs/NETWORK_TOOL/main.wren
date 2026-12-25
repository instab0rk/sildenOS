// NETWORK_TOOL: devices, connection, path, Wi-Fi, speed, security and tools for your network
import "silden" for Tabs, Timer, Session
import "Modules/App/window" for Window

var window = Window.new()
Tabs.add("NETWORK_TOOL", window, 48)
Timer.every(200) { window.tick() }                   // goes on in the background, whatever tab is open
Session.onSleep { window.save() }
