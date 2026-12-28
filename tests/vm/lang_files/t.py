import sys, os, json, re, math, time, random, string
import functools, itertools, copy, statistics, datetime, heapq, binascii, hashlib, struct, collections
from os import path
import silden
import helper
n = 0
def ok(name, got, want=True):
    global n
    n += 1
    if got != want:
        print("BAD", name, repr(got), "wanted", repr(want))
ok("argv", sys.argv[1:], ["one", "two words"])
ok("module", helper.twice(21), 42)
ok("big", 2 ** 200, 1606938044258990275541962092341162602522202993782792835301376)
ok("floats", [repr(x) for x in (0.1, 1e100, 1 / 3, 1.5e-7, 100.0)], ["0.1", "1e+100", "0.3333333333333333", "1.5e-07", "100.0"])
ok("format", f"{3.14159:.2f} {42:05d} {'x':>4} {255:#x} {1234567:,}", "3.14 00042    x 0xff 1,234,567")
ok("percent", "%5.1f|%-5s|%03d|%e" % (2.35, "ab", 7, 12345.678), "  2.4|ab   |007|1.234568e+04")
ok("math", [round(math.sin(1), 12), math.sqrt(2), math.floor(-1.5), math.factorial(20)], [0.841470984808, 1.4142135623730951, -2, 2432902008176640000])
ok("json", json.loads(json.dumps({"a": [1, 2.5, None, True, "ø"]})), {"a": [1, 2.5, None, True, "ø"]})
ok("re", re.sub(r"(\w+)@(\w+)", r"\2 at \1", "me@home"), "home at me")
ok("set", sorted({3, 1, 2} | {5}), [1, 2, 3, 5])
ok("text", "sildenOS æøå".upper()[:8] + str(len("æøå")), "SILDENOS3")
class A:
    def __init__(self, v): self.v = v
    def __add__(self, o): return A(self.v + o.v)
    def __repr__(self): return f"A({self.v})"
    @property
    def double(self): return self.v * 2
    @staticmethod
    def s(): return "s"
class B(A):
    def __init__(self, v): super().__init__(v + 1)
ok("class", [repr(A(1) + B(2)), B(3).double, A.s(), isinstance(B(1), A)], ["A(4)", 8, "s", True])
def gen():
    try:
        x = yield 1
        yield x * 2
    finally:
        log.append("closed")
log = []
g = gen(); a = next(g); b = g.send(21); g.close()
ok("generator", [a, b, log], [1, 42, ["closed"]])
try:
    {}["x"]
except KeyError as e:
    ok("except", e.args[0], "x")
else:
    ok("except", False)
ok("tools", [list(itertools.permutations("ab")), list(itertools.product([1, 2], repeat=2))[-1], functools.reduce(lambda a, b: a * b, range(1, 6)), list(itertools.accumulate([1, 2, 3]))], [[("a", "b"), ("b", "a")], (2, 2), 120, [1, 3, 6]])
@functools.lru_cache(maxsize=None)
def fib(n): return n if n < 2 else fib(n - 1) + fib(n - 2)
ok("fib", fib(80), 23416728348467685)
ok("copy", copy.deepcopy({"a": [1, {"b": 2}]}), {"a": [1, {"b": 2}]})
ok("statistics", [statistics.mean([1, 2, 3, 4]), statistics.median([3, 1, 2])], [2.5, 2])
d = datetime.datetime(2024, 2, 28, 23, 0) + datetime.timedelta(days=1, hours=2)
ok("dates", [str(d), d.strftime("%A %d %B"), (datetime.date(2026, 1, 1) - datetime.date(2025, 1, 1)).days], ["2024-03-01 01:00:00", "Friday 01 March", 365])
ok("sha", binascii.hexlify(hashlib.sha256(b"abc").digest())[:16], b"ba7816bf8f01cfea")
ok("struct", struct.unpack("<IH", struct.pack("<IH", 70000, 7)), (70000, 7))
ok("random", all(1 <= random.randint(1, 6) <= 6 for i in range(100)))
f = "/home/lang/new/deep.txt"
os.makedirs(path.dirname(f), exist_ok=True)
with open(f, "w") as o:
    o.write("line 1\n"); o.write("line 2 æ\n")
with open(f, "a") as o: o.write("line 3")
with open(f) as i: ok("files", [l.strip() for l in i], ["line 1", "line 2 æ", "line 3"])
with open(f, "rb") as i: ok("bytes", i.read(6), b"line 1")
ok("os", [os.listdir("/home/lang/new"), path.exists(f), path.splitext(f)[1]], [["deep.txt"], True, ".txt"])
with open(f, "w") as o: print("a", 1, file=o); json.dump({"x": [1, "æ"]}, o)
with open(f) as i: ok("print to it", [i.readline(), json.load(i)] if False else i.read(), 'a 1\n{"x": [1, "æ"]}')
with open(f, "w") as o: json.dump([1, "æ"], o)
with open(f) as i: ok("json", json.load(i), [1, "æ"])
print("to", "stderr", file=sys.stderr, flush=True); sys.stdout.write("written\n")
os.remove(f)
ok("removed", path.exists(f), False)
try:
    open("/home/none")
except OSError as e:
    ok("no file", e.args[0], 2)
x = silden.text(0, 0, "abc", color="accent")
ok("silden", [x, silden.exists("/home"), type(silden.size()), silden.output("echo hi").strip()], [3, 2, tuple, "hi"])
t = time.time(); time.sleep(0.05); ok("sleep", time.time() - t >= 0.049)
l = [0] * 1000
for r in range(60): l = [str(i) + "x" * 50 for i in range(20000)]
ok("memory", len(l), 20000)
print("python did", n)
sys.exit(3)
