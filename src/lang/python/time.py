import silden


def _days(y, m, d):
    if m <= 2:
        y -= 1
    era = y // 400
    yoe = y - era * 400
    doy = (153 * (m + (-3 if m > 2 else 9)) + 2) // 5 + d - 1
    return era * 146097 + yoe * 365 + yoe // 4 - yoe // 100 + doy - 719468


def mktime(t):
    return (_days(t[0], t[1], t[2]) * 24 + t[3]) * 3600 + t[4] * 60 + t[5]


_start = mktime(silden.now()) - silden.ticks() / 1000


def time():
    return _start + silden.ticks() / 1000


def time_ns():
    return int(time() * 1000) * 1000000


def monotonic():
    return silden.ticks() / 1000


perf_counter = process_time = monotonic


def ticks_ms():
    return silden.ticks()


def ticks_diff(a, b):
    return a - b


def sleep(s):
    silden.sleep(s * 1000)


def sleep_ms(ms):
    silden.sleep(ms)


from collections import namedtuple
struct_time = namedtuple("struct_time", ("tm_year", "tm_mon", "tm_mday", "tm_hour", "tm_min", "tm_sec", "tm_wday", "tm_yday"))


def localtime(t=None):
    t = int(time() if t is None else t)
    z = t // 86400 + 719468
    era = z // 146097
    doe = z - era * 146097
    yoe = (doe - doe // 1460 + doe // 36524 - doe // 146096) // 365
    doy = doe - (365 * yoe + yoe // 4 - yoe // 100)
    mp = (5 * doy + 2) // 153
    d = doy - (153 * mp + 2) // 5 + 1
    m = mp + 3 if mp < 10 else mp - 9
    y = yoe + era * 400 + (1 if m <= 2 else 0)
    s = t % 86400
    return struct_time(y, m, d, s // 3600, s % 3600 // 60, s % 60, (t // 86400 + 3) % 7, _days(y, m, d) - _days(y, 1, 1) + 1)


gmtime = localtime
_day = ("Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday")
_month = ("January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December")


def strftime(f, t=None):
    t = localtime() if t is None else t
    out = []
    i = 0
    while i < len(f):
        c = f[i]
        if c == "%" and i + 1 < len(f):
            i += 1
            c = f[i]
            c = {
                "Y": lambda: str(t[0]), "y": lambda: "%02d" % (t[0] % 100), "m": lambda: "%02d" % t[1], "d": lambda: "%02d" % t[2],
                "H": lambda: "%02d" % t[3], "I": lambda: "%02d" % ((t[3] + 11) % 12 + 1), "M": lambda: "%02d" % t[4], "S": lambda: "%02d" % t[5],
                "p": lambda: "AM" if t[3] < 12 else "PM", "A": lambda: _day[t[6]], "a": lambda: _day[t[6]][:3], "B": lambda: _month[t[1] - 1], "b": lambda: _month[t[1] - 1][:3],
                "j": lambda: "%03d" % t[7], "w": lambda: str((t[6] + 1) % 7), "F": lambda: strftime("%Y-%m-%d", t), "T": lambda: strftime("%H:%M:%S", t),
                "c": lambda: strftime("%a %b %d %H:%M:%S %Y", t), "x": lambda: strftime("%m/%d/%y", t), "X": lambda: strftime("%H:%M:%S", t), "%": lambda: "%",
            }.get(c, lambda: "%" + c)()
        out.append(c)
        i += 1
    return "".join(out)


def ctime(t=None):
    return strftime("%c", localtime(t))
