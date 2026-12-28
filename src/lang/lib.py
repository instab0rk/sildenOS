# What Python programs in sildenOS have besides MicroPython itself: open, input and help. The functions of the system are in the module "silden".
import builtins
import io
import silden


class File(io.IOBase):
    # the whole file is read when it is opened, and written when it is closed
    def __init__(self, path, mode="r", encoding=None, newline=None, errors=None, buffering=-1):
        self.name = path
        self.mode = mode
        self.closed = False
        self._bin = "b" in mode
        self._out = "w" in mode or "a" in mode or "x" in mode or "+" in mode
        self._app = "a" in mode
        self._empty = b"" if self._bin else ""
        self._parts = []
        self._pos = 0
        self._text = self._empty
        if "w" not in mode:
            there = silden.exists(path)
            if "x" in mode:
                if there:
                    raise OSError(17, path + ": is there already")
            elif there == 1:
                t = silden.read(path)
                if self._bin and isinstance(t, str):
                    t = t.encode()
                elif not self._bin and not isinstance(t, str):
                    raise UnicodeError(path + " is not text: open it with \"rb\"")
                self._text = t
                if self._app:
                    self._pos = len(t)
            elif not self._app:
                raise OSError(2, path + ": there is no such file")

    def _join(self):
        if self.closed:
            raise ValueError("the file is closed")
        if self._parts:
            if self._bin or all(isinstance(p, str) for p in self._parts):
                self._text += self._empty.join(self._parts)
            else:
                self._text += b"".join(p.encode() if isinstance(p, str) else p for p in self._parts).decode()
            self._parts = []
            self._pos = len(self._text)

    def read(self, n=-1):
        self._join()
        e = len(self._text) if n is None or n < 0 else self._pos + n
        r = self._text[self._pos:e]
        self._pos += len(r)
        return r

    def readinto(self, b):                 # for json.load and the like
        if not hasattr(self, "_raw"):
            r = self.read()
            self._raw = r if self._bin else r.encode()
            self._at = 0
        r = self._raw[self._at:self._at + len(b)]
        b[:len(r)] = r
        self._at += len(r)
        return len(r)

    def readline(self, n=-1):
        self._join()
        i = self._text.find(b"\n" if self._bin else "\n", self._pos)
        e = len(self._text) if i < 0 else i + 1
        r = self._text[self._pos:e]
        self._pos = e
        return r

    def readlines(self):
        return self.read().splitlines(True)

    def __iter__(self):
        return iter(self.readlines())

    def __next__(self):
        r = self.readline()
        if not r:
            raise StopIteration
        return r

    def write(self, s):
        if self.closed:
            raise ValueError("the file is closed")
        if not self._out:
            raise OSError(1, "the file was opened for reading")
        if self._bin:
            s = bytes(s)
        elif not isinstance(s, str):        # from print(file=...) and json.dump
            s = bytes(s)                   # maybe only a part of a letter: _join puts them together
        if self._app or self._parts or self._pos >= len(self._text):
            self._parts.append(s)
        else:
            self._text = self._text[:self._pos] + (s if self._bin or isinstance(s, str) else s.decode()) + self._text[self._pos + len(s):]
            self._pos += len(s)
        return len(s)

    def writelines(self, l):
        for s in l:
            self.write(s)

    def seek(self, n, whence=0):
        self._join()
        self._pos = max(0, n + (0 if whence == 0 else self._pos if whence == 1 else len(self._text)))
        return self._pos

    def tell(self):
        self._join()
        return self._pos

    def truncate(self, n=None):
        self._join()
        self._text = self._text[:self._pos if n is None else n]

    def flush(self):
        self._join()
        if self._out and not silden.write(self.name, self._text):
            raise OSError(5, self.name + ": cannot be written")

    def close(self):
        if not self.closed:
            self.flush()
            self.closed = True

    def __enter__(self):
        return self

    def __exit__(self, a, b, c):
        self.close()


_print = print


def print(*a, file=None, flush=False, **k):
    if file is None:
        _print(*a, **k)
    else:
        _print(*a, file=file, **k)


def input(question=""):
    return silden.ask(str(question))


def help(what="functions"):
    if not isinstance(what, str):
        what = getattr(what, "__name__", "functions")
    silden.print(silden.output("languages " + what))


builtins.open = lambda path, mode="r", *a, **k: File(path, mode, *a, **k)
builtins.input = input
builtins.print = print
builtins.help = help
