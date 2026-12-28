def partial(f, *a, **k):
    def g(*b, **l):
        m = dict(k)
        m.update(l)
        return f(*(a + b), **m)
    return g


def reduce(f, seq, *start):
    it = iter(seq)
    r = start[0] if start else next(it)
    for x in it:
        r = f(r, x)
    return r


def wraps(f, *a, **k):
    return lambda g: g


def cache(f):
    seen = {}

    def g(*a, **k):
        key = (a, tuple(sorted(k.items()))) if k else a
        if key not in seen:
            seen[key] = f(*a, **k)
        return seen[key]
    return g


def lru_cache(maxsize=128, typed=False):
    return cache(maxsize) if callable(maxsize) else cache


def cmp_to_key(cmp):
    class K:
        def __init__(self, v):
            self.v = v

        def __lt__(self, o):
            return cmp(self.v, o.v) < 0

        def __gt__(self, o):
            return cmp(self.v, o.v) > 0

        def __eq__(self, o):
            return cmp(self.v, o.v) == 0
    return K
