# only names, so that programs with type hints run


class _Any:
    def __getitem__(self, i):
        return self

    def __call__(self, *a, **k):
        return a[0] if a else self


Any = Union = Optional = List = Dict = Tuple = Set = Callable = Iterable = Iterator = Sequence = Generator = Literal = Final = TypeVar = Generic = Protocol = _Any()
TYPE_CHECKING = False


def cast(t, v):
    return v
