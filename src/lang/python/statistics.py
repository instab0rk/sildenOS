from math import sqrt


def mean(d):
    d = list(d)
    if not d:
        raise ValueError("mean needs at least one number")
    return sum(d) / len(d)


def median(d):
    d = sorted(d)
    n = len(d)
    return d[n // 2] if n % 2 else (d[n // 2 - 1] + d[n // 2]) / 2


def mode(d):
    d = list(d)
    return max(d, key=d.count)


def pvariance(d):
    d = list(d)
    m = mean(d)
    return sum((x - m) ** 2 for x in d) / len(d)


def variance(d):
    d = list(d)
    return pvariance(d) * len(d) / (len(d) - 1)


def stdev(d):
    return sqrt(variance(d))


def pstdev(d):
    return sqrt(pvariance(d))
