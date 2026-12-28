import silden

sep = "/"


def join(a, *more):
    for b in more:
        a = b if b.startswith("/") else a + b if not a or a.endswith("/") else a + "/" + b
    return a


def split(p):
    i = p.rfind("/") + 1
    head, tail = p[:i], p[i:]
    if head and head != "/":
        head = head.rstrip("/")
    return head, tail


def dirname(p):
    return split(p)[0]


def basename(p):
    return split(p)[1]


def splitext(p):
    i = p.rfind(".")
    if i <= p.rfind("/") + 1:
        return p, ""
    return p[:i], p[i:]


def exists(p):
    return silden.exists(p) != 0


def isfile(p):
    return silden.exists(p) == 1


def isdir(p):
    return silden.exists(p) == 2


def isabs(p):
    return p.startswith("/")


def getsize(p):
    t = silden.read(p)
    if t is None:
        raise OSError(2, p + ": there is no such file")
    return len(t.encode() if isinstance(t, str) else t)


def normpath(p):
    r = []
    for x in p.split("/"):
        if x == "..":
            if r:
                r.pop()
        elif x and x != ".":
            r.append(x)
    return ("/" if p.startswith("/") else "") + "/".join(r) or "."


def abspath(p):
    return normpath(join(silden.here(), p))
