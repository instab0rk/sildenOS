#!/usr/bin/env python3
"""Swap space (src/kernel/swap.c, pager.c): the command, a program that uses more than there is and looks at every page, threads, fork, what a program may do with its memory, no text of it on the disk,
a power cut in the middle, a disk that is nearly full, exhaustion, "swap auto". Needs linux/system.img and gcc. Only when asked for: steam, the same in the small Linux for Steam (linux/steam.img, squashfs-tools), and
fox, tabs of Firefox that hold more than there is (the folder of firefox.py in FOX, root for port 80; "none": the same without swap space).    tests/vm/swap.py [again: on the disk from last time] [command] [eat] [cut] [auto] [auto2] [auto3] [auto4] [full] [end] | steam | fox [none]"""
import os
os.environ.setdefault('SIZE', '40G')
from ffdisk import *
PARTS = ('command', 'eat', 'cut', 'auto', 'auto2', 'auto3', 'auto4', 'full', 'end'); want = [p for p in PARTS + ('steam', 'fox') if p in sys.argv] or PARTS
prepare('none')
D = B/'swap'; D.mkdir(exist_ok=True); SECRET = b'SILDEN-SWAP-SECRET-'
(D/'eat.c').write_text(r'''
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <time.h>
#include <sys/mman.h>
#include <sys/wait.h>
typedef unsigned long u64; enum { W = 512 };
static u64 *mem, np; static unsigned char *ver; static int nt, passes; static volatile long bad;
static double now(void) { struct timespec t; clock_gettime(1, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void fill(u64 *m, u64 p, int v) { u64 x = p * 0x9E3779B97F4A7C15UL + v * 77 + 1; int i; for (i = 0; i < W; i++) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; m[i] = x; } sprintf((char *)m, "SILDEN-SWAP-SECRET-%lu-%d", p, v); }
static int right(u64 *m, u64 p, int v) { u64 b[W]; fill(b, p, v); return !memcmp(b, m, 4096); }
static void wrong(const char *w, u64 p) { if (bad++ < 5) printf("WRONG %s: page %lu\n", w, p), fflush(stdout); }
static void *work(void *a) {                                 /* each thread its own pages, all over the memory */
    long t = (long)a; u64 n = np / nt, k, r = t * 7919 + 13; int q; for (k = 0; k < n; k++) fill(mem + (k * nt + t) * W, k * nt + t, 0);
    for (q = 0; q < passes; q++) for (k = 0; k < n; k++) { u64 p; r = r * 6364136223846793005UL + 1442695040888963407UL; p = ((q & 1 ? (r >> 20) % n : k)) * nt + t; if (!right(mem + p * W, p, ver[p])) wrong("pass", p); if ((r >> 40) % 3 == 0) ver[p]++, fill(mem + p * W, p, ver[p]); }
    return 0;
}
static int back;      /* from the end to the start: then only what went out has to come back, not everything */
static void all(const char *w) { u64 q, p, n = np / nt * nt; for (q = 0; q < n; q++) if (p = back ? n - 1 - q : q, !right(mem + p * W, p, ver[p])) wrong(w, p); }
int main(int c, char **v) {
    long mb = c > 1 ? atol(v[1]) : 100; pthread_t th[64]; long i; double t = now(); int st; nt = c > 2 ? atoi(v[2]) : 1; passes = c > 3 ? atoi(v[3]) : 2; np = mb * 256; back = c > 4 && strstr(v[4], "back");
    mem = mmap(0, np * 4096, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); ver = calloc(np, 1); if (mem == MAP_FAILED) { printf("no memory\n"); return 1; }
    for (i = 0; i < nt; i++) pthread_create(&th[i], 0, work, (void *)i); for (i = 0; i < nt; i++) pthread_join(th[i], 0); printf("%ld MB, %d threads, %d passes: %.1f s\n", mb, nt, passes, now() - t); fflush(stdout); t = now(); all("again"); printf("once through: %.1f s\n", now() - t); fflush(stdout);
    if (c > 4 && strstr(v[4], "fork")) {                      /* parent and child have the same pages, also those that are away, and then change them */
        u64 p; int f; for (f = 0; f < 2; f++) if (!fork()) { bad = 0; for (p = f; p < np / nt * nt; p += 3) { if (!right(mem + p * W, p, ver[p])) wrong("child", p); ver[p] += 9; fill(mem + p * W, p, ver[p]); } for (p = f; p < np / nt * nt; p += 3) if (!right(mem + p * W, p, ver[p])) wrong("child later", p); _exit(bad != 0); }
        all("beside children"); for (f = 0; f < 2; f++) { wait(&st); if (st) bad++, printf("a child ended with %x\n", st); } all("after children"); printf("fork: %.1f s\n", now() - t); fflush(stdout); }
    if (c > 4 && strstr(v[4], "tricks")) {
        u64 q = np / 8, p, *m2, *m3; mprotect(mem, q * 4096, 0); m3 = mmap(0, q * 4096, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); for (p = 0; p < q; p++) m3[p * W] = p; mprotect(mem, q * 4096, 1); for (p = 0; p < q && p < np / nt * nt; p++) if (!right(mem + p * W, p, ver[p])) wrong("after no access", p); mprotect(mem, q * 4096, 3);
        m2 = mremap(mem, q * 4096, q * 8192, MREMAP_MAYMOVE); if (m2 == MAP_FAILED) wrong("mremap", 0); else { for (p = 0; p < q; p++) if (!right(m2 + p * W, p, ver[p])) wrong("moved", p); for (; p < 2 * q; p++) if (m2[p * W + 5]) wrong("not empty", p); madvise(m2, q * 4096, MADV_DONTNEED); for (p = 0; p < q; p++) if (m2[p * W] || m2[p * W + 511]) wrong("given back, not empty", p); munmap(m2, q * 8192); } for (p = 0; p < q; p++) if (m3[p * W] != p || m3[p * W + 9]) wrong("nearly empty", p);
        { FILE *f = fopen("/home/swap-test.bin", "w"); char *b = (char *)(mem + q * W); size_t z = 40 << 20, i2; fwrite(b, 1, z, f); fclose(f); f = fopen("/home/swap-test.bin", "r"); char *d = malloc(z); if (fread(d, 1, z, f) != z || memcmp(d, b, z)) wrong("a file", 0); fclose(f); unlink("/home/swap-test.bin"); (void)i2; }      /* calls that take their data from pages that are away */
        printf("tricks: done\n"); }
    if (c > 4 && strstr(v[4], "stay")) for (;;) { all("later"); printf("round\n"); fflush(stdout); }
    if (c > 4 && strstr(v[4], "info")) { FILE *f = fopen("/proc/meminfo", "r"); char l[200]; while (fgets(l, 200, f)) printf("%s", l); }
    printf(bad ? "%ld pages are WRONG\n" : "every page is right\n", (long)bad); return bad != 0;
}
''')
subprocess.run(['gcc', '-O2', '-w', '-static', '-pthread', '-o', str(D/'eat'), str(D/'eat.c')], check=True); subprocess.run(['mcopy', '-o', '-i', disk(), str(D/'eat'), '::/system/eat'], check=True)
def start(mem='2000'): v = VM('disk', '--mem', mem); v.wait('READY', 300); v.wait('$ ', 60); v.run('keymap us', '$ ', 120); return v
def said(c, w='$ ', t=60): n = len(v.text()); v.run(c); time.sleep(.4); v.mark = n + len(c); v.wait(w, t); time.sleep(.3); return clean(v.text()[n:])
def fill(mb, x): said("lx bash -c 'mkdir -p /home/large; for i in $(seq 1 %d); do dd if=/dev/zero of=/home/large/%s$i bs=1M count=200 2>&1 | grep left; done; echo is done'" % (mb // 200, x), '\nis done', 500); v.wait('$ ')      # in pieces: what is written stays in memory until the file is closed
def eat(a, t=500): r = said('run /home/eat ' + a, 'ended with', t); print('\n'.join('       ' + l for l in r.split('\n') if re.match(r'\d+ MB,|once|fork|tricks|every|WRONG|Mem|Swap|.*swap:|.*no memory', l))); assert 'every page is right' in r and 'WRONG' not in r, r[-2500:]; time.sleep(.5); return r
v = start(); said('cp /system/eat /home/eat')
if 'command' in want:
    said('swap off'); t = said('swap'); assert 'off' in t, t; t = said('swap 40'); assert 'room for' in t and 'at most' in t, t; print('      ', t.split('\n')[1]); t = said('swap 200'); assert 'usage' in t; r = said('swap 4'); assert '4 GB of swap space' in r and 'encrypted' in r, r; t = said('swap'); print('\n'.join('       ' + l for l in t.split('\n')[1:7])); assert '4 GB on the disk' in t; t = said('stdfs check', 'files and', 120); assert 'Everything is in order' in t, t; t = said('log | grep swap'); assert 'with the processor' in t, t
    said('swap 2'); assert '2 GB on the disk' in said('swap'); said('swap 4'); v.run('reboot'); v.wait('READY', 200); v.wait('$ '); v.run('keymap us', '$ '); assert '4 GB on the disk' in said('swap'); v.run('swap off', 'free again'); assert 'off. swap auto' in said('swap'); t = said('stdfs check', 'files and', 120); assert 'Everything is in order' in t, t; ok('the command, a restart, off again')
said('swap 4')
if 'eat' in want:
    r = eat('400 2 2 info'); assert re.search(r'SwapTotal: +4194304 kB', r) and int(re.search(r'MemTotal: +(\d+)', r).group(1)) < 2100000, r; t = said('swap'); assert 'programs: 0 MB' in t and ' 0 MB written' in t, t; ok('what fits into the memory is not written to the disk')
    eat('2400 1 2'); t = said('swap'); print('      ', *[l for l in t.split('\n') if 'since' in l]); assert ' 0 MB written' not in t and 'programs: 0 MB' in t, t; ok('2400 MB in a PC with 2000, one thread'); eat('2800 6 2'); ok('2800 MB, six threads'); eat('1700 3 1 fork'); ok('fork'); eat('2200 2 1 tricks'); ok('memory that is locked, moved, given back; files')
    v.run('run /home/eat 2400 3 1 stay', 'round', 400); time.sleep(1); v.key('ctrl', 'c'); v.wait('ended with', 30); time.sleep(.5); t = said('swap'); assert 'programs: 0 MB' in t, t; print('\n'.join('       ' + l for l in clean(v.text()).split('\n') if 'swap: ' in l)); t = said('log'); assert not re.search('swap: (slot|what comes|the disk does not)', t), t; ok('and nothing is left when it is ended')
    t = said('stdfs check', 'files and', 120); assert 'Everything is in order' in t, t
    v.run('poweroff'); v.p.wait(60)
    with open(B/'disk.img', 'rb') as f:                                       # the holes of the file are skipped
        at = 0; n = 0; end = os.fstat(f.fileno()).st_size; prog = (D/'eat').read_bytes()
        while at < end:
            try: at = os.lseek(f.fileno(), at, os.SEEK_DATA)
            except OSError: break
            stop = os.lseek(f.fileno(), at, os.SEEK_HOLE)
            while at < stop: f.seek(at); b = f.read(64 << 20); n += len(re.findall(SECRET + rb'\d', b)); at += len(b)
    print('       pages with their text on the disk:', n); assert n <= 10240 * 2 + 10, n; ok('what the program had in memory is not readable on the disk')      # 40 MB of it are the file that it wrote itself and deleted, twice at most
    v = start(); t = said('swap'); assert '4 GB on the disk' in t, t
if 'cut' in want:
    for k in range(3):
        v.run('run /home/eat 2600 4 9 stay', None); v.wait('eat', 30); time.sleep(12 + k * 7); said_ = v.text(); v.quit(); print('      ', stdfs('check').decode().strip()); assert b'clean' in stdfs('check'); v = start(); t = said('swap'); assert '4 GB on the disk' in t and 'programs: 0 MB' in t, t; t = said('stdfs check', 'files and', 120); assert 'Everything is in order' in t, t; r = said('cat /home/eat > /home/eat2; lx cmp /home/eat /home/eat2 && echo the same'); assert 'the same' in r.split('\n', 1)[1], r
    ok('the plug, three times in the middle')
if 'end' in want:
    m = len(v.text()); r = said('run /home/eat 9000 4 1', 'ended with', 500); print('\n'.join('       ' + l[:200] for l in r.split('\n') if 'memory' in l or 'ended with' in l)); assert 'no memory is left' in r and 'ended with 139' in r, r[-2000:]; time.sleep(2); v.shot('swap_end'); t = said('swap'); assert 'programs: 0 MB' in t, t; eat('500 2 1'); ok('more than memory and swap space together: the program ends, the PC goes on')
    v.run('run /home/eat 1900 2 1 stay', 'round', 300); v.key('ctrl', 'c'); v.wait('ended with', 30); time.sleep(.5)
# swap auto: it grows and shrinks by itself. Four parts that do not need each other
now = lambda: (lambda t: (float(re.search(r'swap +([\d.]+) (MB|GB) on the disk now', t).group(1)) * (1000 if re.search(r'swap +[\d.]+ GB on the disk now', t) else 1), t))(said('swap'))
def smaller(below, t=200):
    e = time.time() + t * (1 if os.path.exists('/dev/kvm') else 3)
    while 1:
        n, x = now()
        if n <= below: return n
        assert time.time() < e, x; time.sleep(5)
if 'auto' in want:
    said('swap off'); free0 = float(re.search(r'([\d.]+) GB free', said('stdfs')).group(1)); t = said('swap auto'); assert 'by itself' in t, t; n, t = now(); assert n == 0 and 'up to 4 GB' in t, t; assert 'already' in said('swap auto'); eat('400 2 1'); assert now()[0] == 0; ok('swap auto: nothing of the disk while there is memory')
    r = eat('2800 4 2 info'); n, t = now(); print('      ', t.split('\n')[2]); assert 700 < n < 2500, t; free1 = float(re.search(r'([\d.]+) GB free', said('stdfs')).group(1)); assert free0 - free1 > .6, (free0, free1); smaller(0); free2 = float(re.search(r'([\d.]+) GB free', said('stdfs')).group(1)); assert abs(free0 - free2) < .2, (free0, free2); ok('it grows with what is needed, and all of it comes back after a minute')
    eat('1900 4 1 fork'); eat('2200 2 1 tricks'); ok('fork, and memory that moves')
if 'auto2' in want:                                                         # a large one comes and goes beside a small one that stays and looks at each of its pages all the time: what is still in use at the end moves together
    said('swap off'); assert 'by itself' in said('swap auto'); r = said("lx bash -c '/home/eat 900 2 1 stay > /home/stay.txt & sleep 20; /home/eat 2000 2 2; sleep 140; tail -n 2 /home/stay.txt; /home/eat 2000 2 1; echo; tail -n 2 /home/stay.txt; echo is done'", '\nis done', 900); v.wait('ended with', 30); time.sleep(.5)
    t = clean(v.text()); print('\n'.join('       ' + l for l in t.split('\n') if 'swap: ' in l)); assert 'WRONG' not in r and r.count('every page is right') == 2 and r.count('round') >= 2, r[-3000:]; assert re.search(r'on the disk now, it was', r), r[-3000:]; assert not re.search('swap: (slot|what comes|the disk does not|it could not)', t), t[-3000:]
    smaller(0); ok('pages that are still in use move together, and stay right')
if 'auto3' in want:                                                         # memory and swap space are full: the one that has the most ends, and not the small one
    said('swap off'); assert 'by itself' in said('swap auto'); r = said("lx bash -c '/home/eat 700 2 1 stay > /home/stay.txt & sleep 20; /home/eat 9000 3 1 stay; echo the large one has ended; sleep 15; wc -l < /home/stay.txt; sleep 25; wc -l < /home/stay.txt; tail -n 1 /home/stay.txt; echo is done'", '\nis done', 900); v.wait('ended with', 30)
    print('\n'.join('       ' + l for l in clean(v.text()).split('\n') if 'no memory' in l)); n = [int(x) for x in re.findall(r'^(\d+)$', r, re.M)]; assert re.search('no memory is left(:| for) eat', r) and len(n) == 2 and n[1] > n[0] and 'round' in r, r[-3000:]; smaller(0); t = said('stdfs check', 'files and', 120); assert 'Everything is in order' in t, t; ok('memory and swap space are full: the largest program ends, the small one and the PC go on')
if 'auto4' in want:
    said('swap off'); assert 'by itself' in said('swap auto')
    v.run('reboot'); v.wait('READY', 300); v.wait('$ '); v.run('keymap us', '$ '); n, t = now(); assert n == 0, t; ok('still on after a restart')
    # files need the room: it gives back what it can at once
    free = float(re.search(r'([\d.]+) GB free', said('stdfs')).group(1)); fill(int((free - 3.2) * 1000) // 200 * 200, 'c'); r = eat('2400 4 1'); n, t = now(); print('      ', t.split('\n')[2]); fill(1400, 'd'); time.sleep(25); n, t = now(); print('      ', t.split('\n')[2]); assert n <= 32, t; said('rm /home/large'); said('trash empty', 'for good', 90); assert 'Everything is in order' in said('stdfs check', 'files and', 120); v.run('swap off', 'free again'); said('swap 4'); ok('a full disk: files go first')
if 'full' in want:
    said('swap off'); t = said('stdfs'); print('      ', re.search(r'STDfs.*free', t).group(0)); free = float(re.search(r'([\d.]+) GB free', t).group(1)); n = int((free - 3.6) * 1000)
    fill(n, 'a'); time.sleep(3); t = said('swap 4'); print('      ', t.split('\n')[1]); assert 'room for 1 GB at most' in t, t; t = said('swap 1'); assert '1 GB of swap space' in t, t
    fill(9000, 'b'); time.sleep(3); t = said('stdfs check', 'files and', 200); assert 'Everything is in order' in t, t; eat('2300 2 1'); said('rm /home/large'); said('trash empty', 'for good', 90); assert 'Everything is in order' in said('stdfs check', 'files and', 120); ok('a disk that is nearly full, and one that is full')
if 'steam' in want:                                                     # its Linux with another beginning: only the program from above
    v.quit(); R = B/'swap/root'; subprocess.run(['rm', '-rf', str(R)]); subprocess.run(['unsquashfs', '-q', '-n', '-d', str(R), str(ROOT/'linux/steam.img')], check=True); subprocess.run(['cp', str(D/'eat'), str(R/'silden/eat')], check=True); subprocess.run(['cp', str(ROOT/'linux/steam/init'), str(R/'silden/init')], check=True)
    (R/'silden/session').write_text('#!/bin/bash\ncat /proc/swaps; free -m; /silden/eat 500 2 1; grep pswpout /proc/vmstat; /silden/eat 3200 4 0 back; grep pswp /proc/vmstat; free -m; echo "test: that was all"\n'); I = B/'swap/steam.img'; I.unlink(missing_ok=True); subprocess.run(['mksquashfs', str(R), str(I), '-comp', 'zstd', '-Xcompression-level', '3', '-b', '256K', '-noappend', '-quiet', '-no-progress'], check=True, stdout=subprocess.DEVNULL)
    for p, n in ((ROOT/'linux/kernel-steam', 'kernel-steam'), (I, 'steam.img')): subprocess.run(['mcopy', '-o', '-i', disk(), str(p), '::/system/linux/' + n], check=True)
    v = start('4600'); said('swap 4'); m = len(v.text()); v.run('steam old test'); v.wait('test: that was all', 480); v.wait('switched itself off', 60); t = clean(v.text()[m:]); print('\n'.join('       ' + l[:180] for l in t.split('\n') if re.search(r'swap|Swap|vd|MB, |once|fork|every|WRONG|test: |Mem|pswp', l))); assert t.count('every page is right') == 2 and 'WRONG' not in t and 'pswpout 0' in t; time.sleep(2); v.key('f1'); time.sleep(1); t = said('swap'); print('\n'.join('       ' + l for l in t.split('\n')[1:6])); assert '4 GB on the disk' in t and 'Steam' not in t and ' 0 MB written' not in t, t; assert 'off' in said('swap off') and 'Everything is in order' in said('stdfs check', 'files and', 120); ok("Steam's Linux")
if 'fox' in want:
    import http.server, threading, functools, urllib.parse
    F = os.environ.get('FOX', '/root/moz'); V = sorted(p.name for p in (pathlib.Path(F)/'pub/firefox/releases').iterdir())[-1]; got = {}; asked = []; none = 'none' in sys.argv; MBS = 400
    PAGE = b"""<!doctype html><title>Fill</title><h1 id=h>...</h1><script>const q=new URLSearchParams(location.search),n=+q.get('n'),mb=+q.get('mb'),P=1<<22,a=[];onerror=m=>{h.textContent=m;fetch('/error?n='+n+'&m='+m)};const w=i=>(Math.imul(i^(i>>>13),0x9E3779B1)+n*7919)>>>0;for(let k=0;k<mb/16;k++){const b=a[k]=new Uint32Array(P);for(let i=0;i<P;i++)b[i]=w(k*P+i)}
fetch('/filled?n='+n);let c=0;function look(){let b=0;for(let k=0;k<a.length;k++)for(let i=0;i<P;i++)if(a[k][i]!==w(k*P+i))b++;c++;h.textContent='tab '+n+', '+c+' times, '+b+' wrong';fetch('/looked?n='+n+'&c='+c+'&bad='+b)}setInterval(look,15000+n*1000)</script>"""
    class H(http.server.SimpleHTTPRequestHandler):
        def log_message(s, *a): pass
        def do_HEAD(s): s.do(True)
        def do_GET(s): s.do(False)
        def do(s, head):
            asked.append(s.path); u = urllib.parse.urlparse(s.path); q = dict(urllib.parse.parse_qsl(u.query))
            if s.path == '/get': s.send_response(302); s.send_header('Location', '/pub/firefox/releases/' + V + '/linux-x86_64/en-US/firefox-' + V + '.tar.xz'); s.end_headers(); return
            if s.path.startswith('/pub'): return super().do_HEAD() if head else super().do_GET()
            if u.path in ('/filled', '/looked'): got.setdefault(int(q['n']), []).append((time.time(), u.path, int(q.get('c', 0)), int(q.get('bad', 0))))
            s.send_response(200); s.send_header('Content-Type', 'text/html'); s.send_header('Content-Length', str(len(PAGE))); s.end_headers(); head or s.wfile.write(PAGE)
    threading.Thread(target=http.server.ThreadingHTTPServer(('0.0.0.0', 80), functools.partial(H, directory=F)).serve_forever, daemon=True).start()
    v.quit(); put('/system/browser.cfg', b''); put('/system/linux/linux.cfg', b'append=from=http://10.0.2.2/get sums=http://10.0.2.2/pub/firefox/releases\n'); v = VM('disk', '--mem', '3500', '--kbd', 'ps2'); v.wait('READY', 300); v.wait('NET online', 60); v.run('keymap us', '$ '); said('swap off' if none else 'swap 4'); v.key('f5'); time.sleep(1); v.key('ret'); v.wait('firefox: a picture', 400); time.sleep(12); v.key('f5'); time.sleep(.5); v.key('ret'); time.sleep(2); tabs = 0
    for n in range(1, 8):
        v.key('f5'); time.sleep(1); v.key('ctrl', 't'); time.sleep(1.5); v.type(f'10.0.2.2/fill?n={n}&mb={MBS}\n'); e = time.time() + 60
        while time.time() < e and n not in got: time.sleep(.5)
        if n not in got: print(f'       tab {n} does not come', asked[-8:]); v.key('f5'); time.sleep(2); v.shot('swap_fox1'); break
        tabs = n; print(f'       tab {n}: {MBS} MB', flush=True)
    a = time.time(); time.sleep(75); live = [n for n in got if any(x[1] == '/looked' and x[0] > a + 25 for x in got[n])]; bad = sum(x[3] for n in got for x in got[n]); v.key('f1'); time.sleep(1); t = said('swap'); print('\n'.join('       ' + l for l in t.split('\n')[1:6])); print(f'       {tabs} tabs with {MBS} MB each were opened, {len(live)} live: {live}, wrong: {bad}'); v.key('f5'); time.sleep(2); v.shot('swap_fox'); v.key('f1'); time.sleep(1)
    v.run('browser report', 'photo of this', 40); print('\n'.join('       ' + l[:300] for l in clean(v.text()).split('\n') if re.search('swap: |needed|memory is left|Longest', l))); assert not bad; assert none or len(live) >= 6, 'too few tabs'; ok(f'Firefox with {len(live)} * {MBS} MB in tabs')
v.quit(); print('ALL PASSED')
