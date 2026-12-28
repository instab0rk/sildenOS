"""The search window, Start+Space: finds and opens programs, places, folders and files; mouse, Esc, and nothing at the top of the screen but the bar."""
import re
from vm import *
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
def ok(s): print('  ok  ', s, flush=True)
v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ ')
v.run('mkdir /home/Holiday', '$ '); v.run('echo sun and sea > "/home/Holiday/Packing list.txt"', '$ ')
def find(t, shot=None, enter=True):
    m = len(v.text()); v.key('meta_l', 'spc'); time.sleep(1.2); v.type(t); time.sleep(.5); shot and v.shot(shot)
    if enter: v.key('ret'); time.sleep(1.5); r = re.findall(r'search: opens (.+)', v.text()[m:]); return r[-1].strip() if r else None
find('', 'se_empty', False); v.key('esc'); assert v.run('echo typed after', 'typed after') is None; v.wait('$ '); ok('Esc: the keys go to the terminal again')
assert find('pack', 'se_file') == '/home/Holiday/Packing list.txt'; v.shot('se_editor'); ok('a file by a part of its name, into the editor')
assert find('LIST pack') == '/home/Holiday/Packing list.txt'; ok('several words, in any order, capitals or not')
assert find('holi') == '/home/Holiday/'; v.shot('se_folder'); ok('a folder, into FILES')
assert find('netw', 'se_prog') == 'NETWORK_TOOL'; v.shot('se_net'); ok('a program'); v.key('meta_l', 'q'); time.sleep(.5)
assert find('term.c') == '/src/kernel/term.c'; ok('the source of the system'); v.key('meta_l', 'd')
m = len(v.text()); assert find('clo') == 'clock'; assert '> clock' in v.text()[m:]; v.key('esc'); v.wait('$ '); ok('a small program runs in the terminal')
assert find('snap') == 'SNAPSHOTS'; assert find('web') == 'SILDENWEB'; ok('places: snapshots, the browser')
v.key('meta_l', 'd'); v.run("echo '<body style=background:#fff><h1>A white page</h1><p>With text under the window' > /home/white.html", '$ '); time.sleep(3)
from PIL import Image
px = lambda n, x, y: Image.open(B/f'{n}.png').convert('RGB').getpixel((x, y))
assert find('white') == '/home/white.html'; v.full(); time.sleep(.6); v.shot('se_page0'); find('sildscope', 'se_page1', False); v.key('esc'); time.sleep(.6); v.shot('se_page2')
P = (1200, 235); assert min(px('se_page0', *P)) > 200 and max(px('se_page1', *P)) < 90 and min(px('se_page1', 300, 700)) > 200 and px('se_page2', *P) == px('se_page0', *P), [px(f'se_page{i}', *P) for i in range(3)]; ok('a web page: in the browser, and the window lies on top of its picture')
v.key('meta_l', 'd'); find('nosuchthing', 'se_none', False); v.key('esc'); v.run('echo still alive', 'still alive'); v.wait('$ '); ok('nothing found but the web')
v.run('log', '$ '); print('       ', [l for l in v.text().splitlines() if 'slow: pages' in l][-4:]); v.quit(); print('ALL PASSED')
