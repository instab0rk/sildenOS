#!/usr/bin/env python3
"""A ThinkPad's fan, with a pretend controller (tests/data/acpi/thinkpad.asl), and the command "hardware"."""
import re
from vm import *
def ok(s): print('  ok  ', s, flush=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('usb', '--full', '--kbd', 'ps2', '--acpi', str(ROOT/'tests/data/acpi/thinkpad.aml')); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ ')
v.run("echo 'int main(int c, char **v){ volatile unsigned char *p = (void *)0x60000; if (c > 2) p[atoi(v[1])] = atoi(v[2]); printf(\"HFSP=%d\\n\", p[0x2F]); return 0; }' > /home/poke.c", '$ ')
def out(cmd, w): m = len(v.text()); v.run(cmd, w); v.wait('$ '); time.sleep(.2); return re.sub('\x01.', '', v.text()[m:])
def poke(i, x): return out(f'run /home/poke.c {i} {x}', 'HFSP=')
poke(0x2F, 0x80); poke(0x84, 0xC4); poke(0x85, 0x09); time.sleep(9); t = out('fan', 'control'); assert '2500 turns' in t and re.search(r'ThinkPad\s+by itself', t), t; ok('reads the speed (2500), the controller runs the fan by itself')
poke(0x78, 75); time.sleep(9); t = out('fan', 'control'); assert 'full speed' in t and 'extra cooling is on' in t, t; assert 'HFSP=64' in out('run /home/poke.c', 'HFSP='); ok('75 degrees: full speed')
poke(0x78, 45); time.sleep(27); assert 'HFSP=128' in out('run /home/poke.c', 'HFSP='); ok('cool again: by itself')
t = out('fan max', 'control'); assert 'HFSP=64' in out('run /home/poke.c', 'HFSP='); t = out('fan auto', 'control'); time.sleep(3); assert 'HFSP=128' in out('run /home/poke.c', 'HFSP='); ok('fan max and fan auto')
t = out('hardware', 'LEN0268'); print(t); assert 'QEMU' in t and 'LEN2068' in t and 'ThinkPad controller' in t and re.search(r'network\s+virtio', t) and 'ordinary mouse' in t; v.shot('hardware'); ok('hardware: one page')
v.run('fan max', '$ '); m = len(v.text()); v.run('reboot'); v.wait('READY', 120); assert 'fan: ThinkPad, by itself: set' in v.text()[m:]; ok('a restart gives the fan back first')
v.quit(); print('ALL PASSED')
