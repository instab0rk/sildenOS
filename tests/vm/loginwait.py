#!/usr/bin/env python3
"""Touch already starts while a new user is being made. Needs the disk that login.py leaves."""
from vm import *
v = VM('disk'); v.skip = False; v.wait('LOGIN form 1', 80); time.sleep(8); t = v.text(); print([l for l in t.split('\n') if 'touch: ' in l or 'start: ' in l]); t = t[t.rindex('LOGIN form 1'):]; assert 'touch: touchpad' in t and 'LOGIN ok' not in t; v.quit(); print('ALL PASSED')
