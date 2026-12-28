# The search with settings, sums, commands and the web; the list of the keys; what was meant by an unknown command; letters and scan lines.
import time
from vm import *
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 150); v.wait('$ ', 60); time.sleep(1); v.run('keymap us', '$ ')
def ok(s): print('ok  ', s, flush=True)
def fresh(): return len(v.text())
v.type('lsi\n'); v.wait('unknown command', 20); v.type('dir\n'); v.wait('Did you mean ls?', 20); v.type('volumr\n'); v.wait('Did you mean volume?', 20); ok('did you mean')
v.key('meta_l', 'spc'); time.sleep(1); v.shot('us_start'); m = fresh(); v.type('12*3.5\n'); time.sleep(1); v.wait('search: opens = 42', 20); ok('a sum')
v.key('ctrl', 'v'); time.sleep(.5); v.key('ret'); v.wait('42: unknown command', 20); ok('the answer is on the clipboard')
v.key('meta_l', 'spc'); time.sleep(1); v.type('pointer sp'); time.sleep(1); v.shot('us_search'); v.type('\n'); v.wait('search: opens Pointer speed', 20); time.sleep(1.5); v.shot('us_setting'); v.key('meta_l', 'q'); time.sleep(.6); ok('a setting')
v.key('meta_l', 'spc'); time.sleep(1); v.type('echo hello there\n'); v.wait('> echo hello there', 20); ok('a command')
v.key('meta_l', 'd'); time.sleep(.5); v.key('meta_l', 'h'); time.sleep(1); v.shot('us_keys'); v.key('esc'); time.sleep(.5)
v.type('scanlines on\n'); time.sleep(1); v.type('letters pixel\n'); time.sleep(1); v.shot('us_pixel'); v.type('letters nothing.ttf\n'); v.wait('is not a font', 20); v.type('letters smooth\n'); time.sleep(1); v.type('scanlines off\n'); time.sleep(1); v.shot('us_smooth')
for s in ('14', '28', '36', '48', 'auto'): v.type(f'font {s}\n'); time.sleep(1.2); v.shot('us_' + s)
v.key('meta_l', 'q'); time.sleep(.5); ok('letters')
v.type('theme nord\n'); time.sleep(1); v.type('letters pixel\n'); time.sleep(1); m = fresh(); v.type('reboot\n'); time.sleep(5); v.wait('READY', 150); time.sleep(3); v.type('theme\n'); v.wait('> nord', 20); v.type('cat /system/settings.cfg\n'); v.wait('letters=pixel', 20); v.shot('us_nord'); ok('theme and letters are there after a restart')
assert 'stopped after an error' not in v.text(); v.quit()
