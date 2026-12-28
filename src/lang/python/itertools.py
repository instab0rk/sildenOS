def count(start=0, step=1):
    while True:
        yield start
        start += step


def cycle(p):
    l = list(p)
    while l:
        yield from l


def repeat(x, n=None):
    if n is None:
        while True:
            yield x
    for i in range(n):
        yield x


def chain(*ps):
    for p in ps:
        yield from p


def islice(p, start, stop=(), step=1):
    if stop == ():
        start, stop = 0, start
    i, want = 0, start or 0
    if stop is not None and want >= stop:
        return
    for x in p:
        if i == want:
            yield x
            want += step or 1
            if stop is not None and want >= stop:
                return
        i += 1


def takewhile(f, p):
    for x in p:
        if not f(x):
            return
        yield x


def dropwhile(f, p):
    it = iter(p)
    for x in it:
        if not f(x):
            yield x
            break
    yield from it


def filterfalse(f, p):
    for x in p:
        if not (f or bool)(x):
            yield x


def compress(p, s):
    for x, y in zip(p, s):
        if y:
            yield x


def starmap(f, p):
    for a in p:
        yield f(*a)


def accumulate(p, f=lambda a, b: a + b):
    it = iter(p)
    try:
        r = next(it)
    except StopIteration:
        return
    yield r
    for x in it:
        r = f(r, x)
        yield r


def pairwise(p):
    it = iter(p)
    try:
        a = next(it)
    except StopIteration:
        return
    for b in it:
        yield a, b
        a = b


def groupby(p, key=lambda x: x):
    k, l = None, []
    for x in p:
        n = key(x)
        if l and n != k:
            yield k, iter(l)
            l = []
        k = n
        l.append(x)
    if l:
        yield k, iter(l)


def zip_longest(*ps, fillvalue=None):
    its = [iter(p) for p in ps]
    left = len(its)
    while its:
        row = []
        for i in range(len(its)):
            x = fillvalue
            if its[i] is not None:
                try:
                    x = next(its[i])
                except StopIteration:
                    its[i] = None
                    left -= 1
            row.append(x)
        if not left:
            return
        yield tuple(row)


def product(*ps, repeat=1):
    ps = [tuple(p) for p in ps] * repeat

    def go(i):
        if i == len(ps):
            yield ()
            return
        for x in ps[i]:
            for r in go(i + 1):
                yield (x,) + r
    return go(0)


def permutations(p, r=None):
    p = tuple(p)
    r = len(p) if r is None else r
    if r == 0:
        yield ()
        return
    for i in range(len(p)):
        for q in permutations(p[:i] + p[i + 1:], r - 1):
            yield (p[i],) + q


def combinations(p, r):
    p = tuple(p)
    if r == 0:
        yield ()
        return
    for i in range(len(p) - r + 1):
        for q in combinations(p[i + 1:], r - 1):
            yield (p[i],) + q


def combinations_with_replacement(p, r):
    p = tuple(p)
    if r == 0:
        yield ()
        return
    for i in range(len(p)):
        for q in combinations_with_replacement(p[i:], r - 1):
            yield (p[i],) + q
