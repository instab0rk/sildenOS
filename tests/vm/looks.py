import time, sys
from vm import *
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('usb', '--full', '--kbd', 'ps2'); time.sleep(9); v.shot('lk_splash'); v.wait('READY', 150); v.wait('$ ', 60); time.sleep(2); v.shot('lk_desk')
v.run('keymap us', '$ '); v.run('ls /src/kernel', '$ '); v.key('meta_l', 'ret'); time.sleep(1.5); v.shot('lk_two')
v.key('meta_l', 'spc'); time.sleep(1); v.type('set'); time.sleep(1); v.shot('lk_search'); v.key('esc'); time.sleep(.5)
v.type('settings\n'); time.sleep(3); v.shot('lk_set'); v.key('meta_l', 'q'); time.sleep(.6); v.type('files\n'); time.sleep(3); v.shot('lk_files')
print(v.text()); v.quit()
