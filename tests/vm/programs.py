#!/usr/bin/env python3
"""/home/programs and NETWORK_TOOL: starting, stopping, making and changing programs; then the tool on a pretended home network (tests/vm/lan.py) and its
speed test against this PC. Needs root for port 80."""
import re, shutil, sys, http.server, threading
from vm import *
from lan import Lan
def ok(s): print('  ok  ', s, flush=True)
clean = lambda s: re.sub('\x01.', '', s).replace('\r', '')
def out(cmd, w='$ ', t=30): v.key('f1'); time.sleep(.4); m = len(v.text()); v.run(cmd, w, t); time.sleep(.3); return clean(v.text()[m:])
D = '/home/programs/NETWORK_TOOL/Data/'
def data(f):                                                                                       # the folder has a name that tells nothing; cat opens what this PC has encrypted
    if not data.at: r = re.findall(r'\b[0-9a-f]{16}\b', out(f'ls {D}Networks')); data.at = r[-1] if r else ''
    return out(f'cat {D}Networks/{data.at}/{f}') if data.at else ''
data.at = ''
def raw(mark):                                                                                     # what somebody sees who has only the disk
    T = B/'data'; shutil.rmtree(T, ignore_errors=True); T.mkdir(); d = open(B/'usb.img', 'rb').read(1 << 20); import struct; o = [struct.unpack_from('<Q', d, 1024 + 128*i + 32)[0]*512 for i in range(8) if any(d[1024 + 128*i:1040 + 128*i])]
    for x in o: subprocess.run(['mcopy', '-s', '-n', '-i', f"{B/'usb.img'}@@{x}", '::/home/programs/NETWORK_TOOL/Data', str(T)], capture_output=True)
    f = [p for p in T.rglob('*') if p.is_file()]; assert len(f) > 3, (o, f); n = [str(p.relative_to(T)) for p in f]; s = [p for p in f if p.name != 'settings.txt']
    assert s and all(p.read_bytes()[:12] == b'SILDENSEALED' for p in s), n; assert not [m for m in mark if any(m.encode() in p.read_bytes() for p in f) or m in ' '.join(n)], n
def until(f, t, what):
    e = time.time() + t
    while time.time() < e:
        if f(): return
        time.sleep(1)
    v.shot('timeout'); print(clean(v.text())[-1500:]); v.quit(); raise SystemExit('TIMEOUT: ' + what)
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(s, *a): pass
    def do_GET(s): b = b'ip=203.0.113.2\nloc=NO\n' if 'trace' in s.path else b'x' * 10_000_000; s.send_response(200); s.send_header('Content-Type', 'text/plain'); s.send_header('Content-Length', str(len(b))); s.end_headers(); s.wfile.write(b)
    def do_POST(s): n = int(s.headers['Content-Length']); s.server.got += len(s.rfile.read(n)); s.send_response(200); s.send_header('Content-Length', '0'); s.end_headers()
class S(http.server.ThreadingHTTPServer):
    got = 0
    def handle_error(s, *a): pass
def reset(): subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
# ---- programs
reset(); L = Lan(47000); VM.more = L.args; v = VM('usb', '--full', '--net', 'off'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ '); assert 'NETWORK_TOOL' in out('programs'); out('programs new Test'); v.key('f6'); time.sleep(4); v.shot('pr_list')
m = len(v.text()); out('test'); time.sleep(.5); v.shot('pr_test'); assert 'did not start' not in v.text()[m:]; out("echo 'nonsense(' > /home/programs/Test/x.wren"); v.run('edit /home/programs/Test/main.wren'); time.sleep(.8); v.key('ctrl', 'home'); v.key('ctrl', 's'); time.sleep(.8); v.shot('pr_saved')
v.type('import "x" for Y\n'); v.key('ctrl', 's'); time.sleep(1); v.shot('pr_error'); v.key('up'); v.key('shift', 'end'); v.key('delete'); v.key('ctrl', 's'); time.sleep(1); assert 'TEST' in out('test').upper(); out('programs stop test'); assert 'There is no program called nix' in out('programs open nix'); assert 'unknown command' in out('nix'); # Tab: commands, what follows them, names of programs, files with a space, and the possibilities when there are several
def tab(typed, want): x = out(typed); assert want in x, (typed, x)
out('network_tool'); tab('pkil\tnetw\t', 'NETWORK_TOOL was stopped'); tab('netw\t', 'network_tool'); v.key('f1'); tab('programs sto\tNETW\t', 'programs stop network_tool'); tab('pkill network_tool', 'is not running'); tab('programs bo\ttest o\t', 'programs boot test o'); v.key('ctrl', 'c'); tab('keym\t\t', 'keymap '); v.key('ctrl', 'c')
out('mkdir "/home/two words"'); out('echo hello > "/home/two words/f.txt"'); tab('cat /home/two\tf\t', 'hello'); m = len(v.text()); v.key('f1'); v.type('wifi \t'); time.sleep(.5); x = clean(v.text()[m:]); assert 'forget' in x and 'country' in x, x; v.shot('pr_tab'); v.key('ctrl', 'c'); ok('Tab completes; pkill stops a program')
# plist, SILDSCOPE: a busy program is seen, and stopped from there
out('programs new Busy'); out("echo 'import \"silden\" for Timer, Sys' > /home/programs/Busy/main.wren"); out("echo 'Timer.every(20) {' >> /home/programs/Busy/main.wren"); out("echo 'var t = Sys.ticks + 60' >> /home/programs/Busy/main.wren"); out("echo 'while (Sys.ticks < t) {}' >> /home/programs/Busy/main.wren"); out("echo '}' >> /home/programs/Busy/main.wren")
out('busy'); out('network_tool'); out('sildscope'); time.sleep(4); v.shot('ht_1'); x = out('plist'); r = re.search(r'Busy +program +(\d+)\.\d%', x); assert r and int(r[1]) >= 20 and 'sildenOS' in x and 'ui.wren' in x and 'SILDSCOPE' in x and 'NETWORK_TOOL' in x, x
names = sorted(re.findall(r'^ *\d+  (\S+)', x, re.M), key=str.lower); i = names.index('Busy'); v.key('f1'); v.run('sildscope'); time.sleep(1); v.key('n'); v.key('home'); [v.key('down') for _ in range(i)]; v.key('k'); time.sleep(.5); v.shot('ht_2'); v.key('y'); time.sleep(1.5); v.shot('ht_3'); x = out('plist'); assert 'Busy' not in x and 'NETWORK_TOOL' in x, x
r = re.search(r'(\d+)  NETWORK_TOOL', x); assert 'NETWORK_TOOL was stopped' in out('pkill ' + r[1]); assert 'part of sildenOS' in out('pkill ui.wren'); v.run('sildscope'); time.sleep(.5); v.key('q'); time.sleep(1.5); x = out('plist'); assert 'SILDSCOPE' not in x, x; ok('plist and SILDSCOPE: what is busy, stopping it, and SILDSCOPE itself')
ok('programs: list, new, by name, changed while running, an error, stopped')
# ---- the tool at home
out('network_tool'); time.sleep(8); assert len(L.asked) <= 1 and not [x for x in L.log if x[0] == 'syn' or x[0] == 'web'], (L.asked, L.log[-5:]); v.key('f7'); time.sleep(.5); v.shot('nt_0before'); ok('it asks nobody before R is pressed')
v.key('r'); until(lambda: '192.168.1.66' in data('devices.txt'), 60, 'the devices'); time.sleep(3); t = data('devices.txt')
for w in ('28:87:BA:11:22:33\t192.168.1.1\trouter', 'Stua\t\tspeaker', 'Brother HL-L2350\t\tprinter', 'DISKSTATION', 'iPhone-til-Kari', '192.168.1.50\tsildenOS'): assert w in t, (w, t)
assert 'router' not in out('firewall').split('Blocked')[-1]; ok('six devices, with names from the name server, mDNS and NetBIOS; the firewall has nothing to complain about')
until(lambda: data('devices.txt').count('looked=') >= 6, 60, 'what the devices are'); t = data('devices.txt')
for w in ('model=Archer AX55', 'model=Sonos One S18', 'maker=Sonos, Inc.', 'firmware=79.1-52020', 'model=Brother HL-L2350DW series', 'place=Kontor', 'description=Brother NC-8900h', 'title=Hikvision & login', 'workgroup=WORKGROUP', 'ttl=64', 'page=http://192.168.1.66/', 'upnp type=ZonePlayer'): assert w in t, (w, t)
assert '\t62078' in t and '23 80 554' in t, t; x = out('get http://192.168.1.1:5000/x.xml'); assert 'firewall blocks port 5000' in x, x; ok('what they are: over mDNS, UPnP, SNMP, their web pages and open ports')
v.key('f7'); time.sleep(.5); v.key('1'); time.sleep(.5); v.shot('nt_1'); v.key('right'); v.key('down'); time.sleep(.5); v.shot('nt_1b'); v.key('pgdn'); time.sleep(.6); v.shot('nt_1c'); v.key('2'); v.key('home'); v.key('down'); v.key('down'); v.key('l'); v.type('Printer upstairs\n'); v.key('g'); v.type('Loft\n'); v.key('p'); time.sleep(4); v.shot('nt_2'); v.key('ret'); time.sleep(.5); v.shot('nt_2a'); v.key('esc'); v.key('e'); time.sleep(1); t = data('devices.txt'); assert 'Printer upstairs' in t and '80 631 9100' in t and 'room=Loft' in t, t; x = out('ls /home/documents'); assert 'devices-20' in x, x; ok('a name and a room of your own, open ports, the list as a file')
v.key('f7'); v.key('4'); v.key('spc'); time.sleep(7); v.shot('nt_4'); v.key('8'); v.key('ret'); time.sleep(12); v.shot('nt_8'); assert 'Checked: grade' in data('events.txt'); assert '23 80 554' in data('devices.txt'); assert all(n > 0 for n in [sum(1 for x in L.log if x[0] == 'syn' and x[1] == h) for h in L.HOSTS]); x = data('audit.txt'); assert 'The router lets the internet in to DISKSTATION, port 25565' in x and 'You have not said which devices are yours' in x, x; v.key('f7'); v.key('8'); v.key('a'); time.sleep(1); assert data('devices.txt').count('approved=yes') >= 5; ok('path and security check, a port that the router lets in, approving')
L.internet = False; time.sleep(8); L.internet = True; L.HOSTS['192.168.1.77'] = dict(mac='00:17:88:AA:00:77', ports=[80, 443]); v.key('f7'); v.key('1'); v.key('r'); time.sleep(12); t = data('events.txt'); assert 'The internet is gone, the router answers' in t and 'The internet is back after' in t and 'New on the network: 192.168.1.77  00:17:88:AA:00:77  Philips' in t, t; ok('an outage and a new device are noted')
L.spoof = '02:66:66:66:66:66'; v.key('f7'); v.key('r'); time.sleep(12); t = data('events.txt'); assert "The router's hardware address was 28:87:BA:11:22:33 and is 02:66:66:66:66:66 now" in t, t; ok('a false router is noticed'); L.spoof = None
v.key('f7'); v.key('9')
def tool(name, typed, wait):                                                                       # names are in order from the top; back to the top first
    names = ['Port scan', 'Router', 'SNMP', 'Wake', 'Free', 'Stays', 'Maker', 'Subnet', 'Networks', 'Report', 'Health']
    for _ in range(tool.at, names.index(name)): v.key('down')
    tool.at = names.index(name); v.key('ret'); time.sleep(.3)
    if typed: v.key('ctrl', 'u'); v.type(typed + '\n')
    time.sleep(wait)
tool.at = 0; tool('Port scan', '192.168.1.30 1-1024', 7); tool('Router', '', 5); v.shot('nt_9'); tool('SNMP', '192.168.1.21', 6); tool('Free', '', 1); tool('Stays', '', 1); tool('Networks', '', 1); tool('Report', '', 2); tool('Health', '', 16); v.shot('nt_9a')
t = out('cat /home/documents/network-Cable-112233-' + time.strftime('%Y-%m-%d') + '.txt'); assert all(w in t for w in ('Sonos One S18', 'TP-Link Archer AX55', 'in Loft', 'The internet is gone')), t; v.key('f7'); ok('tools and the report')
v.key('0'); time.sleep(.5); v.shot('nt_0'); v.key('7'); time.sleep(.5); v.shot('nt_7'); v.key('t'); time.sleep(.5); v.shot('nt_t'); assert '#' in out(f'cat {D}Networks/{data.at}/presence/' + time.strftime('%Y-%m-%d') + '.txt'); v.key('f7'); v.key('h'); time.sleep(.5); v.shot('nt_h'); assert 'stopped after an error' not in v.text() and 'Error:' not in clean(v.text()).split('stopped')[0][-0:]; v.quit(); raw(['192.168.1', '28:87:BA', 'Sonos', 'Cable-112233', 'Kari']); ok('on the disk all of it is encrypted, the names of the networks too')
# ---- speed, start with the PC, what is saved stays
srv = S(('0.0.0.0', 80), H); threading.Thread(target=srv.serve_forever, daemon=True).start(); VM.more = []; reset(); v = VM('usb', '--full'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ '); time.sleep(3); out(f'mkdir {D}'); out(f'mkdir {D}Networks'); out(f'mkdir {D}Networks/Old-AABBCC'); out(f"echo '11:22:33:44:55:66 plain' > {D}Networks/Old-AABBCC/devices.txt"); out('network_tool'); time.sleep(3); data.at = ''; x = out(f'ls {D}Networks'); assert 'Old-AABBCC' not in x, x; v.key('f7'); time.sleep(.3); v.key('r'); time.sleep(1); v.key('f1'); out(f"echo 'speed=http://10.0.2.2' >> {D}settings.txt"); v.run('programs stop network_tool', '$ '); out('network_tool'); time.sleep(2); v.key('r'); time.sleep(6); v.key('1'); time.sleep(.5); v.shot('nt_public'); v.key('6'); v.key('ret'); time.sleep(12); v.shot('nt_6a'); time.sleep(14); v.shot('nt_6')
at = [x for x in set(re.findall(r'\b[0-9a-f]{16}\b', out(f'ls {D}Networks'))) if 'Cable-000202' in out(f'cat {D}Networks/{x}/name.txt')]; assert len(at) == 1, at; at = at[0]; t = out(f'cat {D}Networks/{at}/speed.txt'); r = re.search(r'\t(\d+)\t(\d+)\t', t); assert r and int(r[1]) > 5e6 and int(r[2]) > 1e6 and srv.got > 1e6, (t, srv.got); ok(f'speed test: {int(r[1])/1e6:.0f} Mbit/s down, {int(r[2])/1e6:.0f} up, in the emulator')
assert 'starts with the PC' in out('programs boot network_tool'); v.run('reboot'); v.wait('READY', 120); time.sleep(3); v.shot('nt_boot'); assert 'http://10.0.2.2' in out(f'cat {D}settings.txt') and '\t' in out(f'cat {D}Networks/{at}/speed.txt'); assert 'NETWORK_TOOL was stopped' in out('pkill network_tool')
out('echo NETWORK_TOOL > /system/programs.cfg'); v.run('reboot'); v.wait('READY', 120); time.sleep(3); x = out('pkill network_tool'); assert 'is not running' in x, x; assert 'NETWORK' not in out('cat /system/programs.cfg').split('programs.cfg')[-1]; v.quit(); ok('a list from before 1.23 does not start it any more'); ok('starts with the PC when told to; settings and results are still there'); raw(['11:22:33:44:55:66', 'Old-AABBCC', 'Cable-000202']); ok('what an older version had saved as text is encrypted now')
print('ALL PASSED')
