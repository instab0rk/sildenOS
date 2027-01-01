#!/usr/bin/env python3
"""Makes the files of a release, for GitHub and for "update" inside sildenOS (src/kernel/update.c). Run it after build.sh.
   tools/release.py <folder>            the ISO, update.txt, the pack, Linux in parts, SHA256SUMS
   tools/release.py --pack <file>       only the pack, for "update file" and tools/testlink.py
   tools/release.py linux-id            a number for what the Linux image is made of (linux/base.sh and what it puts in);   tools-id, steam-id, games-id: the same for the tools, for Steam's Linux, and for what Steam needs without it
The version comes from src/kernel/kernel.h, what is new from the first part of CHANGES.md."""
import datetime, gzip, hashlib, pathlib, re, shutil, struct, sys
ROOT = pathlib.Path(__file__).resolve().parent.parent; PART = 24 << 20
def linux_id():
    h = hashlib.sha256()
    for f in [ROOT/'linux/base.sh', ROOT/'linux/cage', *sorted(p for p in (ROOT/'linux/system').rglob('*') if p.is_file())]: h.update(str(f.relative_to(ROOT)).encode() + b'\0' + f.read_bytes() + b'\0')
    return h.hexdigest()[:16]
def tools_id(): return hashlib.sha256((ROOT/'linux/tools.sh').read_bytes() + linux_id().encode() + hashlib.sha256((ROOT/'linux/system.img').read_bytes()).digest()).hexdigest()[:16]      # it lies over exactly this system.img
def steam_id():
    h = hashlib.sha256()
    for f in [ROOT/'linux/steam.sh', ROOT/'linux/system/clip', *sorted(p for d in ('linux/steam', 'linux/system/etc') for p in (ROOT/d).rglob('*') if p.is_file() and '__pycache__' not in p.parts)]: h.update(str(f.relative_to(ROOT)).encode() + b'\0' + f.read_bytes() + b'\0')
    return h.hexdigest()[:16]
if sys.argv[1:] == ['steam-id']: print(steam_id()); sys.exit()
if sys.argv[1:] == ['linux-id']: print(linux_id()); sys.exit()
def games_id(): return hashlib.sha256((ROOT/'linux/games.sh').read_bytes() + linux_id().encode() + hashlib.sha256((ROOT/'linux/system.img').read_bytes()).digest()).hexdigest()[:16]
if sys.argv[1:] == ['games-id']: print(games_id()); sys.exit()
if sys.argv[1:] == ['tools-id']: print(tools_id()); sys.exit()
only = len(sys.argv) == 3 and sys.argv[1] == '--pack'
if len(sys.argv) != 2 and not only: sys.exit(__doc__)
if only: out = pathlib.Path(sys.argv[2])
else: out = pathlib.Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True); assert not any(out.iterdir()), f'{out} is not empty'
V = re.search(r'OS_VERSION "([^"]+)"', (ROOT/'src/kernel/kernel.h').read_text())[1]; assert V in (ROOT/'src/boot/loader.c').read_text(), 'src/boot/loader.c has another version'
changes = (ROOT/'CHANGES.md').read_text(); m = re.search(r'^## (\S+)[^\n]*\n(.*?)(?=^## |\Z)', changes, re.M | re.S); assert m and m[1] == V, f'CHANGES.md does not begin with ## {V}'
notes = [' '.join(x.split()) for x in re.findall(r'^- (.*?)(?=^- |\Z)', m[2], re.M | re.S)]; assert notes and len(notes) <= 12
S = ROOT/'build/stage'; files = {'kernel.efi': ROOT/'build/kernel.efi', 'efi/boot/bootx64.efi': ROOT/'build/bootx64.efi'}
def tree(folder, name, skip=()): files.update({f'{name}/{p.relative_to(folder).as_posix()}': p for p in sorted(folder.rglob('*')) if p.is_file() and '__pycache__' not in p.parts and p.name not in skip})
tree(ROOT/'src', 'src'); tree(ROOT/'assets/fonts', 'fonts'); tree(ROOT/'assets/firmware/mediatek', 'firmware'); tree(ROOT/'programs', 'programs')
files['firmware/nvidia/driver.snv'] = ROOT/'nvidia/driver.snv'; files['firmware/nvidia/COPYING'] = ROOT/'linux/gpu/COPYING'; assert only or files['firmware/nvidia/driver.snv'].exists(), 'nvidia/driver.snv is missing: tools/nvidia-driver.sh'
if not files['firmware/nvidia/driver.snv'].exists(): del files['firmware/nvidia/driver.snv'], files['firmware/nvidia/COPYING']
for n in ('kernel', 'kernel-steam', 'kernel-nvidia', 'gpu.img', 'test.img', 'README', 'silden.config', 'steam.config', 'pass.config', 'nvidia.config', 'silden.patch', 'packages.txt', 'tools-packages.txt', 'steam-packages.txt', 'games-packages.txt', 'cage.patch', 'cage.LICENSE'): files['linux/' + n] = ROOT/'linux'/n
b = bytearray(b'SILDENPACK1\n')
for n, p in files.items(): d = p.read_bytes(); e = n.encode(); assert len(e) < 300 and len(n.encode()) == len(n), n; b += struct.pack('<II', len(e), len(d)) + e + d
b += struct.pack('<II', 0, 0); pack = gzip.compress(bytes(b), 9, mtime=0); assert len(pack) < 60 << 20
if only: out.write_bytes(pack); print(f'{V}: {out} {len(pack) / 1e6:.1f} MB'); sys.exit()
names = []; sha = lambda d: hashlib.sha256(d).hexdigest()
def add(n, d): (out/n).write_bytes(d); names.append(n); return f'{n} {len(d)} {sha(d)}'
t = [f'version={V}', f'date={datetime.date.today()}', 'pack=' + add(f'sildenOS-{V}.pack', pack)]
img = (ROOT/'linux/system.img').read_bytes(); t += [f'linux={sha(img)}', f'linuxsource={linux_id()}']
t += ['part=' + add(f'sildenOS-{V}-linux.{i + 1}', img[o:o + PART]) for i, o in enumerate(range(0, len(img), PART))]; assert len(img) <= 16 * PART
img = (ROOT/'linux/tools.img').read_bytes(); t += [f'tools={sha(img)}', f'toolssource={tools_id()}'] + ['toolpart=' + add(f'sildenOS-{V}-tools.{i + 1}', img[o:o + PART]) for i, o in enumerate(range(0, len(img), PART))]; assert len(img) <= 16 * PART
img = (ROOT/'linux/steam.img').read_bytes(); t += [f'steam={sha(img)}', f'steamsource={steam_id()}'] + ['steampart=' + add(f'sildenOS-{V}-steam.{i + 1:02}', img[o:o + PART]) for i, o in enumerate(range(0, len(img), PART))]; assert len(img) <= 32 * PART
img = (ROOT/'linux/games.img').read_bytes(); t += [f'games={sha(img)}', f'gamessource={games_id()}'] + ['gamepart=' + add(f'sildenOS-{V}-games.{i + 1}', img[o:o + PART]) for i, o in enumerate(range(0, len(img), PART))]; assert len(img) <= 16 * PART
plain = lambda s: re.sub(r'\*\*|`', '', s)[:250]
t += ['note=' + plain(n) for n in notes]; add('update.txt', ('\n'.join(t) + '\n').encode())
shutil.copy(ROOT/'build/sildenOS.iso', out/f'sildenOS-{V}.iso'); names.append(f'sildenOS-{V}.iso'); shutil.copy(ROOT/'tools/write-usb.sh', out/'write-usb.sh'); names.append('write-usb.sh')
(out/'SHA256SUMS').write_text(''.join(f'{hashlib.sha256((out/n).read_bytes()).hexdigest()}  {n}\n' for n in sorted(names)))
(out.parent/(out.name + '-notes.md')).write_text(m[2].strip() + f"""

**On a PC with sildenOS:** type `update`.

**New installation:** write `sildenOS-{V}.iso` to a USB stick (`sudo ./write-usb.sh /dev/sdX`, or Ventoy), start from it, and type `install`. An installed sildenOS that is older than 1.18 gets this version with `upgrade` from the stick.

The other files belong to `update`; `SHA256SUMS` has the sums of all of them.
""")
print(f'{V}: ' + ', '.join(f'{n} {(out/n).stat().st_size / 1e6:.1f} MB' for n in names))
