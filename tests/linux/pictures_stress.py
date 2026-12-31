#!/usr/bin/env python3
"""Torments linux/steam/pictures.c in a real window manager: two Vulkan programs at once, windows that change their size and are full screen and back all the time, windows destroyed by force and programs killed; and counts what stays behind.
pictures_stress.py <seconds> <pictures_test> [vkcube]       needs an X server with a window manager, libX11 and SILDEN_PICTURES=1 (linux/steam/start, "torment")"""
import ctypes as C, os, random, signal, subprocess, sys, tempfile, time
X = C.CDLL('libX11.so.6'); X.XOpenDisplay.restype = C.c_void_p; X.XInternAtom.restype = C.c_ulong; X.XDefaultRootWindow.restype = C.c_ulong; D = X.XOpenDisplay(None); assert D, 'no X server'; D = C.c_void_p(D); root = X.XDefaultRootWindow(D); R = random.Random(5)
HANDLER = C.CFUNCTYPE(C.c_int, C.c_void_p, C.c_void_p); quiet = HANDLER(lambda d, e: 0); X.XSetErrorHandler(quiet)           # windows go away under our hands
class Msg(C.Structure): _fields_ = [('type', C.c_int), ('serial', C.c_ulong), ('send', C.c_int), ('dpy', C.c_void_p), ('win', C.c_ulong), ('kind', C.c_ulong), ('format', C.c_int), ('l', C.c_long * 5), ('pad', C.c_long * 12)]
atom = lambda n: X.XInternAtom(D, n.encode(), 0)
def state(w, on, *names): m = Msg(type=33, dpy=D, win=w, kind=atom('_NET_WM_STATE'), format=32); m.l[:] = [on, atom(names[0]), atom(names[1]) if len(names) > 1 else 0, 1, 0]; X.XSendEvent(D, C.c_ulong(root), 0, C.c_long(0x180000), C.byref(m)); X.XFlush(D)
def windows():
    t, f, n, a, p = C.c_ulong(), C.c_int(), C.c_ulong(), C.c_ulong(), C.c_void_p(); X.XGetWindowProperty(D, C.c_ulong(root), C.c_ulong(atom('_NET_CLIENT_LIST')), 0, 100, 0, 33, C.byref(t), C.byref(f), C.byref(n), C.byref(a), C.byref(p))
    r = list((C.c_ulong * n.value).from_address(p.value)) if n.value else []; X.XFree(p) if p.value else 0; return r
def server():                                                              # what the X server holds: pieces of pictures, open files, memory in MB
    for p in filter(str.isdigit, os.listdir('/proc')):
        try:
            if open(f'/proc/{p}/comm').read().strip() in ('Xwayland', 'Xvfb'): return open(f'/proc/{p}/maps').read().count('memfd:picture'), len(os.listdir(f'/proc/{p}/fd')), int(open(f'/proc/{p}/status').read().split('VmRSS:')[1].split()[0]) >> 10
        except OSError: pass
    return -1, -1, -1
def settled(want, s=8):
    e = time.time() + s
    while server()[0] != want and time.time() < e: time.sleep(.1)
    return server()
sysv = lambda: len(open('/proc/sysvipc/shm').read().split('\n')) - 2
T = tempfile.mkdtemp(); log = lambda k: open(f'{T}/{k}').read()[-400:]; how = {}
secs = float(sys.argv[1]); progs = [[sys.argv[2], 'on'], sys.argv[3:] or [sys.argv[2], 'on']]; t0 = time.time(); before = server(); v0 = sysv(); n = dict(resized=0, full=0, destroyed=0, killed=0); run = [None, None]; bad = []; worst = 0; said = t0; first = None
print(f'before: pieces, files, MB of the X server {before}, SysV segments {v0}', flush=True)
while time.time() - t0 < secs:
    for k in (0, 1):
        if run[k] is None: run[k] = subprocess.Popen(progs[k], stdout=open(f'{T}/{k}', 'w'), stderr=subprocess.STDOUT); time.sleep(1)
        elif run[k].poll() is not None: bad.append(f'{progs[k][0]} by itself: {run[k].returncode}: ' + log(k)); run[k] = None
    for _ in range(R.randrange(5, 40)):
        for w in windows():
            a = R.randrange(4)
            if a == 0: state(w, 1, '_NET_WM_STATE_FULLSCREEN'); n['full'] += 1
            elif a == 1: state(w, 0, '_NET_WM_STATE_FULLSCREEN')
            elif a == 2: state(w, 0, '_NET_WM_STATE_MAXIMIZED_VERT', '_NET_WM_STATE_MAXIMIZED_HORZ')
            if a > 1: X.XMoveResizeWindow(D, C.c_ulong(w), R.randrange(300), R.randrange(200), R.randrange(1, 1900), R.randrange(1, 1100)); n['resized'] += 1
        X.XSync(D, 0); time.sleep(R.choice((.005, .02, .1, .3)))
    worst = max(worst, server()[0]); a = R.randrange(4)
    if a == 0: k = R.randrange(2); run[k] and run[k].send_signal(signal.SIGKILL); n['killed'] += 1; run[k] and run[k].wait(); run[k] = None         # a crash: nothing is cleaned up by the program
    elif a == 1 and run[0] and run[0].poll() is None:                       # the windows are taken away by force: our own program has to notice and end in order. vkcube loses its connection too, how it ends is its own affair
        for w in windows(): X.XKillClient(D, C.c_ulong(w))
        X.XSync(D, 0); n['destroyed'] += 1; time.sleep(3)
        if run[0].poll() != 0: bad.append(f'window gone: {run[0].poll()}: ' + log(0)); run[0].kill(); run[0].wait()
        if run[1]: c = run[1].poll(); how[c] = how.get(c, 0) + 1; run[1].kill(); run[1].wait()
        run = [None, None]
    if a in (0, 1) and R.randrange(3) == 0:                                 # everything gone: is anything left in the X server?
        for k in (0, 1):
            if run[k]: run[k].kill(); run[k].wait(); run[k] = None
        s = settled(0); first = first or s
        if s[0]: bad.append(f'left in the X server: {s}')
    if time.time() - said > 60: said = time.time(); print(f'{int(said - t0)} s: {n}, X server {server()}', flush=True)
for p in run:
    if p: p.kill(); p.wait()
s = settled(0); print(f'after: X server {s} (when everything was gone the first time: {first}), at most {worst} pieces, SysV segments {sysv()}; {n}; how {progs[1][0]} ended when its window was gone (None: not at all): {how}', flush=True)
if s[0] or sysv() != v0: bad.append('something is left')
if first and (s[1] > first[1] + 5 or s[2] > first[2] + 60): bad.append('the X server has grown')
print('\n'.join(bad[:10]) + f'\ntorment: {len(bad)} BAD' if bad else 'torment: right')
sys.exit(bool(bad))
