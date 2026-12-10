"""Read selected rows from large closed-session JSON documents, one row at a time."""
import json
import re


class Reader:
    def __init__(self, stream):
        self.stream = stream
        self.buf = b""
        self.pos = 0

    def peek(self):
        if self.pos == len(self.buf):
            self.buf = self.stream.read(65536)
            self.pos = 0
        return self.buf[self.pos:self.pos + 1]

    def space(self):
        while self.peek() and self.peek().isspace():
            self.pos += 1

    def pop(self, expected):
        self.space()
        if self.peek() != expected:
            raise ValueError(f"expected {expected!r}, found {self.peek()!r}")
        self.pos += 1

    def raw(self, save):
        self.space()
        first = self.peek()
        if not first:
            raise EOFError("truncated value")
        parts = []
        if first not in (b"{", b"[", b'"'):
            while self.peek():
                match = re.match(rb"[^,\s}\]]+", self.buf[self.pos:self.pos + 256])
                if not match:
                    break
                token = match[0]
                if save:
                    parts.append(token)
                self.pos += len(token)
        else:
            depth = 0
            quoted = escaped = False
            done = False
            while not done:
                if not self.peek():
                    raise EOFError("unterminated JSON")
                start = self.pos
                while self.pos < len(self.buf):
                    if escaped:
                        self.pos += 1
                        escaped = False
                        continue
                    pattern = STRING_MARK if quoted else STRUCTURE
                    m = pattern.search(self.buf, self.pos)
                    if m is None:
                        self.pos = len(self.buf)
                        break
                    c = m[0]
                    self.pos = m.end()
                    if c == b'"':
                        quoted = not quoted
                        done = not quoted and depth == 0
                    elif c == b"\\":
                        escaped = True
                    else:
                        depth += 1 if c in (b"{", b"[") else -1
                        done = depth == 0
                    if done:
                        break
                if save:
                    parts.append(self.buf[start:self.pos])
        if save:
            return json.loads(b"".join(parts))

    def visit(self, tree):
        if not tree:
            self.raw(False)
        elif None in tree:
            yield tree[None], self.raw(True)
        else:
            self.space()
            token = self.peek()
            if token not in (b"{", b"["):
                self.raw(False)
                return
            obj = token == b"{"
            end = b"}" if obj else b"]"
            self.pop(token)
            self.space()
            while self.peek() != end:
                key = "*"
                if obj:
                    key = self.raw(True)
                    self.pop(b":")
                yield from self.visit(tree.get(key))
                self.space()
                if self.peek() == end:
                    break
                self.pop(b",")
                self.space()
            self.pop(end)


STRING_MARK = re.compile(rb'["\\]')
STRUCTURE = re.compile(rb'[][{}"]')


def rows(path, paths):
    tree = {}
    for key in paths:
        branch = tree
        for component in key.split("."):
            branch = branch.setdefault(component, {})
        branch[None] = key
    with path.open("rb") as stream:
        reader = Reader(stream)
        if stream.peek(3)[:3] == b"\xef\xbb\xbf":
            stream.read(3)
        yield from reader.visit(tree)
