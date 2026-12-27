#!/usr/bin/env python3
"""A network port without a network must not stand in the way of the Wi-Fi. Needs a build with -DNET_TESTWIFI in src/build.lst: there the first network card
plays the Wi-Fi, "connected" 12 s after the start.    twonets.py dead | usb | works"""
import re, sys
from vm import *
def ok(s): print('  ok  ', s, flush=True)
def nic(id, kind, dev): return ['-netdev', f'{kind},id={id}', '-device', f'{dev},netdev={id},id=d{id}' + (',romfile=' if 'pci' in dev else '')]      # no romfile: the PC's own driver, which knows whether there is a cable
how = sys.argv[1]; wifi = nic('w', 'user', 'virtio-net-pci'); dead = nic('c', 'hubport,hubid=1', 'virtio-net-pci')
VM.more = {'dead': wifi + dead, 'usb': nic('u', 'hubport,hubid=2', 'usb-net') + wifi + dead, 'works': wifi + nic('c', 'user,net=10.0.7.0/24', 'virtio-net-pci')}[how]
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--net', 'off', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ ')
def net(): v.run('clear', '$ '); v.run('net', 'traffic', 30); t = re.sub('\x01.', '', v.text()); t = t[t.rindex('state '):]; print('       ' + t.replace('\n', '\n       ')[:500]); return t
if how != 'works':
    v.wait('Wi-Fi takes over', 40); v.wait('NET online', 40); t = net(); v.shot('twonets_' + how); assert 'online' in t and 'MT7921 driver' in t and '10.0.2.' in t and 'left out' in t; ok('no address from the port: the Wi-Fi took over')
else:
    v.wait('NET online', 60); time.sleep(12); t = net(); assert 'firmware driver' in t and '10.0.7.' in t; ok('a cable that works stays in use'); v.cmd('set_link', name='c', up=False); v.wait('no cable, Wi-Fi takes over', 30); v.mark = len(v.text()) - 200; v.wait('10.0.2.15 via', 40); t = net(); assert 'MT7921 driver' in t and '10.0.2.' in t; ok('the cable is pulled: the Wi-Fi took over')
v.quit(); print('ALL PASSED')
