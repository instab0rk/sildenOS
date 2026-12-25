#!/usr/bin/env python3
"""Network test: DHCP, DNS, HTTP, HTTPS and the browser, over a network card and over USB (RNDIS).
Runs its own web and name servers. Needs root for port 53 and openssl for test certificates."""
import http.server, ssl, threading, struct, hashlib, re, sys, gzip, zlib
from vm import *
def ok(s): print('  ok  ', s, flush=True)
W = B/'www'; W.mkdir(exist_ok=True)
def sh(c): subprocess.run(c, shell=True, check=True, cwd=W, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
if not (W/'ca.der').exists():
    sh('openssl req -x509 -newkey rsa:2048 -nodes -keyout ca.key -out ca.pem -days 3650 -subj "/CN=Silden Test CA" -addext basicConstraints=critical,CA:TRUE; openssl x509 -in ca.pem -outform der -out ca.der')
    for n, alg in (('good.test','-newkey rsa:2048'), ('ec.test','-newkey ec -pkeyopt ec_paramgen_curve:prime256v1')):
        sh(f'openssl req {alg} -nodes -keyout {n}.key -out {n}.csr -subj "/CN={n}"; printf "subjectAltName=DNS:{n}" > ext; openssl x509 -req -in {n}.csr -CA ca.pem -CAkey ca.key -CAcreateserial -days 365 -extfile ext -out {n}.pem')
    sh('openssl req -x509 -newkey rsa:2048 -nodes -keyout self.key -out self.pem -days 365 -subj "/CN=self.test" -addext subjectAltName=DNS:self.test')
if not (W/'r.jina.ai.pem').exists():   # a stand-in for the reader service, trusted through the test CA
    n = 'r.jina.ai'; sh(f'openssl req -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes -keyout {n}.key -out {n}.csr -subj "/CN={n}"; printf "subjectAltName=DNS:{n}" > ext; openssl x509 -req -in {n}.csr -CA ca.pem -CAkey ca.key -CAcreateserial -days 365 -extfile ext -out {n}.pem')
BIG = bytes((i*7+(i>>8)*13) & 255 for i in range(3_000_000))
PAGE = '''<html><head><title>Test &amp; page</title><script>var x="<p>no</p>";</script></head><body><h1>Velkommen æøå</h1><p>Some <b>bold</b> text with a <a href="/two.html">second page</a> and &copy; 2026.</p>
<ul><li>one</li><li>two with <a href="http://plain.test:8080/redir">redirect</a></li></ul><ol><li>first</li><li>second</li></ol><table><tr><th>Name</th><th>Value</th></tr><tr><td>alpha</td><td>1</td></tr></table>
<form action="/search"><input name="q" value=""><input type="hidden" name="h" value="a b"><input type="submit" value="Search"></form><pre>int main() {
    return 0;
}</pre></body></html>'''
JSPAGE = b'<html><head><title>App</title><script src="/app.js"></script></head><body><div id="root"></div><script>render()</script></body></html>'
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'; seen = []; tls = []; hdrs = []
    def log_message(s, *a): pass
    def send(s, code, body, typ='text/html; charset=utf-8', **h):
        s.send_response(code); s.send_header('Content-Type', typ); [s.send_header(k.replace('_','-'), v) for k, v in h.items()]
        s.send_header('Content-Length', str(len(body))); s.end_headers(); s.wfile.write(body)
    def do_GET(s):
        H.seen.append(s.path); p = s.path; H.hdrs.append(dict(s.headers))
        if hasattr(s.connection, 'version'): H.tls.append((s.server.server_address[1], s.connection.version()))
        if s.server.server_address[1] == 443:            # the pretend reader service: the page "as a browser sees it"
            if s.headers.get('X-Return-Format') != 'html': return s.send(400, b'wrong headers')
            return s.send(200, f'<title>Read</title><h1>READER-OK</h1><p>{p[1:]} after JavaScript</p><p><a href="/two.html">relative link</a>'.encode(), 'text/plain; charset=utf-8')
        if p == '/': s.send(200, PAGE.encode())
        elif p == '/two.html': s.send(200, b'<title>Two</title><h1>Page two</h1><p>PAGE-TWO-REACHED')
        elif p == '/redir': s.send(302, b'', Location='/two.html')
        elif p == '/gz':
            if 'gzip' not in s.headers.get('Accept-Encoding', ''): return s.send(406, b'no gzip')
            s.send(200, gzip.compress(b'<title>Packed</title><p>GZIP-OK ' + b'filler ' * 2000), Content_Encoding='gzip')
        elif p == '/deflate': s.send(200, zlib.compress(b'DEFLATE-OK ' * 1000), 'text/plain', Content_Encoding='deflate')
        elif p == '/setc':
            s.send_response(302); s.send_header('Location', '/showc'); s.send_header('Set-Cookie', 'sid=abc123; Path=/; HttpOnly')
            s.send_header('Set-Cookie', 'keep=yes; Max-Age=86400; Path=/'); s.send_header('Set-Cookie', 'other=no; Domain=elsewhere.test'); s.send_header('Content-Length', '0'); s.end_headers()
        elif p == '/showc': s.send(200, f'COOKIES: [{s.headers.get("Cookie", "")}]'.encode(), 'text/plain')
        elif p == '/meta': s.send(200, b'<html><head><meta http-equiv="refresh" content="0; URL=\'/two.html\'"></head><body>moving</body></html>')
        elif p == '/js': s.send(200, JSPAGE)
        elif p == '/big.bin': s.send(200, BIG, 'application/octet-stream')
        elif p == '/ca.der': s.send(200, (W/'ca.der').read_bytes(), 'application/octet-stream')
        elif p.startswith('/search'): s.send(200, f'<title>Result</title><p>GOT {p}'.encode())
        elif p == '/chunk':
            s.send_response(200); s.send_header('Content-Type','text/plain'); s.send_header('Transfer-Encoding','chunked'); s.end_headers()
            for c in (b'chunk one,', b'chunk two\n' * 500, b'the end'): s.wfile.write(b'%x\r\n%s\r\n' % (len(c), c))
            s.wfile.write(b'0\r\n\r\n')
        else: s.send(404, b'<p>nothing here')
def serve(port, cert=None, old=False):
    sv = http.server.ThreadingHTTPServer(('0.0.0.0', port), H)
    if cert:
        c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); c.load_cert_chain(W/f'{cert}.pem', W/f'{cert}.key')
        if old: c.options |= ssl.OP_NO_TLSv1_3                     # a site that only speaks TLS 1.2
        sv.socket = c.wrap_socket(sv.socket, server_side=True, do_handshake_on_connect=False)
    threading.Thread(target=sv.serve_forever, daemon=True).start()
def dns():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(('0.0.0.0', 53))
    while True:
        q, a = s.recvfrom(1500); i = 12; n = []
        while q[i]: n.append(q[i+1:i+1+q[i]].decode()); i += q[i]+1
        if (n[-1] == 'test' and n[0] != 'missing') or n == ['r', 'jina', 'ai']: s.sendto(q[:2]+b'\x81\x80\0\1\0\2\0\0\0\0'+q[12:i+5]+b'\xc0\x0c\0\5\0\1\0\0\0\x3c\0\6\3www\xc0\x0c'+b'\xc0\x0c\0\1\0\1\0\0\0\x3c\0\4'+bytes([10,0,2,2]), a)
        else: s.sendto(q[:2]+b'\x81\x83\0\1\0\0\0\0\0\0'+q[12:i+5], a)
if __name__ == '__main__':
    serve(8080); serve(8443, 'good.test'); serve(8444, 'ec.test'); serve(8445, 'self'); serve(8446, 'good.test', old=True); serve(443, 'r.jina.ai'); threading.Thread(target=dns, daemon=True).start()
    for net in sys.argv[1:] or ('card', 'usb'):
        subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
        v = VM('usb', '--full', '--net', net); v.wait('READY', 120); v.wait('$ '); v.wait('NET online', 20); print(net + ':', re.findall('NET adapter.*', v.text())[0]); ok('address from DHCP')
        v.run('keymap us', '$ '); v.run('net', 'gateway'); v.wait('$ '); v.run('ping 10.0.2.2', 'of 4 answered', 20); assert '4 of 4' in v.text(); v.wait('$ '); ok('ping')
        H.seen.clear(); v.run('get http://10.0.2.2:8080/two.html', 'the firewall blocks port 8080'); v.wait('$ '); assert not H.seen, H.seen; v.run('firewall allow tcp 8000-9000', 'is open now'); v.wait('$ '); ok('a port that is not on the list stays closed until it is opened')
        v.run('net dns 10.0.2.2', '$ '); v.run('dns plain.test', '10.0.2.2'); v.wait('$ '); v.run('dns missing.test', 'no site called'); v.wait('$ '); ok('name lookup')
        v.run('get http://plain.test:8080/chunk /home/c.txt', '5017 bytes'); v.wait('$ '); ok('http, chunked answer')
        t = time.time(); v.run('get http://plain.test:8080/big.bin', '3000000 bytes', 120); dt = time.time()-t; v.wait('$ '); ok(f'3 MB download, {3000/dt:.0f} KB/s in the emulator')
        v.run('get https://good.test:8443/two.html', 'not from a trusted issuer', 40); v.wait('$ '); ok('https refuses an unknown certificate issuer')
        v.run('get http://plain.test:8080/gz /home/gz.html', 'bytes'); v.wait('$ '); v.run('cat /home/gz.html', 'GZIP-OK'); v.wait('$ ')
        v.run('get http://plain.test:8080/deflate /home/d.txt', '11000 bytes'); v.wait('$ '); ok('compressed pages: gzip and deflate')
        v.run('get http://plain.test:8080/setc /home/c.txt', 'bytes'); v.wait('$ '); v.run('cat /home/c.txt', 'COOKIES: [sid=abc123; keep=yes]'); v.wait('$ ')
        v.run('cookies', 'cookies from'); v.wait('$ '); assert 'elsewhere' not in v.text()[-600:]; ok('cookies: set while redirecting, sent back; one for another site refused')
        v.run('get http://plain.test:8080/ca.der /src/certs/roots.der', 'bytes'); v.wait('$ '); v.run('poweroff'); v.p.wait(30)
        v = VM('usb', '--full', '--net', net); v.wait('READY', 120); v.wait('NET online', 30); time.sleep(1); v.run('net dns 10.0.2.2', '$ ')
        v.run('get http://plain.test:8080/showc /home/c2.txt', 'bytes'); v.wait('$ '); v.run('cat /home/c2.txt', 'COOKIES: [keep=yes]'); v.wait('$ '); ok('after a restart: the lasting cookie is kept, the session one is gone')
        t = time.time(); v.run('get https://good.test:8443/big.bin /home/b2.bin', '3000000 bytes', 240); ok(f'https (TLS 1.3) with RSA certificate, 3 MB in {time.time()-t:.1f} s'); v.wait('$ ')
        v.run('get https://ec.test:8444/two.html', 'bytes', 40); v.wait('$ '); ok('https with EC certificate')
        v.run('get https://self.test:8445/', 'not safe', 40); v.wait('$ '); v.run('get https://ec.test:8443/', 'belongs to another site', 40); v.wait('$ '); ok('self-signed and wrong-name certificates are refused')
        assert (8443, 'TLSv1.3') in H.tls and (8444, 'TLSv1.3') in H.tls, H.tls; ok('TLS 1.3 with RSA and EC certificates')
        H.tls.clear(); v.run('get https://good.test:8446/two.html /home/old.html', 'bytes', 40); v.wait('$ '); assert (8446, 'TLSv1.2') in H.tls, H.tls
        assert 'speaks TLS 1.2' in v.text(); ok('a site that only speaks TLS 1.2: falls back by itself')
        v.run('web http://plain.test:8080/'); time.sleep(3); v.shot(f'n_{net}_page'); v.key('tab'); v.key('ret'); time.sleep(2); assert H.seen[-1] == '/two.html', H.seen; v.key('backspace'); time.sleep(2); ok('browser: follow a link, go back')
        for _ in range(3): v.key('tab')
        v.type('hei verden'); v.key('ret'); time.sleep(2); v.shot(f'n_{net}_form'); assert H.seen[-1] == '/search?q=hei+verden&h=a+b', H.seen[-1]; ok('browser: form')
        v.key('g'); v.type('https://good.test:8443/redir\n'); time.sleep(4); assert H.seen[-1] == '/two.html'; v.shot(f'n_{net}_https'); ok('browser: https address and redirect')
        v.key('g'); v.type('http://plain.test:8080/meta\n'); time.sleep(4); assert H.seen[-2:] == ['/meta', '/two.html'], H.seen[-3:]; ok('browser: <meta http-equiv="refresh"> is followed')
        v.key('g'); v.type('http://plain.test:8080/js\n'); time.sleep(3); v.shot(f'n_{net}_js'); v.key('v'); time.sleep(4); v.shot(f'n_{net}_reader')
        assert H.seen[-1] == '/http://plain.test:8080/js' and H.hdrs[-1].get('X-Return-Format') == 'html', (H.seen[-2:], H.hdrs[-1]); ok('browser: a JavaScript page read through the reader service (V)')
        v.key('tab'); v.key('ret'); time.sleep(4); assert H.seen[-1] == '/http://plain.test:8080/two.html', H.seen[-2:]; ok('reader: links lead to the right site, and stay in reader mode')
        v.key('v'); time.sleep(3); assert H.seen[-1] == '/two.html'; v.key('h'); time.sleep(1); v.shot(f'n_{net}_start'); ok('reader off again (V)'); v.quit()
        d = subprocess.run(['mcopy','-n','-i',f'{B}/usb.img@@{OFF}','::/home/downloads/big.bin','-'], capture_output=True).stdout if (OFF := __import__('os').popen(f"sgdisk -i 2 {B}/usb.img | awk '/First sector/{{print $3*512}}'").read().strip()) else b''
        assert hashlib.sha256(d).digest() == hashlib.sha256(BIG).digest(), len(d); ok('downloaded file is identical')
    print('ALL PASSED')
