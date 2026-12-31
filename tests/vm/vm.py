"""Drives sildenOS in QEMU like a person would: key presses in, serial log and screenshots out."""
import atexit, json, os, socket, subprocess, time, pathlib, sys
ROOT = pathlib.Path(__file__).resolve().parent.parent.parent
B = ROOT / 'build'
US = {' ':'spc','-':'minus','=':'equal','[':'bracket_left',']':'bracket_right',';':'semicolon',"'":'apostrophe',',':'comma','.':'dot','/':'slash','\\':'backslash','`':'grave_accent','\n':'ret','\t':'tab'}
SH = dict(zip('!@#$%^&*()_+{}:"<>?|~', "1234567890-=[];',./\\`"))
class VM:
    more = []                                                      # further arguments for QEMU
    def __init__(s, mode='usb', *opts):
        s.log = B/'serial.txt'; s.sock = str(B/'qmp.sock')
        for p in (s.log, B/'qmp.sock'): p.unlink(missing_ok=True)
        s.p = subprocess.Popen([str(ROOT/'run.sh'), mode, *opts, *(['--size', os.environ['SIZE']] if 'SIZE' in os.environ else []), '--', '-display','none','-serial',f'file:{s.log}','-qmp',f'unix:{s.sock},server,nowait', *VM.more], stderr=subprocess.PIPE); atexit.register(s.p.kill)
        for _ in range(400):
            try: s.c = socket.socket(socket.AF_UNIX); s.c.connect(s.sock); break
            except OSError: time.sleep(.1)
        s.f = s.c.makefile('rw'); s.f.readline(); s.cmd('qmp_capabilities'); s.mark = 0; s.skip = True; s.skipped = s.menus = 0
    def cmd(s, x, **a):
        s.f.write(json.dumps({'execute':x,'arguments':a})+'\n'); s.f.flush()
        while True:
            r = json.loads(s.f.readline())
            if 'return' in r or 'error' in r: return r
    def key(s, *k, hold=30): s.cmd('send-key', keys=[{'type':'qcode','data':x} for x in k], **{'hold-time':hold}); time.sleep(hold/1000+.03)
    def type(s, t):
        for ch in t:
            if ch in SH: s.key('shift', US.get(SH[ch], SH[ch]))
            elif ch.isupper(): s.key('shift', ch.lower())
            else: s.key(US.get(ch, ch))
    def text(s): return s.log.read_bytes().decode('utf8','replace') if s.log.exists() else ''
    def wait(s, w, t=60):
        e = time.time()+t; ask = 0
        while time.time() < e:
            if w == 'READY' and time.time() > ask: ask = time.time() + 1; s.p.poll() is None and s.cmd('query-status')      # QEMU itself can fall asleep during the start, with work left to do, when a network card hangs at a socket or a tap: any question wakes it
            x = s.text(); i = x.find(w, x.rfind(' kernel\n') if w.startswith('NET online') else s.mark)          # may come while the first form is there
            if s.skip and x.count('LOGIN form 1') > s.skipped: s.skipped += 1; time.sleep(.5); s.key('esc')      # no user in most tests
            if s.skip and x.count('SETUP menu') > s.menus: s.menus += 1; time.sleep(.5); s.key('c')      # the installer's menu: on to its command line
            if i >= 0: s.mark = i+len(w); return True
            if s.p.poll() is not None: break
            time.sleep(.15)
        s.shot('timeout'); s.quit(); raise SystemExit(f'TIMEOUT waiting for {w!r}. Log tail:\n'+s.text()[-1800:])
    def run(s, line, w=None, t=60): s.mark = len(s.text()); s.type(line+'\n'); w and s.wait(w, t)
    def full(s): time.sleep(.4); s.key('meta_l', 'f'); time.sleep(.4)         # the window that was just opened gets the whole screen (tiles.c)
    def shot(s, n):
        s.cmd('screendump', filename=str(B/f'{n}.png'), format='png'); time.sleep(.3)
    def quit(s):
        try: s.cmd('quit')
        except Exception: pass
        s.p.wait()
def stdfs(*a):
    """what is on the STDfs partition of the disk; None: it has none (tests/host/stdfs_look.c)"""
    L = B/'stdfs_look'; L.exists() or subprocess.run(['gcc', '-DSTDFS_TEST', '-I', str(ROOT/'tests/host'), '-O1', '-w', '-o', str(L), str(ROOT/'tests/host/stdfs_look.c')], check=True)
    r = subprocess.run([str(L), str(B/'disk.img'), *a], capture_output=True); return None if b'no STDfs partition' in r.stdout else r.stdout
