# the part of "requests" that most programs need: get and post
import silden
import json as _json


class Response:
    def __init__(self, url, text):
        self.url = url
        self.status_code = 200
        self.ok = True
        self.text = text if isinstance(text, str) else ""
        self.content = text.encode() if isinstance(text, str) else text

    def json(self):
        return _json.loads(self.text)

    def raise_for_status(self):
        pass


def _quote(s):
    return "".join(chr(b) if chr(b).isalpha() and b < 128 or 48 <= b < 58 or chr(b) in "-_.~" else "%%%02X" % b for b in str(s).encode())


def _form(d):
    return d if isinstance(d, str) else "&".join(_quote(k) + "=" + _quote(v) for k, v in d.items())


def get(url, params=None, **k):
    if params:
        url += ("&" if "?" in url else "?") + _form(params)
    return Response(url, silden.get(url))


def post(url, data="", **k):
    return Response(url, silden.get(url, _form(data)))
