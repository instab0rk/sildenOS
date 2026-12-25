#!/usr/bin/env python3
"""Full test: install, live edits, crashes, updates, automatic and manual rollback.  ./tests/vm/e2e.py [--sata]"""
import sys, re
from vm import *
opt = ['--sata'] if '--sata' in sys.argv else []
def ok(s): print('  ok  ', s, flush=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)

v = VM('usb', *opt); v.wait('READY fresh', 120); v.wait('$ '); ok('starts from the USB image')
v.run('keymap us', '$ '); v.run('disks', 'running from this'); v.wait('$ ')
nr = re.search(r'^  (\d+)\s+(NVMe|SATA|IDE)', v.text(), re.M).group(1)
v.run('install', 'cancel): '); v.type('9\n'); v.wait('Nothing was changed'); v.wait('$ ')
v.run('install', 'cancel): '); v.type(nr + '\n'); v.wait('> '); v.type(f'erase {nr}\n'); v.wait('Nothing was changed'); ok('installer refuses a wrong confirmation'); v.wait('$ ')
v.run('install', 'cancel): '); v.type(nr + '\n'); v.wait('> '); v.type(f'ERASE {nr}\n'); v.wait('Installed and verified', 240); ok('installs'); v.shot('e_install'); v.wait('$ ')
v.run('poweroff'); v.p.wait(30)

v = VM('disk', *opt); v.wait('READY fresh', 120); v.wait('$ '); ok('starts from the internal disk alone')
v.run('sysinfo', 'characters'); v.wait('$ ')
# live edit in the editor
v.run('cp /home/programs/built-in/hello.wren /src/live/hello.wren', '$ '); v.run('edit /src/live/hello.wren', '$ '); time.sleep(.6)
for _ in range(4): v.key('down')
v.key('home'); v.key('end'); v.type('\n  Term.print("LIVE EDIT WORKS")'); v.key('ctrl', 's'); time.sleep(2); v.shot('e_editor')
v.key('f1'); v.run('hello', 'LIVE EDIT WORKS'); v.wait('$ '); ok('live edit takes effect without a restart')
# compile error keeps the old version
v.key('f3'); v.type('oops'); v.key('ctrl', 's'); time.sleep(2); v.shot('e_error'); v.key('f1'); v.run('hello', 'LIVE EDIT WORKS'); v.wait('$ '); ok('a compile error keeps the old version running')
v.key('f3'); v.key('ctrl', 'z'); v.key('ctrl', 's'); time.sleep(2); v.key('f1')
# crashes
v.run('echo "int main(){ long long a = 0xdead000000000000ULL; *(int*)a = 1; }" > /home/bad.c', '$ '); v.run('run /home/bad.c', 'CRASH in bad.c'); v.wait('$ '); ok('a crashing program returns to the terminal')
v.run('echo "int main(){ for(;;); }" > /home/loop.c', '$ '); v.run('run /home/loop.c'); time.sleep(3); v.key('ctrl', 'c'); v.wait('stopped', 20); v.wait('$ '); ok('Ctrl+C stops an endless loop')
time.sleep(1); v.run('echo still alive', 'still alive'); v.wait('$ '); v.run('run /home/loop.c'); time.sleep(2); v.key('ctrl', 'c'); v.wait('stopped', 20); v.wait('$ '); ok('keyboard still works afterwards, twice'); time.sleep(1)
v.run('echo "int main( {" > /src/live/broken.c', '$ '); v.run('build nope', 'no snapshot was made', 60); v.wait('$ '); v.run('rm /src/live/broken.c', '$ '); ok('update refuses a live file that does not compile')
v.run('build first edit', 'Now running update1', 90); v.wait('$ '); ok('live change saved as update1')
# kernel rebuild on the machine itself; an extra file that is not compiled must give the identical kernel
v.run('echo note > /src/kernel/NOTE.txt', '$ '); v.run('build same kernel', 'update2 is ready', 240); v.wait('$ '); ok('the kernel rebuilds itself: ' + re.findall(r'built \d+ files in \d+ ms', v.text())[-1])
v.run('cat /silden/snap/update2/meta.txt', 'crc='); a = v.text()[v.mark:v.mark+8]; v.wait('$ ')
b = (B/'stage/silden/snap/fresh/meta.txt').read_text().split('crc=')[1][:8]
time.sleep(.5); a = re.findall(r'crc=([0-9a-f]{8})', v.text())[-1]; assert a == b, ('KERNEL DIFFERS', a, b); ok(f'self-built kernel is byte-identical to the one built on the host (crc {a})')
v.run('reboot'); v.wait('READY update2', 120); v.wait('$ '); v.run('hello', 'LIVE EDIT WORKS'); v.wait('$ '); ok('restarts into update2 with the live edit')
# a kernel that crashes while starting
v.run('edit /src/kernel/main.c', '$ '); time.sleep(.6); v.key('ctrl', 'f'); v.type('screen_init\n'); v.key('home'); v.type('{ u64 a = 0xdead000000000000ULL; *(int*)a = 1; } '); v.key('ctrl', 's'); time.sleep(2); v.key('f1')
v.run('build broken on purpose', 'update3 is ready', 240); v.wait('$ '); v.run('reboot'); v.wait('EXCEPTION', 60); ok('broken update3 crashes as intended')
v.wait('EXCEPTION', 90); v.wait('READY update2', 120); v.shot('e_autoroll'); ok('boot manager rolled back to update2 by itself'); v.wait('$ ')
v.run('snap', 'starts next'); assert re.search(r'update3 .*bad', v.text()); ok('update3 is marked bad'); v.wait('$ '); v.shot('e_snap')
v.run('rollback fresh', 'Rolled back to fresh', 90); v.wait('$ '); v.run('reboot'); v.wait('READY fresh', 120); v.wait('$ ')
v.run('hello', 'running inside'); assert 'LIVE EDIT' not in v.text()[v.text().rfind('READY'):]; v.wait('$ '); ok('manual rollback to fresh: the live file is gone, the built-in one answers')
v.run('ls /home/before-rollback/kernel', 'NOTE.txt'); ok('the discarded source was kept in /home/before-rollback'); v.wait('$ ')
v.key('f4'); time.sleep(1); v.shot('e_f4'); v.key('f7'); time.sleep(1); v.shot('e_f6'); v.key('f2'); time.sleep(1); v.shot('e_f2'); v.key('f1')
v.quit(); print('ALL PASSED')
