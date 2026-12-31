#!/usr/bin/env python3
"""The NVIDIA card for Steam's Linux (src/kernel/gpu.c, linux/gpu), all without one: the guard in that Linux and the one in sildenOS with a card that is only pretended, "gpu check" with an IOMMU and a second graphics card,
NVIDIA's real modules in exactly this kernel, and Steam with it. Needs KVM with virtualization inside, linux/kernel-nvidia, linux/gpu.img (linux/build.sh ... nvidia ...) and linux/steam.img.
SIZE=60G tests/vm/gpu.py [again] [<part> ...]       parts: check guard guard2 guard3 guard4 module steam, and only when asked for: install=<NVIDIA's .run file>, after which module tries NVIDIA's driver too;
files, with FW=<folder with NVIDIA's gsp_ga10x.bin and ucodes_ga10x.bin>: the two go from Steam's disk to sildenOS, for its own driver (gpu native look)"""
import http.server, threading
from ffdisk import *
SLOW = not os.access('/dev/kvm', os.W_OK); T = lambda t: t * 8 if SLOW else t; OPT = ['--cpu', 'max'] if SLOW else []      # without KVM: possible, but slow
CUBE = r'vkcube: (0|124) ' if SLOW else 'vkcube: 0 '                                    # not all pictures in 30 seconds without KVM
want = [a for a in sys.argv[1:] if a != 'again']; part = lambda n: not want or n in want; inst = next((a[8:] for a in want if a.startswith('install=')), 0)
if 'again' not in sys.argv:
    try: prepare('none', ROOT/'linux/test.img')                                 # not Firefox: a file of that name is enough
    except subprocess.CalledProcessError: subprocess.run(['mmd', '-i', disk(), '::/system/linux'], check=True)       # built without linux/system.img
for n in ('steam.img', 'kernel-steam')[:0 if 'again' in sys.argv else 2] + ('kernel-nvidia', 'gpu.img'): subprocess.run(['mcopy', '-o', '-i', disk(), str(ROOT/'linux'/n), '::/system/linux/' + n], check=True)
def gone(p): subprocess.run(['mdel', '-i', disk(), '::' + p], capture_output=True)
gone('/system/linux/pass.cfg'); gone('/system/linux/nvidia.ok'); gone('/system/linux/gpu.used'); put('/system/linux/linux.cfg', b'')
OLDER = 'dma-remap' not in subprocess.run(['qemu-system-x86_64', '-device', 'amd-iommu,help'], capture_output=True, text=True).stdout      # QEMU 8 has no such switch
IOMMU = ['-machine', 'kernel-irqchip=split', '-device', 'amd-iommu,intremap=on' + ('' if OLDER else ',dma-remap=on')]
CARD = lambda kind: ['-device', 'pcie-root-port,id=rp,chassis=5,slot=5,addr=0x10', '-device', kind + ',bus=rp,addr=0.0,multifunction=on', '-device', 'edu,bus=rp,addr=0.1']
def start(more=[], mem=6000): VM.more = more; v = VM('disk', '--mem', str(mem), '--kbd', 'ps2', *OPT); v.wait('READY', T(250)); v.wait('$ ', T(60)); v.run('keymap us', '$ '); assert 'does not implement' not in v.text(), v.text()[-3000:]; return v
def out(v, cmd, w='$ ', t=60): m = len(v.text()); v.run(cmd, w, T(t)); time.sleep(2 if SLOW else 1); return clean(v.text()[m:])
def one(v, r, t):                                                               # one of several
    e = time.time() + t
    while not re.search(r, v.text()[v.mark:]): assert time.time() < e and v.p.poll() is None, v.text()[-2000:]; time.sleep(.2)
def show(t, r): print('\n'.join('       ' + l[:170] for l in dict.fromkeys(t.split('\n')) if re.search(r, l)), flush=True)
if part('check'):
    v = start(); t = out(v, 'gpu check'); show(t, '  (yes|no)  |ready'); assert 'there is an NVIDIA card' in t and 'Not ready' in t and 'not allowed: sildenOS only reads its temperature' in t; t = out(v, 'gpu look'); assert 'The card is not allowed' in t; ok('without a card and an IOMMU: not ready, and nothing happens'); v.quit()
    v = start(IOMMU + CARD('ati-vga,romfile=')); t = out(v, 'gpu check 01:00.0'); show(t, r'  (yes|no)  |ready|screen|graphics|on the|device='); assert 'does not draw on the card 01:00.0' in t and 'is drawn by 00:02.0' in t and 'but that place' not in t and 'the IOMMU looks after it' in t and 'the IOMMU is free' in t and '01:00.0  1002:' in t and '01:00.1  1234:11e8' in t and 'shares nothing' in t, t; ok('with an IOMMU and a second card: which one draws, both parts, their numbers, alone')
    t = out(v, 'gpu check 00:02.0'); show(t, 'draws on|past'); assert 'sildenOS draws on the card 00:02.0' in t and 'past the IOMMU' in t, t; t = out(v, 'gpu allow 00:02.0'); assert 'stays forbidden' in t; ok('the card that sildenOS draws on is refused')
    v.run('gpu allow 01:00.0', '(y/n)', T(60)); t = clean(v.text()[-1500:]); show(t, 'device=|reset=|temp='); assert 'device=01:00.0 1002:' in t and 'device=01:00.1 1234:11e8' in t and 'reset=off' in t and 'steam=on' not in t; v.run('n', 'Nothing was changed'); t = out(v, 'gpu allow 01:00.0 steam'); assert 'Not for Steam yet' in t and '(y/n)' not in t, t; ok('for Steam only after two proper ends of gpu look'); v.quit()
    v = start(IOMMU + CARD('secondary-vga')); t = out(v, 'gpu check 01:00.0'); show(t, 'screen'); assert 'pull the cable' in t; ok('a card with a screen of the firmware is not free'); v.quit()
def every(v, m, t, *w):                                                          # all of these since m, in any order
    e = time.time() + t
    while not all(x in v.text()[m:] for x in w): assert time.time() < e and v.p.poll() is None, (w, v.text()[m:][-3000:]); time.sleep(.2)
    v.mark = len(v.text())
def bad(v, how, w, more=()): m = len(v.text()); v.run('gpu test ' + how); every(v, m, T(150), w, *more); time.sleep(1); t = clean(v.text()[m:]); show(t, 'gpu: |ended|the key|vm: '); return t
def out_(v): v.key('esc'); v.wait('It has ended', T(100)); time.sleep(1)
GUEST, OURS = 'The load was ended: ', 'the PC would be switched off'
if part('guard'):
    v = start()
    def test(how, w, t=60): m = len(v.text()); a = time.time(); v.run('gpu test ' + how, w, T(t)); x = clean(v.text()[m:]); print(f'     {how}: {time.time() - a:.0f} s'); show(x, r'gpu: |degrees|ended|\d s   .*(4|6|7|8)\d\D*C|LINUX @gpu [a-z]'); return x
    t = test('ok', 'It has ended'); assert re.search(r"guard's place: (0 50 1,-15 0 0|-15 0 0,0 50 1),", t), t; assert '250 W at most' in t and 'has to end' not in t and 'load was ended' not in t and re.search(r'180 W +2100 MHz +97%', t) and len(re.findall(r'(?m)^ +\d+ s +\d+\D*C', t)) >= 9, t; ok('values each second, the power limit is set first, then load; the proper end')
    m = len(v.text()); v.run('gpu test hot'); v.wait(GUEST + '7', T(60)); time.sleep(12); t = clean(v.text()[m:]); show(t, r'\d s  |gpu: |ended'); top = max(int(x) for x in re.findall(r'\d s +(\d+)\D*C', t)); assert 75 <= top <= 77 and 'test: the load has ended' in t and re.search(r'22 W +210 MHz +0%', t.split('test: the load has ended')[1]), t; v.key('esc'); v.wait('It has ended', T(30)); time.sleep(1); ok(f'75 degrees: the load is gone, it was {top} at most, and it cools down')
    m = len(v.text()); v.run('gpu test missing'); every(v, m, T(80), 'no reading for 3 seconds', 'test: the load has ended'); every(v, m, T(60), OURS); t = clean(v.text()[m:]); show(t, 'gpu: |ended'); time.sleep(1); ok('no temperature any more: the load is ended after 3 seconds, that Linux switched off, then the PC')
    m = len(v.text()); v.run('gpu test hang'); every(v, m, T(80), 'no reading for 3 seconds', 'test: the load has ended'); every(v, m, T(60), 'is switched off in 30'); time.sleep(2); assert 'still counts down' in out(v, 'gpu test ok'); v.run('gpu stay', 'The PC stays on', T(20)); t = clean(v.text()[m:]); show(t, 'gpu: |ended'); time.sleep(1); ok('nvidia-smi hangs: the same, and gpu stay stops the end')
    m = len(v.text()); v.run('gpu test silent'); v.wait(OURS, T(60)); t = clean(v.text()[m:]); show(t, 'gpu: |ended'); assert 'no values from it for 3 seconds' in t and 'The load was ended' not in t; time.sleep(1); ok('the guard in that Linux is gone: sildenOS switches that Linux off by itself')
    t = test('stuck', OURS, 120); assert 'has 85 degrees' in t or 'stays at' in t; time.sleep(1); ok('it goes on getting hotter: the same')
    t = test('nolimit', 'was not used'); assert 'the power limit could not be set to 250 W' in t and 'the load has begun' not in t; ok('no load without the power limit'); v.run('gpu test ok'); v.wait('180 W', T(60)); time.sleep(3); v.shot('gpu_bar'); assert 'It has ended' not in v.text()[-600:]; v.wait('It has ended', T(60)); time.sleep(1); v.quit()
if part('guard2'):
    v = start()
    t = bad(v, 'ice', 'no reading for 3 seconds', ['test: the load has ended', OURS]); assert 'the key is hidden, 0 in the command line, 0 in the log' in t, t; ok('0 degrees do not count as a value; programs do not see the key')
    bad(v, 'nofan', GUEST + 'the fans stand still', ['test: the load has ended']); out_(v); ok('warm, and the fans stand still: the load is ended')
    bad(v, 'frozen', GUEST + 'the values do not change', ['test: the load has ended']); out_(v); ok('always the same numbers under load: the load is ended')
    t = bad(v, 'forge', 'No values from the graphics card for 6', [OURS]); assert '?gpu 40' in t and 'refused' not in [l for l in t.split('\n') if l.startswith('gpu:')], t; ok('a program that says all is well in place of the guard is not believed')
    t = bad(v, 'crash', 'has crashed', [OURS]); ok('that Linux crashes: the PC is switched off')
    v.run('gpu test silent really'); v.p.wait(T(120)); assert 'the PC is switched off' in clean(v.text())[-3000:]; ok('and really switched off, when it is not only said')
    v = start(); v.run('gpu test freeze'); v.wait('sildenOS hangs now', T(60)); a = time.time(); v.wait(' kernel\n', 200); ok(f'sildenOS hangs: the firmware restarts the PC, after {time.time() - a:.0f} s here (180 with a real card)'); v.quit()
if part('guard3'):
    v = start()
    t = bad(v, 'garbage', GUEST + 'no ', ['test: the load has ended', OURS]); ok('bytes that are no text do not count as a value')
    t = bad(v, 'keep', 'did not let go of the graphics card', [OURS]); assert 'let go of the card' not in ''.join(l for l in t.split('\n') if l.startswith('gpu:')), t; ok('the driver does not let go at the end: that is no proper end')
    t = bad(v, 'slow', 'It has ended'); assert 'has let go of the card' in t and OURS not in t, t; ok('an end that takes 25 seconds is waited for')
    t = bad(v, 'sensor', "but the card's own sensor", ['test: the load has ended']); out_(v); ok("the driver says less than the card's own sensor: the load is ended")
    t = bad(v, 'core', 'does not come back', ['all cores are back now']); assert OURS not in t, t; t = bad(v, 'ok', 'It has ended'); assert 'has let go of the card' in t, t; ok('a core that comes back late: nothing is given away too early, and then all works again')
    v.quit()
if part('guard4'):
    v = start()
    t = bad(v, 'stall', 'It has ended'); assert 'it goes on' in t and 'has to end' not in t and 'load was ended' not in t and 'switched off' not in t, t; ok('the main core is busy for 20 seconds: no false alarm')
    t = bad(v, 'copy', 'It has ended'); n = int(re.search(r'copied (\d+) times', t)[1]); assert 'has to end' not in t and 'load was ended' not in t and 'switched off' not in t, t; ok(f'large files are copied for 45 seconds ({n} times), and the firmware does not restart the PC after 20')
    t = bad(v, 'blind', 'while sildenOS was busy: that Linux is switched off', ['a test: it goes on', OURS]); ok('the main core is busy and the guard in that Linux gone: another core switches that Linux off')
    v.run('gpu test keep really'); v.wait('is switched off in 30', T(90)); v.wait('$ ', T(20)); time.sleep(1); v.run('reboot now'); v.p.wait(T(120)); assert 'switched off instead of restarted' in clean(v.text())[-3000:]; ok('a restart is not enough for a card that was not given back: the PC is switched off')
if inst:
    class H(http.server.SimpleHTTPRequestHandler):
        def do_GET(s): f = open(inst, 'rb'); n = os.path.getsize(inst); s.send_response(200); s.send_header('Content-Length', str(n)); s.end_headers(); __import__('shutil').copyfileobj(f, s.wfile, 1 << 20)
        def log_message(s, *a): pass
    h = http.server.ThreadingHTTPServer(('0.0.0.0', 80), H); threading.Thread(target=h.serve_forever, daemon=True).start(); gone('/system/linux/nvidia.ok'); put('/system/linux/linux.cfg', f'append=nvurl=http://10.0.2.2/x\n'.encode())
    v = start(); v.wait('NET online', T(60)); m = len(v.text()); v.run('steam install nvidia', '(y/n)'); v.run('n', 'Nothing was changed'); v.run('steam install nvidia', '(y/n)'); a = time.time(); v.run('y'); one(v, "NVIDIA's files (are|were not) installed", 560 if not SLOW else 3000); t = clean(v.text()[m:]); show(t, 'LINUX|NVIDIA'); assert 'files are installed' in t; ok(f'steam install nvidia, after {time.time() - a:.0f} s'); v.run('steam install nvidia', 'files are there'); v.quit()
if part('module'):
    put('/system/linux/nvidia.ok', b'620.73.04\n'); (B/'put').write_bytes(b''); put('/system/linux/pass.cfg', b'device=01:00.0 1234:11e8\nreset=off\n'); v = start(IOMMU + ['-device', 'pcie-root-port,id=rp,chassis=5,slot=5,addr=0x10', '-device', 'edu,bus=rp,addr=0.0'])
    m = len(v.text()); v.run('gpu look'); one(v, 'was not used|It has ended|does not work', T(90)); time.sleep(1); t = clean(v.text()[m:]); show(t, 'LINUX|not used'); assert 'not used' in t, t; assert 'reset=off' in t and 'has let go of the card' in t, t; ok('gpu look with a device that is no NVIDIA card: refused, and given back properly'); v.quit()
    put('/system/linux/linux.cfg', b'append=gpukeep\n'); put('/system/linux/nvidia.ok', b'620.73.04\n'); [put('/system/linux/' + n, (ROOT/'linux'/n).read_bytes()) for n in ('kernel-pass', 'test.img')]; v = start(IOMMU + ['-device', 'pcie-root-port,id=rp,chassis=5,slot=5,addr=0x10', '-device', 'edu,bus=rp,addr=0.0'])
    m = len(v.text()); v.run('gpu look'); v.wait('is switched off in 30', T(90)); v.wait('$ ', T(30)); v.run('gpu stay', 'The PC stays on', T(20)); t = clean(v.text()[m:]); show(t, 'gpu: |pass: '); assert 'stay cut off until' in t, t
    t = out(v, 'gpu look'); assert 'not given back properly' in t and 'gpu: the guard' not in t, t; t = out(v, 'linux test pci'); show(t, 'cannot run'); assert 'was not given back properly' in t, t; assert out(v, 'echo still here').count('still here') >= 2; v.run('reboot now'); v.p.wait(T(120)); assert 'switched off instead of restarted' in clean(v.text())[-3000:]; ok('not given back: it stays behind its empty table, nothing uses it again, and a restart switches the PC off')
    put('/system/linux/linux.cfg', b''); put('/system/linux/nvidia.ok', b'620.73.04\n'); v = start(IOMMU + ['-device', 'pcie-root-port,id=rp,chassis=5,slot=5,addr=0x10', '-device', 'edu,bus=rp,addr=0.0']); v.run('gpu look', '(y/n)', T(30)); v.run('n', 'Do that first', T(30)); v.run('gpu look', '(y/n)', T(30)); m = len(v.text()); v.run('y'); one(v, 'was not used', T(90)); time.sleep(1); m = len(v.text()); v.run('gpu look'); one(v, "NVIDIA's files are not there|was not used", T(90)); assert '(y/n)' not in clean(v.text()[m:]); ok('after the next start it asks whether the PC was really off, and only once'); gone('/system/linux/pass.cfg'); v.quit()
def steamdisk(tree):                                                              # Steam's disk as sildenOS keeps it (vmdev.c): a table of 131072 pieces of 1 MB, then those that are in use
    f = B/'ext4.img'; f.unlink(missing_ok=True); open(f, 'wb').truncate(131072 << 20); subprocess.run(['mkfs.ext4', '-q', '-m', '0', '-E', 'lazy_itable_init=1,lazy_journal_init=1,nodiscard', '-J', 'size=64', '-d', str(tree), str(f)], check=True)
    h = os.open(f, os.O_RDONLY); at = 0; got = []
    while True:
        try: a = os.lseek(h, at, os.SEEK_DATA)
        except OSError: break
        e = os.lseek(h, a, os.SEEK_HOLE); got += range(a >> 20, (e - 1 >> 20) + 1); at = e
    got = [k for k in dict.fromkeys(got) if any(os.pread(h, 1 << 20, k << 20))]; t = bytearray(131072 * 4)
    for i, k in enumerate(got): t[k * 4:k * 4 + 4] = (i + 1).to_bytes(4, 'little')
    with open(B/'steamdisk.img', 'wb') as o:
        o.write(t); [o.write(os.pread(h, 1 << 20, k << 20)) for k in got]
    os.close(h); f.unlink(); return B/'steamdisk.img'
if part('files') and 'FW' in os.environ:
    import shutil, tempfile; V = '620.73.04'; d = pathlib.Path(tempfile.mkdtemp(dir=B)); w = d/f'.nvidia/{V}/tree/usr/lib/firmware/nvidia/{V}'; w.mkdir(parents=True); (d/f'.nvidia/{V}/complete').touch(); [shutil.copy(os.environ['FW'] + '/' + n, w) for n in ('gsp_ga10x.bin', 'ucodes_ga10x.bin')]
    i = steamdisk(d); shutil.rmtree(d); subprocess.run(['mcopy', '-o', '-i', disk(), str(i), '::/system/steamdisk.img'], check=True); i.unlink(); [gone('/system/nvidia/' + n) for n in ('gsp_ga10x.bin', 'ucodes_ga10x.bin')]; put('/system/linux/nvidia.ok', b'620.73.04\n')
    v = start(); out(v, 'mkdir /home/.steam'); out(v, 'rm /home/.steam/disk.img'); out(v, 'mv /system/steamdisk.img /home/.steam/disk.img', t=100); assert 'disk.img' in out(v, 'ls /home/.steam'); m = len(v.text()); v.run('steam install nvidia'); a = time.time(); one(v, r'LINUX itself|vm: Linux has', T(120)); v.wait('$ ', T(100)); t = clean(v.text()[m:]); show(t, 'LINUX|nvidia: |came over|checksum'); assert 'did not come over' not in t and t.count('went to sildenOS') == 2, t[-4000:]
    t = out(v, 'ls /system/nvidia'); show(t, 'ga10x'); assert t.count('ga10x') >= 2; assert 'files are there, version' in out(v, 'steam install nvidia'); ok(f"NVIDIA's two programs for the card went from Steam's disk to sildenOS, after {time.time() - a:.0f} s"); v.quit()
    for n in ('gsp_ga10x.bin', 'ucodes_ga10x.bin'): assert subprocess.run(['mtype', '-i', disk(), '::/system/nvidia/' + n], capture_output=True).stdout == open(os.environ['FW'] + '/' + n, 'rb').read(), n
    ok('and they are the same, byte by byte')
if part('steam'):
    gone('/home/.steam/disk.img'); put('/system/linux/linux.cfg', b''); gone('/system/linux/pass.cfg'); v = start(); m = len(v.text()); v.run('steam test'); v.wait('containers work', T(150)); v.wait('vm: Linux has', T(60)); t = clean(v.text()[m:]); assert re.search(CUBE, t) and '@gpu' not in t and '\ngpu:' not in t, t[-5000:]; ok('Steam without the card: nothing of all this'); time.sleep(2)
    v.key('f1'); v.run('gpu pretend ok'); m = len(v.text()); v.run('steam test'); v.wait('containers work', T(150)); v.wait('the guard ends', T(60)); t = clean(v.text()[m:]); show(t, 'gpu|test: '); assert re.search(CUBE, t) and '250 W at most' in t and '@gpu bye' in t; assert 'has let go of the card' in t; ok('Steam with a pretended card: the guard first, then Steam, and a proper end'); time.sleep(2)
    v.key('f1'); v.run('gpu pretend ok'); m = len(v.text()); v.run('steam test'); v.wait('the guard begins', T(30)); v.key('f1'); v.run('gpu stop', 'as soon as it answers', T(20)); v.wait('gpu: you said so', T(120)); v.wait('the guard ends', T(90)); t = clean(v.text()[m:]); show(t, 'gpu: '); assert 'has let go of the card' in t and 'containers work' not in t, t[-3000:]; ok('gpu stop while the card is just starting: Steam is ended at the first value'); time.sleep(2)
    v.key('f1'); v.run('gpu pretend ok'); m = len(v.text()); v.run('steam test'); v.wait('cannot read the card itself', T(120)); time.sleep(3); v.key('f1')
    for c in ('stdfs setup', 'stdfs check', 'cores all', 'tools install', 'linux test'): t = out(v, c, w='in use just now', t=20)
    ok('what keeps sildenOS busy for long, or takes its cores, waits until Steam is closed'); v.run('poweroff now'); v.p.wait(T(150)); t = clean(v.text()[m:]); show(t, 'gpu: '); assert 'has let go of the card' in t and 'the guard ends' in t and 'Nobody looks' not in t, t[-3000:]; ok('the PC is switched off while Steam has the card: first the card is given back')
print('ALL PASSED')
