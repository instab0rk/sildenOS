def copy(x):
    if isinstance(x, (list, dict, set)):
        return x.copy()
    if hasattr(x, "__dict__") and not isinstance(x, type):
        r = object.__new__(type(x))
        for k, v in x.__dict__.items():
            setattr(r, k, v)
        return r
    return x


def deepcopy(x, seen=None):
    seen = {} if seen is None else seen
    if id(x) in seen:
        return seen[id(x)]
    if isinstance(x, list):
        r = seen[id(x)] = []
        for v in x:
            r.append(deepcopy(v, seen))
        return r
    if isinstance(x, dict):
        r = seen[id(x)] = {}
        for k, v in x.items():
            r[deepcopy(k, seen)] = deepcopy(v, seen)
        return r
    if isinstance(x, tuple):
        return tuple(deepcopy(v, seen) for v in x)
    if isinstance(x, set):
        return set(x)
    if hasattr(x, "__dict__") and not isinstance(x, type):
        r = seen[id(x)] = object.__new__(type(x))
        for k, v in x.__dict__.items():
            setattr(r, k, deepcopy(v, seen))
        return r
    return x
