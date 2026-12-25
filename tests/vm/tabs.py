#!/usr/bin/env python3
"""The order of the tabs: SYSTEM is the last one, whatever is started, saved again or stopped.   tests/vm/tabs.py"""
import re
from vm import *
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ ')
v.run("echo 'import \"silden\" for Sys' > /home/t.wren", '$ '); v.run("echo 'System.print(\"ORDER \" + Sys.tabs.join(\" \"))' >> /home/t.wren", '$ ')
def order(): m = len(v.text()); v.run('run /home/t.wren', 'ORDER '); time.sleep(.5); return re.findall(r'ORDER (.+)', v.text()[m:])[-1].upper().split()
def is_(want, what): o = order(); assert o == want.split(), (what, o); print('  ok  ', what + ':', ' '.join(o), flush=True)
F = 'TERMINAL FILES EDITOR SNAPSHOTS WEB '; is_(F + 'PROGRAMS SYSTEM', 'at the start')
v.run('network_tool'); time.sleep(3); v.key('f1'); is_(F + 'PROGRAMS NETWORK_TOOL SYSTEM', 'a program is running'); v.shot('tabs')
v.run('programs new Second', '$ '); v.run('second'); time.sleep(2); v.key('f1'); is_(F + 'PROGRAMS NETWORK_TOOL SECOND SYSTEM', 'two programs')
v.run('cp /home/programs/built-in/hello.wren /src/live/mine.wren', '$ '); v.run("echo 'import \"silden\" for Tabs' >> /src/live/mine.wren", '$ '); v.run("echo 'class M { static draw(v) {} }' >> /src/live/mine.wren", '$ '); v.run("echo 'Tabs.add(\"MINE\", M)' >> /src/live/mine.wren", '$ '); v.run('edit /src/live/mine.wren'); time.sleep(1); v.key('ctrl', 's'); time.sleep(1.5); v.key('f1'); is_(F + 'MINE PROGRAMS NETWORK_TOOL SECOND SYSTEM', 'a tab of a live file')
v.run('programs stop second', '$ '); v.run('programs stop network_tool', '$ '); is_(F + 'MINE PROGRAMS SYSTEM', 'programs stopped'); v.key('f8'); time.sleep(1); v.shot('tabs_sys'); v.quit(); print('ALL PASSED')
