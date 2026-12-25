#!/usr/bin/env python3
"""Refresh src/certs/roots.der from Mozilla's root list (pip install certifi, or give a .pem file)."""
import sys, base64, re, datetime
src = sys.argv[1] if len(sys.argv) > 1 else __import__('certifi').where()
ders = [base64.b64decode(b) for b in re.findall(r'-----BEGIN CERTIFICATE-----(.*?)-----END', open(src).read(), re.S)]
import os; os.makedirs('src/certs', exist_ok=True)
open('src/certs/roots.der', 'wb').write(b''.join(ders)); print(len(ders), 'root certificates')
