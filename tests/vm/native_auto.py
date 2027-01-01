#!/usr/bin/env python3
"""The screens on the graphics card come by themselves when the PC starts (nv_auto() in src/kernel/nv.c), with a card that is only pretended: a second line "pretend=ok" in /system/nvidia/auto.cfg. "pretend=lit" is a card on which
the firmware has made the PC's only screen, so that sildenOS has to give that one up first, and afterwards only a new start brings it back. Needs nvidia/driver.snv. tests/vm/native_auto.py [start] [trouble] [lit]"""
from ffdisk import *
SLOW = not os.access('/dev/kvm', os.W_OK); T = lambda t: t * 8 if SLOW else t; OPT = ['--cpu', 'max'] if SLOW else []; part = lambda n: len(sys.argv) < 2 or n in sys.argv
clean = lambda s: re.sub('\x01.|\x1b\\[[0-9;]*m', '', s)
def fresh(state):
    subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); subprocess.run(['cp', str(B/'sildenOS.iso'), str(B/'usb.img')], check=True)
    E = f"{B/'usb.img'}@@{int(re.search(r'First sector: (\d+)', subprocess.run(['sgdisk', '-i', '2', str(B/'usb.img')], capture_output=True, text=True).stdout)[1]) * 512}"
    subprocess.run(['mmd', '-i', E, '::/system/nvidia'], capture_output=True)
    for n, t in (('installer.cfg', 'installer=off\n'), ('nvidia/auto.cfg', state)): (B/'put').write_text(t); subprocess.run(['mcopy', '-o', '-i', E, str(B/'put'), f'::/system/{n}'], check=True)
def since(v, m): return clean(v.text()[m:])
def until(v, m, r, t=60):
    e = time.time() + T(t)
    while time.time() < e:
        if re.search(r, since(v, m)): time.sleep(.5); return since(v, m)
        time.sleep(.2)
    raise AssertionError(f'{r} did not come:\n' + since(v, m)[-3500:])
def ready(v, m): t = until(v, m, r'READY [\s\S]*\$ ', 250); time.sleep(T(1)); v.run('keymap us', '$ '); return t
def start(state=None):
    if state: fresh(state)
    v = VM('usb', '--full', '--mem', '4000', '--kbd', 'ps2', *OPT); return v, ready(v, 0)
def out(v, c, w=r'\$ ', t=60): m = len(v.text()); v.type(c + '\n'); until(v, m, re.escape(c) + r'\s[\s\S]*?' + w, t); time.sleep(1); return since(v, m)
def again(v): m = len(v.text()); v.type('reboot\n'); return ready(v, m)
def state(v): return out(v, 'cat /system/nvidia/auto.cfg').split('auto.cfg', 1)[1].split()[0]
HERE = 'came by themselves'
if part('start'):
    v, t = start('on\npretend=ok\n'); assert HERE in t and 'on 2 of the graphics card' in t and 'the PC: trying' in t, t[-3000:]; a = re.search(r'for the driver are kept at ([0-9a-f]+)', t); assert a and f'KB at {a[1]}, ' in t, t[:3000]; ok('the card\'s screens come by themselves, before the prompt, and the driver lies in the place that was kept for it')
    m = len(v.text()); until(v, 0, r'start of the PC: on', 40); assert state(v) == 'on'; ok('after 20 seconds it counts as good')
    t = out(v, 'update look'); assert 'in use' not in t, t; t = out(v, 'gpu native auto'); assert 'come by themselves' in t, t
    t = again(v); assert HERE in t and 'the card was given back' in t, t[-3000:]; ok('a restart gives the card back first, and has the screens again')
    t = out(v, 'gpu native screens off', r'given back[\s\S]*\$ '); assert state(v) == 'on'; ok('off for now: the screen at the board goes on')
    out(v, 'gpu native auto off'); t = again(v); assert HERE not in t and state(v) == 'off'; ok('switched off, it does not come'); out(v, 'gpu native auto on'); t = again(v); assert HERE in t; ok('switched on, it does'); v.quit()
if part('trouble'):
    v, t = start('trying\npretend=ok\n'); assert HERE not in t and 'stay off, because the last time something went wrong' in t, t[-3000:]; assert state(v) == 'failed'; t = again(v); assert HERE not in t; ok('the PC stopped while they were being lit: then it stays off, until somebody says so')
    out(v, 'gpu native auto on'); t = again(v); assert HERE in t; until(v, 0, 'start of the PC: on', 40); m = len(v.text()); v.type('gpu native screens play hot\n'); until(v, m, 'start of the PC: failed', 60); t = again(v); assert HERE not in t; ok('the card gets hot: it ends, and does not come by itself the next time'); v.quit()
    v, t = start('on\npretend=crash\n'); until(v, 0, 'start of the PC: failed', 90); t = out(v, 'echo still here'); assert t.count('still here') >= 2; ok('the driver crashes: sildenOS goes on, and the next start leaves it alone'); v.quit()
if part('lit'):
    v, t = start('on\npretend=lit\n'); assert 'there is no other' in t and HERE in t, t[-3000:]; ok('the firmware\'s only screen is on the card: it is given up, and the card\'s own ones take over'); until(v, 0, 'start of the PC: on', 40)
    m = len(v.text()); v.run('gpu native screens unplug 1'); v.run('gpu native screens unplug 3'); until(v, m, 'no screen is left. Waiting'); time.sleep(T(20)); t = since(v, m); assert 'given back' not in t, t; out(v, 'echo still here'); m = len(v.text()); v.type('gpu native screens plug 1\n'); until(v, m, r'back after \d+ ms'); ok('the last monitor is switched off for a while: it is waited for')
    m = len(v.text()); v.type('gpu native screens off\n'); until(v, m, r'Do it\?'); v.type('n\n'); until(v, m, 'Nothing was changed'); m = len(v.text()); v.type('gpu native screens off\n'); until(v, m, r'Do it\?'); v.type('y\n'); t = ready(v, m); assert 'starts anew' in t and HERE not in t and 'Welcome back' in t, t[-3000:]; im = None; ok('off: what is open is saved, and the PC starts anew with the firmware\'s screen')
    t = again(v); assert HERE in t; ok('the start after that has them again'); until(v, m, 'start of the PC: on', 40); m = len(v.text()); v.type('gpu native screens play hot\n'); t = ready(v, m); assert 'start of the PC: failed' in t and HERE not in t and 'stay off' in t, t[-3000:]; ok('the card gets hot: the PC starts anew by itself, and leaves it alone'); v.quit()
    v, t = start('off\n'); m = len(v.text()); v.type('gpu native screens test lit\n'); until(v, m, 'Is it good like this'); t = ready(v, m); assert 'starts anew' in t, t[-3000:]; assert state(v) == 'off'; ok('nobody says that it is good: the PC starts anew, and the setting is as it was'); v.quit()
