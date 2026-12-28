#!/usr/bin/env python3
"""The picture turns when the laptop is folded.   tests/vm/fold.py hinge|chip
hinge: a pretended Lenovo hinge only (tests/data/acpi/hinge.asl). chip: that and a pretended sensor chip: a shared piece of memory (ivshmem) in which this script plays the chip as Linux' amd-sfh-hid
describes it, and writes where down is into the memory of the PC. For chip the kernel has to be built with -DFOLD_CHIP=0x11101AF4 in src/build.lst"""
import re, struct, sys, mmap, threading
from vm import *
def ok(s): print('  ok  ', s, flush=True)
what = sys.argv[1] if len(sys.argv) > 1 else 'hinge'; subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); G = [0, 0, 0]; heard = []
if what == 'chip':
    SH = pathlib.Path('/dev/shm'); regs, ram = SH/f'fold_regs_{os.getpid()}', SH/f'fold_ram_{os.getpid()}'
    regs.write_bytes(bytes(1 << 20)); atexit.register(lambda: [p.unlink(missing_ok=True) for p in (regs, ram)])
    VM.more = ['-object', f'memory-backend-file,id=regs,share=on,mem-path={regs},size=1M', '-device', 'ivshmem-plain,memdev=regs', '-object', f'memory-backend-file,id=ram,share=on,mem-path={ram},size=1024M', '-machine', 'memory-backend=ram']
    f = open(regs, 'r+b'); r = mmap.mmap(f.fileno(), 0); r[0x1068C:0x10690] = struct.pack('<I', 0x70002 | 1 << 4)              # the second kind; it can feel where down is
    def chip():
        m = None; at = 0
        while True:
            time.sleep(.05); c = struct.unpack('<I', r[0x10500:0x10504])[0]
            if c:
                a = struct.unpack('<Q', r[0x10504:0x1050C])[0]; heard.append((c, a)); r[0x10500:0x10504] = bytes(4)
                at = a if c & 15 == 1 else 0
            if at:
                if not m: g = open(ram, 'r+b'); m = mmap.mmap(g.fileno(), 0)
                k = at if at < 1 << 31 else at - (1 << 32) + (1 << 31); m[k:k + 12] = struct.pack('<3i', *G)
    threading.Thread(target=chip, daemon=True).start()
v = VM('usb', '--full', '--kbd', 'ps2', '--acpi', str(ROOT/'tests/data/acpi/hinge.aml')); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ ')
def say(cmd): v.mark = len(v.text()); v.run(cmd, '$ '); time.sleep(.3); return re.sub('\x01.', '', v.text()[v.mark - 700:])
v.run("echo 'int main(int c, char **v){ int m = v[1][0]; __asm__(\"movb $0x7c, %%al; outb %%al, $0x70; movb %%bl, %%al; outb %%al, $0x71\" : : \"b\"(m - 48) : \"eax\"); return 0; }' > /home/h.c", '$ ')
def hinge(m): v.run(f'run /home/h.c {m}', '$ ')
def turns(w, t=12): v.wait(f'turning: {w}', t)
def quiet(s=3): n = len(re.findall('turning: (?:upside|the usual)', v.text())); time.sleep(s); assert len(re.findall('turning: (?:upside|the usual)', v.text())) == n, v.text()[-600:]
UP, DOWN = 'upside down', 'the usual way up'
time.sleep(max(0, 9)); 
if what == 'hinge':
    hinge(1); quiet(4); t = say('monitor turn auto'); assert 'hinge: laptop' in t and 'sensor: none' in t, t; ok('the hinge is found: laptop, nothing turns')
    hinge(4); turns(UP); time.sleep(.5); v.shot('fo_tent'); ok('a tent: upside down'); hinge(2); quiet(); ok('on to a tablet: stays as it is'); hinge(3); turns(DOWN); ok('on its keyboard: the usual way up')
    hinge(4); turns(UP); v.key('meta_l', 't'); quiet(); assert 'usual way up' in say('monitor turn off'); hinge(1); quiet(); hinge(4); turns(UP); ok('Start+T holds until it is folded again')
    hinge(1); turns(DOWN); assert 'does not turn' in say('monitor turn auto off'); hinge(4); quiet(); ok('switched off: nothing turns'); say('monitor turn auto on'); turns(UP); ok('and on again')
else:
    G[:] = [0, -90000, -30000]; hinge(1); time.sleep(4); assert heard and heard[0][0] == 1 | 1 << 4 | 16 << 8 | 200 << 24, heard; t = say('hardware'); assert re.search(r'folding +hinge: laptop; sensor: started \(\w+\), 0 -90000 -30000', t.replace('\n', ' ')) or '-90000' in v.text(), t[-900:]; quiet(1); ok('the chip was asked the right thing, and its numbers arrive')
    G[:] = [0, 88000, 20000]; turns(UP); time.sleep(1.5); G[:] = [0, -90000, -30000]; turns(DOWN); t = say('monitor turn report'); assert '88000   20000  turned' in t, t; v.shot('fo_report'); ok('a hinge that always says laptop: the sensor decides, and the report shows it'); hinge(2); time.sleep(2); hinge(1); time.sleep(2)
    G[:] = [0, 88000, 20000]; quiet(2); ok('as a laptop nothing turns, whatever the sensor says'); G[:] = [0, -90000, -30000]; time.sleep(1); hinge(2); quiet(2); ok('a tablet, held the usual way')
    G[:] = [0, 90000, 10000]; turns(UP); ok('held the other way round: it turns'); G[:] = [2000, 9000, 99000]; quiet(2); ok('laid flat: stays'); G[:] = [97000, 5000, 9000]; quiet(2); ok('on its side: stays')
    G[:] = [0, -80000, 10000]; turns(DOWN); ok('and back'); hinge(1); time.sleep(1.5); G[:] = [0, 90000, 0]; v.wait('other way round here', 8); hinge(4); G[:] = [0, -90000, 0]; turns(UP); ok('a sensor that counts the other way round is learned')
    m = len(heard); v.run('reboot'); time.sleep(4); assert len(heard) > m and heard[m][0] & 15 == 8, heard; ok('it is stopped before a restart')
assert 'CRITICAL' not in v.text() and 'CRASH' not in v.text(); v.quit(); print('ALL PASSED')
