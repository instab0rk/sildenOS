#!/usr/bin/env python3
"""/home/programs and NETWORK_TOOL: starting, stopping, making and changing programs; then the tool on a pretended home network (tests/vm/lan.py) and its
speed test against this PC. Needs root for port 80."""
import re, sys, http.server, threading
from vm import *
from lan import Lan
def ok(s): print('  ok  ', s, flush=True)
clean = lambda s: re.sub('\x01.', '', s).replace('\r', '')
def out(cmd, w='$ ', t=30): v.key('f1'); time.sleep(.4); m = len(v.text()); v.run(cmd, w, t); time.sleep(.3); return clean(v.text()[m:])
D = '/home/programs/NETWORK_TOOL/Data/'
def data(f): return out(f'cat {D}Networks/Cable-112233/{f}')
def until(f, t, what):
    e = time.time() + t
    while time.time() < e:
        if f(): return
        time.sleep(1)
    v.shot('timeout'); print(clean(v.text())[-1500:]); v.quit(); raise SystemExit('TIMEOUT: ' + what)
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(s, *a): pass
    def do_GET(s): b = b'ip=81.166.1.2\nloc=NO\n' if 'trace' in s.path else b'x' * 10_000_000; s.send_response(200); s.send_header('Content-Type', 'text/plain'); s.send_header('Content-Length', str(len(b))); s.end_headers(); s.wfile.write(b)
    def do_POST(s): n = int(s.headers['Content-Length']); s.server.got += len(s.rfile.read(n)); s.send_response(200); s.send_header('Content-Length', '0'); s.end_headers()
class S(http.server.ThreadingHTTPServer):
    got = 0
    def handle_error(s, *a): pass
def reset(): subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
# ---- programs
reset(); L = Lan(47000); VM.more = L.args; v = VM('usb', '--full', '--net', 'off'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ '); assert 'NETWORK_TOOL' in out('programs'); out('programs new Test'); v.key('f6'); time.sleep(4); v.shot('pr_list')
m = len(v.text()); out('test'); time.sleep(.5); v.shot('pr_test'); assert 'did not start' not in v.text()[m:]; out("echo 'nonsense(' > /home/programs/Test/x.wren"); v.run('edit /home/programs/Test/main.wren'); time.sleep(.8); v.key('ctrl', 'home'); v.key('ctrl', 's'); time.sleep(.8); v.shot('pr_saved')
v.type('import "x" for Y\n'); v.key('ctrl', 's'); time.sleep(1); v.shot('pr_error'); v.key('up'); v.key('shift', 'end'); v.key('delete'); v.key('ctrl', 's'); time.sleep(1); assert 'TEST' in out('test').upper(); out('programs stop test'); assert 'There is no program called nix' in out('programs open nix'); assert 'unknown command' in out('nix'); ok('programs: list, new, by name, changed while running, an error, stopped')
# ---- the tool at home
out('network_tool'); until(lambda: '192.168.1.66' in data('devices.txt'), 60, 'the devices'); time.sleep(3); t = data('devices.txt')
for w in ('28:87:BA:11:22:33\t192.168.1.1\trouter', 'Stua\t\tspeaker', 'Brother HL-L2350\t\tprinter', 'DISKSTATION', 'iPhone-til-Kari', '192.168.1.50\tsildenOS'): assert w in t, (w, t)
assert 'router' not in out('firewall').split('Blocked')[-1]; ok('six devices, with names from the name server, mDNS and NetBIOS; the firewall has nothing to complain about')
v.key('f7'); time.sleep(.5); v.key('1'); time.sleep(.5); v.shot('nt_1'); v.key('2'); v.key('down'); v.key('down'); v.key('l'); v.type('Printer upstairs\n'); v.key('p'); time.sleep(4); v.shot('nt_2'); t = data('devices.txt'); assert 'Printer upstairs' in t and '80 631 9100' in t, t; ok('a name of your own, open ports')
v.key('f7'); v.key('4'); time.sleep(7); v.shot('nt_4'); v.key('8'); v.key('ret'); time.sleep(12); v.shot('nt_8'); assert 'Checked: grade' in data('events.txt'); assert '23 80 554' in data('devices.txt'); assert all(n > 0 for n in [sum(1 for x in L.log if x[0] == 'syn' and x[1] == h) for h in L.HOSTS]); ok('path and security check')
L.internet = False; time.sleep(8); L.internet = True; L.HOSTS['192.168.1.77'] = dict(mac='00:17:88:AA:00:77', ports=[80, 443]); v.key('f7'); v.key('1'); v.key('r'); time.sleep(12); t = data('events.txt'); assert 'The internet is gone, the router answers' in t and 'The internet is back after' in t and 'New on the network: 192.168.1.77  00:17:88:AA:00:77  Philips' in t, t; ok('an outage and a new device are noted')
L.spoof = '02:66:66:66:66:66'; v.key('f7'); v.key('r'); time.sleep(12); t = data('events.txt'); assert "The router's hardware address was 28:87:BA:11:22:33 and is 02:66:66:66:66:66 now" in t, t; ok('a false router is noticed'); L.spoof = None
v.key('f7'); v.key('9')
for i, w in enumerate(['192.168.1.30 1-1024\n', '192.168.1.1\n', 'example.com\n', 'example.com\n', None, '192.168.1.1\n']):
    if w: v.key('ret'); time.sleep(.2); v.key('ctrl', 'u'); v.type(w); time.sleep(7 if i < 2 else 4)
    v.key('down')
v.shot('nt_9'); v.key('0'); time.sleep(.5); v.shot('nt_0'); v.key('7'); time.sleep(.5); v.shot('nt_7'); assert 'stopped after an error' not in v.text() and 'Error:' not in clean(v.text()).split('stopped')[0][-0:]; v.quit()
# ---- speed, start with the PC, what is saved stays
srv = S(('0.0.0.0', 80), H); threading.Thread(target=srv.serve_forever, daemon=True).start(); VM.more = []; reset(); v = VM('usb', '--full'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ '); time.sleep(3); out('network_tool'); time.sleep(3); v.key('f1'); out(f"echo 'speed=http://10.0.2.2' >> {D}settings.txt"); v.run('programs stop network_tool', '$ '); out('network_tool'); time.sleep(6); v.key('1'); time.sleep(.5); v.shot('nt_public'); v.key('6'); v.key('ret'); time.sleep(12); v.shot('nt_6a'); time.sleep(14); v.shot('nt_6')
t = out(f'cat {D}Networks/Cable-000202/speed.txt'); r = re.search(r'\t(\d+)\t(\d+)\t', t); assert r and int(r[1]) > 5e6 and int(r[2]) > 1e6 and srv.got > 1e6, (t, srv.got); ok(f'speed test: {int(r[1])/1e6:.0f} Mbit/s down, {int(r[2])/1e6:.0f} up, in the emulator')
assert 'starts with the PC' in out('programs boot network_tool'); v.run('reboot'); v.wait('READY', 120); time.sleep(3); v.shot('nt_boot'); assert 'http://10.0.2.2' in out(f'cat {D}settings.txt') and '\t' in out(f'cat {D}Networks/Cable-000202/speed.txt'); v.quit(); ok('starts with the PC; settings and results are still there')
print('ALL PASSED')
