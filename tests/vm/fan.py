#!/usr/bin/env python3
"""Temperature and fan, with a pretend Lenovo controller (tests/data/acpi/fan.asl): shown on the screen, extra cooling when it
is hot or when it is warm and the fan stands still, and the mode from before when it has cooled down. Also checks the
arithmetic for the Ryzen sensor, which the emulator does not have."""
import re
from vm import *
from PIL import Image
def ok(s): print('  ok  ', s, flush=True)
src = (ROOT/'src/kernel/thermal.c').read_text(); fn = re.search(r'^int ryzen_degrees8.*$', src, re.M).group(0)
(B/'rz.c').write_text('#include <stdio.h>\ntypedef unsigned u32;\n' + fn + '\nint main(void){ printf("%d %d %d\\n", ryzen_degrees8(50*8u<<21), ryzen_degrees8((50+49)*8u<<21 | 1<<19), ryzen_degrees8((61+49)*8u<<21 | 3<<16)); return 0; }\n')
subprocess.run(['gcc', '-w', '-o', str(B/'rz'), str(B/'rz.c')], check=True); r = subprocess.run([str(B/'rz')], capture_output=True, text=True).stdout.split()
assert r == ['400', '400', '488'], r; ok('Ryzen sensor values: 50, 50 and 61 degrees in its three forms')
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('usb', '--full', '--acpi', str(ROOT/'tests/data/acpi/fan.aml')); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ ')
v.run("echo 'int main(int c, char **v){ *(volatile unsigned char *)(0x60000 + atoi(v[1])) = atoi(v[2]); return 0; }' > /home/poke.c", '$ ')
def poke(i, x): v.run(f'run /home/poke.c {i} {x}', '$ ')
def out(cmd, w): m = len(v.text()); v.run(cmd, w); v.wait('$ '); return v.text()[m:]
time.sleep(8); t = out('temp', 'fan'); assert '45\u00b0C' in t and '0 turns a minute (standing still)' in t, t; ok('temp: 45 degrees from the thermal zone, fan standing still')
t = out('fan', 'control'); assert 'auto' in t and re.search(r'Lenovo mode\s+standard', t) and 'EC0' in t and 'extra cooling is on' not in t, t; ok('fan: reads the speed and Lenovo mode "standard", leaves it alone while cool')
v.shot('fan_45'); poke(1, 65); time.sleep(12); t = out('fan', 'control'); assert '4200 turns' in t and 'efficient cooling' in t and 'extra cooling is on' in t, t; ok('65 degrees with the fan standing still: extra cooling asked for, the fan turns (4200)')
v.shot('fan_65'); poke(1, 50); time.sleep(27); t = out('fan', 'control'); assert re.search(r'Lenovo mode\s+standard', t) and 'extra cooling is on' not in t, t; ok('cooled to 50: the mode from before is back')
poke(0, 20); poke(1, 62); time.sleep(12); t = out('fan', 'control'); assert '2000 turns' in t and 'extra cooling is on' not in t, t; ok('62 degrees with the fan turning: left to the laptop')
poke(1, 75); time.sleep(8); t = out('fan', 'control'); assert '4200 turns' in t and 'extra cooling is on' in t, t; ok('75 degrees: extra cooling although the fan already turned')
poke(4, 1); poke(0, 0); poke(1, 92); time.sleep(5); v.shot('fan_92'); im = Image.open(B/'fan_92.png').convert('RGB').crop((0, 1060, 1000, 1080)); assert sum(1 for p in im.getdata() if p[0] > 200 and p[1] < 100) > 300; ok('92 degrees and a dead fan: a red warning on the status line')
poke(4, 0); poke(1, 45); time.sleep(27); t = out('fan firmware', 'control'); assert 'only the laptop itself' in t, t; poke(1, 80); time.sleep(8); t = out('fan', 'control'); assert 'extra cooling is on' not in t, t; ok('fan firmware: SildenOS keeps its hands off')
t = out('fan max', 'control'); assert '4200 turns' in t and 'max' in t, t; poke(1, 45); time.sleep(27); t = out('fan', 'control'); assert '4200 turns' in t, t; ok('fan max: stays on, also when cool')
v.run('fan auto', '$ '); v.run('fan test'); v.wait('5 s', 40); time.sleep(6); v.key('ctrl', 'c'); v.wait('stopped', 20); v.wait('$ '); ok('fan test runs, and Ctrl+C stops it')
v.run('fan max', '$ '); m = len(v.text()); v.run('reboot'); v.wait('READY', 120); assert 'fan: mode standard: set' in v.text()[m:], v.text()[m:][:600]; ok('restarting puts the mode from before back first')
v.quit(); print('ALL PASSED')
