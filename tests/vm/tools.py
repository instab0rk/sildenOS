#!/usr/bin/env python3
"""The tools for programmers (src/kernel/update.c, lxfs.c, sqfs.c): git, gcc, make and Python from linux/tools.img, which lies over the other image.
   tests/vm/tools.py          tests/vm/tools.py again    on the disk from last time          tests/vm/tools.py [again] self    also builds sildenOS on sildenOS"""
import re, sys
from ffdisk import *
def done(x): return re.search(r'root@\S+ \[\w+\]\$ ', clean(x))      # the prompt is back; the log may write behind it
if 'again' not in sys.argv: prepare('none')
else: [put('/system/snap/fresh/' + n, subprocess.run(['mtype', '-i', str(B/'esp.img'), '::/system/snap/fresh/' + n], capture_output=True, check=True).stdout) for n in ('kernel.efi', 'meta.txt')]
subprocess.run(['mdel', '-i', disk(), '::/system/linux/tools.img'], capture_output=True); subprocess.run(['mmd', '-D', 's', '-i', disk(), '::/t'], capture_output=True)
T = {'a.c': b'#include <stdio.h>\n#include "b.h"\nint main(void) { printf("C says %d\\n", twice(21)); return 0; }\n', 'b.c': b'#include "b.h"\nint twice(int x) { return 2 * x; }\n', 'b.h': b'int twice(int x);\n', 'Makefile': b'a: a.o b.o\n\tgcc -o $@ $^\n%.o: %.c b.h\n\tgcc -O2 -Wall -c -o $@ $<\n',
     'c.cpp': b'#include <iostream>\n#include <map>\n#include <thread>\n#include <regex>\nint main() { std::map<std::string, int> m{{"C++ says", 42}}; std::thread t([&] { for (auto &[k, v] : m) std::cout << k << " " << v << std::endl; }); t.join(); try { throw 7; } catch (int i) { std::cout << "caught " << i << std::endl; } }\n',
     'p.py': b'import subprocess, hashlib, json, sqlite3, concurrent.futures as f, multiprocessing as m, tempfile, os\nprint("sub", subprocess.run(["./a"], capture_output=True, text=True).stdout.strip())\nwith f.ThreadPoolExecutor(4) as e: print("sum", sum(e.map(lambda x: x * x, range(100))))\ndef g(x): return x + 1\nif __name__ == "__main__":\n    c = sqlite3.connect("/tmp/x.db"); c.execute("create table t(a)"); c.execute("insert into t values (5)"); c.commit(); print("sql", c.execute("select a from t").fetchone()[0])\n    with m.Pool(3) as p: print("pool", p.map(g, [1, 2, 3]))\n    print("python is done")\n',
     'git.sh': b'set -e; cd /home/t; rm -rf r r2; mkdir r; cd r; git init -q; git config user.name T; git config user.email t@example.invalid; cp ../a.c ../b.c ../b.h .; git add .; git commit -qm one; echo more >> b.h; git diff --stat | cat; git commit -qam two; git checkout -qb other HEAD~1; echo x > new.txt; git add .; git commit -qm three; git merge -q -m merged main; git log --oneline | wc -l | sed "s/^/commits /"; git gc -q; git fsck; cd ..; git clone -q r r2; cd r2; git status --short | wc -l | sed "s/^/changed /"; git pull -q; git log -1 --format="last %s"; git grep -c twice | cat; echo git is done\n'}
T['testlink.py'] = (ROOT/'tools/testlink.py').read_bytes()
for n, b in T.items(): put('/t/' + n, b)
v = VM('disk', '--mem', '4000'); v.wait('READY', 300); v.wait('$ ', 60); v.run('keymap us', '$ ', 120); v.run('rm -r /home/t', '$ '); v.run('cp /t /home/t', '$ '); v.run('ls /home/t', 'git.sh'); v.wait('$ '); v.run('cd /home/t', '$ ')
def check(cmd, *want, t=120):
    a = time.time(); m = len(v.text()); v.type(cmd + '\n'); e = time.time() + t; x = ''
    while time.time() < e:
        time.sleep(.3); x = clean(v.text()[m:])
        if done(x): break
    at = 0
    for w in want:
        if w not in x[at:]: v.shot('failed'); print(x[-5000:]); v.quit(); raise SystemExit(f'MISSING after {cmd}: {w}')
        at = x.index(w, at) + len(w)
    ok(f'{cmd}  {time.time() - a:.1f} s'); return x
check('git status', 'tools install'); check('tools', 'With tools install'); v.quit(); v.wait_off() if hasattr(v, 'wait_off') else time.sleep(1)
subprocess.run(['mcopy', '-o', '-i', disk(), str(ROOT/'linux/tools.img'), '::/system/linux/tools.img'], check=True)
v = VM('disk', '--mem', '4000'); v.wait('READY', 300); v.wait('$ ', 60); v.run('keymap us', '$ ', 120); v.run('cd /home/t', '$ ')
check('tools', 'are installed'); check('git --version', 'git version 2.'); check('lx ls /usr/bin', 'bash', 'gcc', 'sort')
check('make', 'gcc -O2 -Wall -c -o a.o a.c', 'gcc -o a a.o b.o', 'ended with 0'); check('make', 'is up to date'); check('run a', 'C says 42')
check('g++ -O1 -o c c.cpp', 'ended with 0', t=300); check('run c', 'C++ says 42', 'caught 7'); check('gcc -static -g -o s a.c b.c', 'ended with 0'); check('run s', 'C says 42')
check('python3 p.py', 'sub C says 42', 'sum 328350', 'sql 5', 'pool [2, 3, 4]', 'python is done'); check('python3 -c "import ssl, sys; print(sys.version_info[1], ssl.OPENSSL_VERSION)"', '12 OpenSSL 3')
check('python3 testlink.py', 'Uses a PC with sildenOS from another one', 'ended with'); check('lx bash git.sh', '1 file changed', 'commits 4', 'changed 0', 'last merged', 'git is done', t=300); check('lx which awk', 'awk')
if os.environ.get('NET'): check('git clone --depth 1 https://github.com/instab0rk/sildenOS os', 'ended with 0', t=600); check('lx ls os', 'build.sh')
if 'self' in sys.argv: v.run('cd /home/t/os', '$ '); check('run build.sh', 'compiling the kernel', 'making the bootable image', 'ended with 0', t=900); check('lx ls -l build/sildenOS.iso', 'sildenOS.iso')
v.shot('tools'); v.quit(); print('ALL PASSED')
