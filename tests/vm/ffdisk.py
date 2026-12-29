"""An installed disk on which something else starts in the Linux behind the WEB tab, not Firefox: for ffsound.py and film.py. With "again" the disk from last time is used."""
import re, sys
from vm import *
clean = lambda s: re.sub('\x01.|\x1b\\[[0-9;]*m', '', s)
def ok(s): print('  ok  ', s, flush=True)
def disk(): o = [l for l in subprocess.run(['sgdisk', '-p', str(B/'disk.img')], capture_output=True, text=True).stdout.split('\n') if ' EF00 ' in l][0].split(); return f"{B/'disk.img'}@@{int(o[1])*512}"
def put(p, b): (B/'put').write_bytes(b); subprocess.run(['mcopy', '-o', '-i', disk(), str(B/'put'), '::' + p], check=True)
def prepare(app, image=ROOT/'linux/system.img'):
    if 'again' not in sys.argv:
        subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb'); v.wait('READY fresh', 120); v.wait('$ '); v.run('keymap us', '$ '); v.run('install', 'cancel): ')
        nr = re.search(r'^  (\d+)\s+NVMe', v.text(), re.M).group(1); v.type(nr+'\n'); v.wait('ERASE'); time.sleep(.5); v.type(f'ERASE {nr}\n'); v.wait('reboot.', 120); time.sleep(1); v.quit(); ok('installed')
    else:                                                               # the disk from last time, with what has been built since
        subprocess.run(['mcopy', '-o', '-i', disk(), str(ROOT/'linux/kernel'), '::/system/linux/'], check=True); [put('/system/snap/fresh/' + n, subprocess.run(['mtype', '-i', str(B/'esp.img'), '::/system/snap/fresh/' + n], capture_output=True, check=True).stdout) for n in ('kernel.efi', 'meta.txt')]
    subprocess.run(['mcopy', '-o', '-i', disk(), str(image), '::/system/linux/system.img'], check=True)
    put('/system/browser.cfg', b'web=firefox\nstart=off\nwait=0\nshare=home\nhow=vm\n'); put('/system/linux/linux.cfg', f'append=app={app}\n'.encode())
