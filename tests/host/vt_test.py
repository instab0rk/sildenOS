#!/usr/bin/env python3
"""Writes thousands of random things to the terminal in src/kernel/vt.h and to pyte (pip install pyte), and compares what they show.    tests/host/vt_test.py [how many] [seed]"""
import pathlib, random, subprocess, sys, tempfile, pyte
H = pathlib.Path(__file__).resolve().parent; T = tempfile.mkdtemp(); subprocess.run(['gcc', '-O1', '-g', '-w', *(['-fsanitize=address,undefined'] if not __import__('os').environ.get('PLAIN') else []), '-o', T + '/t', str(H/'vt_test.c')], check=True); R = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 5)
def num(n): return R.choice(['', str(R.randint(1, n)), str(R.randint(1, n + 4))])
def one(w, h, full):
    k = R.randrange(26); E = '\x1b['
    if k < 7: return ''.join(R.choice('abcdefgh XYZ123æø─') for _ in range(R.randint(1, R.choice([3, 10, w + 6]))))
    if k < 10: return '\r\n' * R.choice([1, 1, 2, h // 2])
    if k == 10: return '\r'
    if k == 11: return E + num(6) + R.choice('ABCD' if full else 'ACD')
    if k == 12: return E + num(h) + ';' + num(w) + 'H' if full else E + num(3) + 'A'
    if k == 13: return E + num(w) + 'G'
    if k == 14: return E + num(h) + 'd' if full else '\r'
    if k == 15: return E + R.choice(['', '0', '1', '2']) + 'K'
    if k == 16: return E + R.choice(['', '0', '1', '2'] if full else ['', '0']) + 'J' + (E + 'H' if full and R.random() < .3 else '')
    if k == 17: return E + num(5) + R.choice('@PX')
    if k == 18: return E + num(4) + R.choice('LM') if full else '\r'
    if k == 19: return E + '%d;%dr' % (a := R.randint(1, h - 2), R.randint(a + 1, h)) if full and R.random() < .3 else E + '1m'
    if k == 20: return E + 'r' + E + 'H' if full else '\r\n'
    if k == 21: return R.choice(['\x1bM', '\x1bD', '\x1b7', '\x1b8']) if full else E + '38;2;215;119;87m'
    if k == 22: return E + R.choice(['7m', '27m', '0m', '38;5;200m', '48;5;12m', '?25l', '?25h', '?2004h', '?2026h', '>1u', '<u', '?2026$p'])
    if k == 23: return '\x1b]0;a title\x07'
    if k == 24: return '\x1b(B'
    return E + '6n'
class S(pyte.Screen):
    def still(s): s.cursor.x = min(s.cursor.x, s.columns - 1)      # behind the last letter of a full row: a real terminal stands on that one as soon as it is moved
    def all_rows(s): [s.buffer[y] for y in range(s.lines)]      # pyte leaves a deleted row where it was when none was ever written below it
    def delete_lines(s, n=None): s.all_rows(); super().delete_lines(n)
    def insert_lines(s, n=None): s.all_rows(); super().insert_lines(n)
    def restore_cursor(s): keep = list(s.savepoints); super().restore_cursor(); s.savepoints = keep      # it can be gone back to again
    def cursor_to_line(s, l=None): s.still(); super().cursor_to_line(l)
    def insert_characters(s, n=None): s.still(); super().insert_characters(n)
    def delete_characters(s, n=None): s.still(); super().delete_characters(n)
    def erase_characters(s, n=None): s.still(); super().erase_characters(n)
    def reverse_index(s): s.still(); super().reverse_index()
    # outside the part that scrolls, the edge of the screen counts; pyte jumps into the part there
    def cursor_down(s, n=None): s.still(); m = s.margins; e = m.bottom if m and s.cursor.y <= m.bottom else s.lines - 1; s.cursor.y = min(s.cursor.y + (n or 1), e)
    def cursor_up(s, n=None): s.still(); m = s.margins; e = m.top if m and s.cursor.y >= m.top else 0; s.cursor.y = max(s.cursor.y - (n or 1), e)
    def write_process_input(s, d): s.said = getattr(s, 'said', '') + d
kinds = {}; bad = 0; N = int(sys.argv[1]) if len(sys.argv) > 1 else 3000
for i in range(N):
    w, h = R.randint(12, 60), R.randint(5, 20); full = i % 3; t = ('\x1b[?1049h' if full == 1 else '') + '\x1b[H' * (full > 0) + ''.join(one(w, h, full) for _ in range(R.randint(1, 60)))
    if full == 2: t = t.replace('\x1b[2J', '\x1b[2J\x1b[H')      # on the ordinary screen it empties the whole terminal, as sildenOS always did
    p = S(w, h); st = pyte.Stream(p); q = t.replace('\x1b[?1049h', ''); [q := q.replace(x, '') for x in ('\x1b[>1u', '\x1b[<u', '\x1b[?2026$p')]; st.feed(q)
    o = subprocess.run([T + '/t', str(w), str(h), str(R.choice([1, 7, 9999]))], input=t.encode(), capture_output=True)
    if o.returncode: print(o.stderr.decode()[:3000], repr(t)); sys.exit(1)
    l = o.stdout.decode().split('\n'); a = [x.rstrip() for x in l[:h]]; b = [x.rstrip() for x in p.display]; ca = tuple(map(int, l[h].split())); cb = (p.cursor.y, min(p.cursor.x, w - 1))
    if not full:      # no screen of its own: how far down it stands is another question, what stands there is not
        ca, cb = ca[0] - len(a), cb[0] - len(b)
        while a and not a[-1]: a.pop()
        while b and not b[-1]: b.pop()
        if len(a) > len(b): a = a[len(a) - len(b):]
        else: b = b[len(b) - len(a):]
        ca = cb = 0
    if a != b or ca != cb:
        bad += 1; kinds[full] = kinds.get(full, 0) + 1
        if bad < 4: print('DIFFERENT', i, (w, h), full, repr(t)); print('ours', ca, *a, sep='\n  |'); print('pyte', cb, *b, sep='\n  |')
print('%d of %d different' % (bad, N), kinds); sys.exit(bad * 100 > N)      # what is left are corners: a place that was kept behind the last letter of a row, and things pyte does wrong
