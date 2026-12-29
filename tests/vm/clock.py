#!/usr/bin/env python3
"""The PC's clock shows the time here, one hour ahead of UTC: a server says so, and it is still known after a restart. Needs the internet.   tests/vm/clock.py"""
import datetime, sys
from vm import *
def ok(s): print('  ok  ', s, flush=True)
def boot():
    t = datetime.datetime.now(datetime.timezone.utc) + datetime.timedelta(hours=float(OFF)); VM.more = ['-rtc', 'base=' + t.strftime('%Y-%m-%dT%H:%M:%S')]
    v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); return v
OFF, KEYS, SAYS = (sys.argv[1:] + ['1', 'no', 'here'][len(sys.argv) - 1:])
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = boot(); v.run('keymap ' + KEYS, '$ '); v.wait('NET online', 60); v.mark = 0
v.wait('clock: ' + SAYS, 60); ok('a server told what the clock shows'); time.sleep(3); v.quit()
v = boot(); time.sleep(5); v.run('log clock'); time.sleep(2); assert 'clock: from last time: ' + SAYS in v.text(), v.text()[-1500:]; ok('known from the start after that'); v.quit(); print('ALL PASSED')
