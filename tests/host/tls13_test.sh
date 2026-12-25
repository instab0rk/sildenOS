#!/usr/bin/env bash
# The TLS 1.3 client against OpenSSL's server: RSA (PSS signatures) and EC certificates, all three ciphers, every key
# exchange including one that needs a HelloRetryRequest, a TLS 1.2-only server, bad certificates and a large download.
set -e
cd "$(dirname "$0")/../.."
T=$(mktemp -d); trap 'kill $(jobs -p) 2>/dev/null; rm -rf "$T"' EXIT
gcc -std=gnu11 -O1 -w -Isrc/vendor/bearssl -o "$T/t" tests/host/tls13_test.c src/vendor/bearssl/*.c
cd "$T"
o() { openssl "$@" >/dev/null 2>&1; }
o req -x509 -newkey rsa:2048 -nodes -keyout ca.key -out ca.pem -days 30 -subj "/CN=SildenOS test CA"
o x509 -in ca.pem -outform der -out ca.der
leaf() {   # name, key options, host name
  o req -newkey "$2" -nodes -keyout $1.key -out $1.csr -subj "/CN=$3"
  printf "subjectAltName=DNS:$3\nbasicConstraints=CA:FALSE\nkeyUsage=digitalSignature\n" > $1.ext
  o x509 -req -in $1.csr -CA ca.pem -CAkey ca.key -CAcreateserial -out $1.pem -days 30 -extfile $1.ext
}
leaf rsa rsa:2048 localhost; leaf rsa3 rsa:3072 localhost; leaf other rsa:2048 example.org
o ecparam -name prime256v1 -out p256; leaf ec256 ec:p256 localhost
o ecparam -name secp384r1 -out p384; leaf ec384 ec:p384 localhost
o req -x509 -newkey rsa:2048 -nodes -keyout self.key -out self.pem -days 30 -subj "/CN=localhost" -addext subjectAltName=DNS:localhost
head -c 2500000 /dev/urandom > big; SUM=$(sha256sum big | cut -c1-64); echo hello > small
port=24400; fail=0
run() {   # description, client expectation, server options...
  local d=$1 want=$2; shift 2; port=$((port + 1))
  openssl s_server -accept $port -WWW -quiet "$@" >/dev/null 2>&1 & local pid=$!
  for i in $(seq 50); do (echo > /dev/tcp/127.0.0.1/$port) 2>/dev/null && break; sleep .1; done
  local file=small sum=""; [[ $want == big ]] && { file=big; sum=$SUM; want=ok; }
  if out=$(timeout 30 ./t $port localhost ca.der $file $want $sum); then echo "  ok    $d: $out"; else echo "  FAIL  $d: $out"; fail=1; fi
  kill $pid 2>/dev/null; wait $pid 2>/dev/null || true
}
run "RSA certificate, RSA-PSS signature" ok -cert rsa.pem -key rsa.key -tls1_3
run "RSA 3072, PSS with SHA-384" ok -cert rsa3.pem -key rsa3.key -tls1_3 -sigalgs rsa_pss_rsae_sha384
run "RSA, PSS with SHA-512" ok -cert rsa.pem -key rsa.key -tls1_3 -sigalgs rsa_pss_rsae_sha512
run "ECDSA P-256 certificate" ok -cert ec256.pem -key ec256.key -tls1_3
run "ECDSA P-384 certificate" ok -cert ec384.pem -key ec384.key -tls1_3
run "AES-256-GCM (SHA-384 key schedule)" ok -cert rsa.pem -key rsa.key -tls1_3 -ciphersuites TLS_AES_256_GCM_SHA384
run "ChaCha20-Poly1305" ok -cert ec256.pem -key ec256.key -tls1_3 -ciphersuites TLS_CHACHA20_POLY1305_SHA256
run "AES-128-GCM" ok -cert ec256.pem -key ec256.key -tls1_3 -ciphersuites TLS_AES_128_GCM_SHA256
run "key exchange P-256" ok -cert rsa.pem -key rsa.key -tls1_3 -groups P-256
run "key exchange P-384: needs a HelloRetryRequest" ok -cert rsa.pem -key rsa.key -tls1_3 -groups P-384
run "HelloRetryRequest with AES-256 and ChaCha" ok -cert ec384.pem -key ec384.key -tls1_3 -groups P-384 -ciphersuites TLS_AES_256_GCM_SHA384
run "server asks for a client certificate" ok -cert rsa.pem -key rsa.key -tls1_3 -verify 1
run "2.5 MB download over many records" big -cert ec256.pem -key ec256.key -tls1_3
run "TLS 1.2-only server: tells the caller to fall back" old -cert rsa.pem -key rsa.key -tls1_2
run "no common key exchange (X448 only)" old -cert rsa.pem -key rsa.key -tls1_3 -groups X448
run "certificate for another site" "fail:another site" -cert other.pem -key other.key -tls1_3
run "self-signed certificate" "fail:not from a trusted issuer" -cert self.pem -key self.key -tls1_3
# a second, unrelated TLS implementation, if installed (Arch: gnutls)
gnu() {   # description, priority, cert, key
  local d=$1; port=$((port + 1))
  gnutls-serv --http --port $port --x509certfile $3 --x509keyfile $4 --priority "$2" >/dev/null 2>&1 & local pid=$!
  for i in $(seq 50); do (echo > /dev/tcp/127.0.0.1/$port) 2>/dev/null && break; sleep .1; done
  if out=$(timeout 30 ./t $port localhost ca.der x ok); then echo "  ok    GnuTLS, $d: $out"; else echo "  FAIL  GnuTLS, $d: $out"; fail=1; fi
  kill $pid 2>/dev/null; wait $pid 2>/dev/null || true
}
if command -v gnutls-serv >/dev/null; then
  T13="NORMAL:-VERS-ALL:+VERS-TLS1.3"
  gnu "RSA-PSS" "$T13" rsa.pem rsa.key
  gnu "ECDSA P-256, ChaCha20" "$T13:-CIPHER-ALL:+CHACHA20-POLY1305" ec256.pem ec256.key
  gnu "ECDSA P-384, AES-256" "$T13:-CIPHER-ALL:+AES-256-GCM" ec384.pem ec384.key
  gnu "P-384 key exchange (HelloRetryRequest)" "$T13:-GROUP-ALL:+GROUP-SECP384R1" rsa.pem rsa.key
else echo "  --    gnutls-serv not installed: skipped the second implementation"; fi
[[ $fail == 0 ]] && echo "ALL PASSED" || { echo "SOME FAILED"; exit 1; }
