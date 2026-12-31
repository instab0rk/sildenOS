#!/usr/bin/env python3
"""A firmware whose disk driver refuses memory (all but the two pieces that src/kernel/disk.c keeps for this; /system/disk.test): with the help everything is read and written, without it the test fails as it did on the real PC.
What is on the disk is read from outside.    tests/vm/highmem.py"""
import sys, re; sys.argv = ['stdfs.py', 'none']
import pathlib; src = (pathlib.Path(__file__).parent/'stdfs.py').read_text(); exec(compile(src[:src.index("p = {'new'")], 'stdfs.py', 'exec'))
def begin(mode):
    (B/'disk.test').write_text(mode + '\n'); subprocess.run(['mcopy', '-o', '-i', fat(), str(B/'disk.test'), '::/system/disk.test'], check=True)
    v = VM('disk', '--size', '40G'); v.wait('READY', 300); v.wait('$ '); assert 'all other memory is refused' in v.text(); return v
install()
v = begin('rescue'); said(v, 'cp /src/kernel /home/kernel', t=120); said(v, 'cp /src/kernel /system/kernel-copy', t=120); time.sleep(4); t = v.text(); assert 'through memory below 4 GB: done' in t and 'refused too' not in t, t[-3000:]; assert not re.search(r'stdfs: .*failed', t); assert 'none seen' in said(v, 'stdfs'); v.run('poweroff'); v.p.wait(60)
for m in re.findall(r'disk: .*refuses.*', t)[:4]: print('      ', m)
for f in ('fs.c', 'stdfs.c', 'main.c'):
    want = (ROOT/'src/kernel'/f).read_bytes(); assert look('cat', '/home/kernel/' + f)[1] == want, f; assert subprocess.run(['mcopy', '-i', fat(), '::/system/kernel-copy/' + f, '-'], capture_output=True).stdout == want, f
ok('refused memory: files on both partitions are right, ' + clean())
(B/'disk.test').write_text('refuse\n'); subprocess.run(['mcopy', '-o', '-i', fat(), str(B/'disk.test'), '::/system/disk.test'], check=True)
v = VM('disk', '--size', '40G'); v.wait('without help', 60); v.wait('READY', 60); assert 'started from an internal disk' not in v.text(); v.quit(); ok('without the help it fails, so the test is a test')
subprocess.run(['mdel', '-i', fat(), '::/system/disk.test'], check=True); v = VM('disk', '--size', '40G'); v.wait('READY', 300); v.wait('$ '); assert 'the firmware refuses' not in v.text(); v.run('poweroff'); v.p.wait(60); ok('an ordinary firmware: nothing is repeated')
print('ALL PASSED')
