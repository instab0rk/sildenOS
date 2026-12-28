# date, datetime and timedelta, without time zones
import time as _t


class timedelta:
    def __init__(self, days=0, seconds=0, microseconds=0, milliseconds=0, minutes=0, hours=0, weeks=0):
        self._s = (days + weeks * 7) * 86400 + hours * 3600 + minutes * 60 + seconds + milliseconds / 1000 + microseconds / 1000000

    days = property(lambda self: int(self._s // 86400))
    seconds = property(lambda self: int(self._s % 86400))

    def total_seconds(self):
        return self._s

    def __add__(self, o):
        return timedelta(seconds=self._s + o._s) if isinstance(o, timedelta) else o + self

    def __sub__(self, o):
        return timedelta(seconds=self._s - o._s)

    def __mul__(self, n):
        return timedelta(seconds=self._s * n)

    __rmul__ = __mul__

    def __truediv__(self, n):
        return self._s / n._s if isinstance(n, timedelta) else timedelta(seconds=self._s / n)

    def __neg__(self):
        return timedelta(seconds=-self._s)

    def __eq__(self, o):
        return self._s == o._s

    def __lt__(self, o):
        return self._s < o._s

    def __le__(self, o):
        return self._s <= o._s

    def __gt__(self, o):
        return self._s > o._s

    def __ge__(self, o):
        return self._s >= o._s

    def __str__(self):
        s = int(self._s % 86400)
        t = "%d:%02d:%02d" % (s // 3600, s % 3600 // 60, s % 60)
        return ("%d day%s, " % (self.days, "" if abs(self.days) == 1 else "s") if self.days else "") + t

    def __repr__(self):
        return "datetime.timedelta(days=%d, seconds=%d)" % (self.days, self.seconds)


class date:
    def __init__(self, year, month, day):
        self._set(year, month, day, 0, 0, 0)

    def _set(self, *t):
        if not (1 <= t[1] <= 12 and 1 <= t[2] <= 31 and 0 <= t[3] < 24 and 0 <= t[4] < 60 and 0 <= t[5] < 60) or _t.localtime(_t.mktime(t))[2] != t[2]:
            raise ValueError("there is no such date")
        self.year, self.month, self.day, self.hour, self.minute, self.second = t
        self._s = _t.mktime(t)

    @classmethod
    def today(cls):
        return cls.fromtimestamp(_t.time())

    @classmethod
    def fromtimestamp(cls, s):
        t = _t.localtime(s)
        return cls(*t[:6]) if cls is datetime else cls(*t[:3])

    @classmethod
    def fromisoformat(cls, s):
        n = [int(x) for x in s.replace("T", "-").replace(" ", "-").replace(":", "-").split("-")]
        return cls(*n)

    def timestamp(self):
        return float(self._s)

    def weekday(self):
        return _t.localtime(self._s)[6]

    def isoweekday(self):
        return self.weekday() + 1

    def toordinal(self):
        return self._s // 86400 + 719163

    def strftime(self, f):
        return _t.strftime(f, _t.localtime(self._s))

    def isoformat(self):
        return self.strftime("%Y-%m-%d")

    def __str__(self):
        return self.isoformat()

    def __repr__(self):
        return "datetime.date(%d, %d, %d)" % (self.year, self.month, self.day)

    def __add__(self, d):
        return self.fromtimestamp(self._s + d._s)

    def __sub__(self, o):
        return self.fromtimestamp(self._s - o._s) if isinstance(o, timedelta) else timedelta(seconds=self._s - o._s)

    def __eq__(self, o):
        return isinstance(o, date) and self._s == o._s

    def __hash__(self):
        return hash(self._s)

    def __lt__(self, o):
        return self._s < o._s

    def __le__(self, o):
        return self._s <= o._s

    def __gt__(self, o):
        return self._s > o._s

    def __ge__(self, o):
        return self._s >= o._s


class datetime(date):
    def __init__(self, year, month, day, hour=0, minute=0, second=0):
        self._set(year, month, day, hour, minute, second)

    @classmethod
    def now(cls):
        return cls.fromtimestamp(_t.time())

    def date(self):
        return date(self.year, self.month, self.day)

    def isoformat(self):
        return self.strftime("%Y-%m-%dT%H:%M:%S")

    def __str__(self):
        return self.strftime("%Y-%m-%d %H:%M:%S")

    def __repr__(self):
        return "datetime.datetime(%d, %d, %d, %d, %d, %d)" % (self.year, self.month, self.day, self.hour, self.minute, self.second)
