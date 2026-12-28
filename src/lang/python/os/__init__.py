import silden
from os import path

sep = "/"
linesep = "\n"
name = "sildenos"
environ = {"HOME": "/home", "PATH": "/home/programs/built-in"}


def _there(p):
    if not silden.exists(p):
        raise OSError(2, p + ": there is no such file")


def getcwd():
    return silden.here()


def chdir(p):
    _there(p)
    silden.here(p)


def listdir(p="."):
    l = silden.files(p)
    if l is None:
        raise OSError(2, p + ": there is no such folder")
    return [x[:-1] if x.endswith("/") else x for x in l]


def mkdir(p, mode=0):
    if silden.exists(p):
        raise OSError(17, p + ": is there already")
    if not silden.folder(p):
        raise OSError(5, p + ": cannot be made")


def makedirs(p, mode=0, exist_ok=False):
    if silden.exists(p):
        if exist_ok:
            return
        raise OSError(17, p + ": is there already")
    up = path.dirname(p)
    if up and up != "/" and not silden.exists(up):
        makedirs(up)
    mkdir(p)


def remove(p):
    _there(p)
    if not silden.remove(p):
        raise OSError(5, p + ": cannot be removed")


unlink = remove


def rmdir(p):
    if listdir(p):
        raise OSError(39, p + ": is not empty")
    remove(p)


def rename(a, b):
    _there(a)
    if not (silden.copy(a, b) and silden.remove(a)):
        raise OSError(5, a + ": cannot be renamed")


replace = rename


def walk(top):
    folders, files = [], []
    for x in silden.files(top) or []:
        (folders if x.endswith("/") else files).append(x.rstrip("/"))
    yield top, folders, files
    for f in folders:
        yield from walk(path.join(top, f))


def system(command):
    return silden.run(command)


def getenv(k, d=None):
    return environ.get(k, d)


def urandom(n):
    import random
    return bytes(random.getrandbits(8) for i in range(n))
