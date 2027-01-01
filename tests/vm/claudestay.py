#!/usr/bin/env python3
"""The connection that stays (src/kernel/claude.c) and programs that move about in the terminal (vt.h), with a stand-in for Claude Code that asks, connects, drops and ends like the real one. Needs linux/system.img.    tests/vm/claudestay.py [again]"""
import os
from ffdisk import *
FAKE = r'''#!/bin/bash
H=/home/.claude-code
block() { printf 'Connected \302\267 projects\n\n    Capacity: %s/32 \302\267 New sessions will be created in the current directory\n\nContinue coding in the Claude mobile app or https://claude.ai/code?environment=env_standin\n' $1; }
case "$1 $2" in
"auth status") [ -e $H/signed ]; exit;;
"auth login") printf 'Paste code here: '; read x; echo $x > $H/signed; echo 'Login successful.'; exit 0;;
remote-control*)
  [ -e $H/asked ] || { read -p 'Enable Remote Control? (y/n) ' a; [ "$a" = y ] || exit 1; echo > $H/asked; for i in 1 2 3 4; do echo "line $i before"; done
    block 0; for i in 1 2 3 4 5 6 7 8; do sleep .3; [ $i = 2 ] && echo "$COLUMNS" > /dev/null; printf '\033[5A\033[J'; [ $i = 8 ] || block 0 | sed 's/Connected/Connecting/; s/Capacity/Room/; s/Continue/To continue/'; done; }
  echo "$@" >> $H/starts; block 1; while :; do sleep .5
    if [ -e $H/drop ]; then rm $H/drop; printf '\033[5A\033[J'; echo 'Reconnecting · retrying in 5s'; sleep 4; printf '\033[1A\033[J'; block 2; fi
    if [ -e $H/die ]; then rm $H/die; echo 'Error: the stand-in fell over'; exit 1; fi
    if [ -e $H/forget ]; then rm $H/forget $H/signed; echo 'Error: the sign-in is not valid any more'; exit 1; fi; done;;
esac
printf '\033[?1049h\033[2J\033[H\033[?25l'; stty raw -echo; s=$(stty size); R=${s% *}; C=${s#* }
printf '\033[38;2;215;119;87m'; for ((y = 1; y <= R; y++)); do printf '\033[%d;1H|\033[%d;%dH|' $y $y $C; done; printf '\033[1;1H+%*s+\033[%d;1H+%*s+' $((C-2)) '' $R $((C-2)) ''; printf '\033[0m\033[3;5Ha full screen in %dx%d, \033[7mreversed\033[27m' $C $R
printf '\033[%d;%dr' 6 9; for i in 1 2 3 4 5 6 7; do printf '\033[9;5Hrow %d\r\n' $i; done; printf '\033[r\033[12;5Hkeys:'; k=; while :; do IFS= read -rsn1 c; [ "$c" = q ] && break; k="$k $(printf %s "$c" | od -An -tx1 | tr -d ' \n')"; printf '\033[12;5H\033[Kkeys:%s' "$k"; done; stty sane; printf '\033[?25h\033[?1049l'; echo "pressed$k" > $H/keys
'''
if 'again' not in sys.argv: prepare('none')
for d in ('/home/.claude-code',): subprocess.run(['mmd', '-D', 's', '-i', disk(), '::' + d], capture_output=True)
[subprocess.run(['mdel', '-i', disk(), '::' + f], capture_output=True) for f in ('/home/.claude-code/' + x for x in ('signed', 'asked', 'starts', 'drop', 'die', 'forget'))]; subprocess.run(['mdel', '-i', disk(), '::/system/claude.cfg'], capture_output=True)
put('/home/.claude-code/claude', FAKE.encode())
def boot(): v = VM('disk', '--mem', '4000', '--kbd', 'ps2'); v.wait('READY', 300); time.sleep(2); return v
def since(n): return clean(v.text()[n:])
def until(f, t, what):
    e = time.time() + t
    while time.time() < e:
        if f(): return
        time.sleep(.4)
    v.shot('timeout'); print(since(0)[-2500:]); raise SystemExit('TIMEOUT: ' + what)
def status(): v.mark = len(v.text()); v.type('claude status\n'); time.sleep(1.2); return since(v.mark)
def reaches(w, t=60): until(lambda: w in status(), t, w)
v = boot(); v.run('keymap us', '$ '); assert 'Not connected' in status(); n = len(v.text()); v.run('clear', '$ '); v.type('claude connect\n'); until(lambda: 'Paste code' in since(n), 90, 'the sign-in'); v.type('abc\n'); until(lambda: 'Enable Remote' in since(n), 60, 'its question'); v.type('y\n')
until(lambda: 'claude: Connected' in since(n), 60, 'connected'); time.sleep(3); v.shot('cs_connected'); ok('signed in, its question answered in the terminal, connected')
m = len(v.text()); v.run('echo the terminal is free', '$ '); assert since(m).count('the terminal is free') == 2, since(m); s = status(); assert 'Connected for' in s and 'env_standin' in s, s; ok('the terminal is free again, it goes on in the background')
v.type('lx touch /home/.claude-code/drop\n'); reaches('Trying again', 30); reaches('Connected for', 40); ok('a connection that drops is seen, and seen again when it is back')
v.type('lx touch /home/.claude-code/die\n'); reaches('fell over', 30); reaches('Connected for', 60); ok('it ended, and came back')
n = len(v.text()); v.type('claude window\n'); time.sleep(2); v.shot('cs_window'); v.key('esc'); time.sleep(1)
v.type('clear\n'); time.sleep(1); v.type('echo before\n'); time.sleep(1); n = len(v.text()); v.type('claude\n'); time.sleep(6); v.key('up'); v.key('shift', 'tab'); v.type('a'); time.sleep(2); v.shot('cs_full'); v.type('q'); until(lambda: 'bash ended with' in since(n), 20, 'its end'); v.type('lx cat /home/.claude-code/keys\n'); until(lambda: 'pressed' in since(n), 20, 'the keys'); time.sleep(1); v.shot('cs_back'); t = since(n); assert 'pressed 1b 5b 41 1b 5b 5a 61' in t, t; ok('a program with a screen of its own, and the keys it gets')
n = len(v.text()); v.type('reboot\n'); time.sleep(8); until(lambda: 'WELCOME' in v.text() or v.text().count('LOGIN form') >= 1, 300, 'the page for a name and a password'); time.sleep(8); assert 'claude: ' not in clean(v.text()[n + 8:]), 'before anybody signed in'; n = len(v.text()); v.type('tester\tsecret 12\tsecret 12\n'); until(lambda: 'claude: Connected' in since(n), 120, 'connected after the start'); time.sleep(2); v.shot('cs_boot'); ok('after the next start it connects by itself')
v.type('lx touch /home/.claude-code/forget\n'); reaches('Signed out', 30); time.sleep(1); v.shot('cs_out'); ok('signed out is said, and it does not try for ever')
v.type('claude connect\n'); time.sleep(5); v.type('abc\n'); reaches('Connected for', 40); v.run('claude disconnect', 'any more'); assert 'Not connected' in status(); n = len(v.text()); v.type('reboot\n'); time.sleep(8); until(lambda: 'LOGIN locked' in v.text()[n:] or 'LOGIN form 0' in v.text()[n:], 300, 'the login page'); time.sleep(2); v.type('secret 12\n'); until(lambda: 'READY' in v.text()[n:], 100, 'the third start'); time.sleep(12); assert 'Not connected' in status(), status(); ok('disconnect ends it, for the next start too')
assert 'CRASH' not in v.text(); v.quit(); t = subprocess.run(['mtype', '-i', disk(), '::/home/.claude-code/starts'], capture_output=True, text=True).stdout; print(t); print('ALL PASSED')
