#!/usr/bin/env python3
"""Sleep: close the (pretend) lid with unsaved work open, switch on again, and find everything as it was."""
import re
from vm import *
def ok(s): print('  ok  ', s, flush=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('usb', '--full', '--lid'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ ')
v.run('lid', 'closing'); assert re.search(r'lid\s+open', v.text()) and 'LID0' in v.text(), v.text()[-600:]; v.wait('$ '); ok('lid switch found through ACPI, reads open')
v.run("echo 'int main(int c, char **v){ __asm__(\"movb $0x7c, %al; outb %al, $0x70; movb $1, %al; outb %al, $0x71\"); return 0; }' > /home/close.c", '$ ')
v.run('cd /home/documents', '$ '); v.run('echo remember me', 'remember me'); v.wait('$ ')
v.run('web /home/programs/built-in/hello.wren'); time.sleep(2)
v.key('f1'); v.run('edit /home/programs/built-in/hello.wren', '$ '); time.sleep(.6); v.key('down'); v.key('down'); v.key('end'); v.type('\n// UNSAVED WORK'); time.sleep(.5)
v.key('f1'); v.run('run /home/close.c'); v.key('f3'); v.wait('Going to sleep', 30); v.p.wait(30); ok('closing the lid saves and switches off (%s)' % ('powered off' if v.p.returncode == 0 else 'exit %d' % v.p.returncode))
t = time.time(); v = VM('usb', '--full', '--lid'); v.wait('Welcome back', 120); ok('starts again without the boot menu wait, %.0f s' % (time.time() - t)); v.wait('READY', 30); time.sleep(2); v.shot('s_editor')
v.key('f3'); time.sleep(1); v.key('ctrl', 'g'); v.type('4\n'); v.key('home'); time.sleep(.5); v.shot('s_editor2')
v.key('f1'); v.run('pwd', '/home/documents'); v.wait('$ '); ok('same folder')
n = int(re.findall(r'terminal (\d+) lines', v.text())[-1]); assert n > 5, n; ok(f'terminal contents back ({n} lines)')
v.key('up'); v.key('up'); v.key('up'); time.sleep(.5); v.shot('s_hist'); v.key('ctrl', 'u')
v.key('f5'); time.sleep(1.5); v.shot('s_web'); v.key('f3'); time.sleep(1); v.key('ctrl', 's'); time.sleep(1.5); v.key('f1')
v.run('cat /home/programs/built-in/hello.wren', 'UNSAVED WORK'); v.wait('$ '); ok('unsaved editor text came back and can be saved')
v.quit(); print('ALL PASSED')

