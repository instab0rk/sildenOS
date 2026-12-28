#!/usr/bin/env python3
"""A picture on the clipboard, both ways: a screenshot pasted into a page in Firefox, a picture copied in Firefox saved from FILES. Needs the disk that tests/vm/firefox.py leaves, and root
for port 80.   tests/vm/sharepic.py"""
import io, threading, http.server, os
src = (__import__('pathlib').Path(__file__).parent/'share.py').read_text(); exec(src[src.index('import re'):src.index("v = VM('disk'")])
P = Image.new('RGB', (640, 400)); P.putdata([((x * 3) & 255, (y * 5) & 255, (x ^ y) & 255) for y in range(400) for x in range(640)]); o = io.BytesIO(); P.save(o, 'PNG'); PIC = o.getvalue()
DOC = '''<!doctype html><meta charset=utf-8><title>Pic</title><style>body{margin:0;background:#0044cc;color:#fff}</style><img src=/pic.png style="position:absolute;left:400px;top:200px">
<script>document.onpaste=e=>{let f=e.clipboardData.files[0];fetch('/pasted?'+(f?f.type:'none'),{method:'POST',body:f||''});e.preventDefault()}</script>'''
def get(s):
    got.append(s.path); s.out(PIC, 'image/png') if s.path == '/pic.png' else s.out(DOC.encode())
H.do_GET = get
[put(d + f, (ROOT/('src' + f)).read_bytes()) for d in ('/src', '/silden/snap/fresh/src') for f in ('/live/files.wren', '/kernel/silden.wren')]; subprocess.run(['mdel', '-i', disk(), '::/home/pictures/*'], capture_output=True, input=b'')
v = VM('disk', '--mem', '4500', '--kbd', 'ps2'); v.wait('READY', 250); v.wait('$ '); time.sleep(1); v.run('keymap us', '$ ')
code = (ROOT/'tests/vm/topbar.py').read_text(); exec('def ev(' + code.split('def ev(')[1].split('def btn(')[0])           # the pointer
# a new Firefox covers the page with its welcome, as in firefox.py
g = len(got); term('web http://10.0.2.2/zero'); until(lambda: '/zero' in got[g:], 120, 'the first page'); time.sleep(8); v.key('ret'); time.sleep(1); v.key('alt', '2'); time.sleep(1)
# a screenshot -> Firefox
page('one'); v.key('f1'); time.sleep(.6); v.key('meta_l', 's'); v.wait('screenshot: /', 30); name = re.findall(r'screenshot: (\S+),', v.text())[-1]; time.sleep(3); v.key('f5'); time.sleep(3); a = shot('sp_ff'); print('       in front:', blue(a)); v.key('ctrl', 'v')
until(lambda: any(k.startswith('/pasted') for k in posted), 20, 'the pasted picture'); k = next(k for k in posted if k.startswith('/pasted')); 
if not posted[k]: print('       (nothing the first time: the emulated PC was too slow for Firefox)'); posted.clear(); time.sleep(3); v.key('ctrl', 'v'); until(lambda: posted, 20, 'the picture'); k = next(iter(posted))
assert k == '/pasted?image/png', (k, len(posted[k])); mine = Image.open(io.BytesIO(posted[k])).convert('RGB'); ok(f'a screenshot, pasted in Firefox: {mine.size}')
# Firefox -> FILES: the menu of the picture, "Copy Image"
arrow_at = lambda x, y: to(x // 10, y // 20); arrow_at(700, 500); time.sleep(.5); [ (ev({'type': 'btn', 'data': {'down': d, 'button': 'right'}}), time.sleep(.15)) for d in (True, False)]; time.sleep(2); shot('sp_menu'); m = len(v.text()); v.key('y'); v.wait('Linux: copied a picture', 20); ok('copied in Firefox')
time.sleep(1); term('mkdir /home/pics'); term('files /home/pics'); time.sleep(1); v.key('v'); time.sleep(1.5); shot('sp_files'); t = term('ls /home/pics'); f = re.search(r'picture-\S+\.png', t); assert f, t; ok('saved from FILES')
v.type('echo a'); v.key('ctrl', 'v'); time.sleep(.6); shot('sp_term'); v.type('b\n'); time.sleep(1); assert 'ab' in clean(v.text()[-300:]); ok('in the terminal it does no harm')
v.run('browser close'); time.sleep(6); v.quit(); b = read('/home/pics/' + f[0]); assert list(Image.open(io.BytesIO(b)).convert('RGB').get_flattened_data()) == list(P.get_flattened_data()); ok('point by point the same')
b = read(name); assert list(Image.open(io.BytesIO(b)).convert('RGB').get_flattened_data()) == list(mine.get_flattened_data()); ok('and so is the screenshot'); print('ALL PASSED')
