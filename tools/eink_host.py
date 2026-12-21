"""The host's end of the terminal's serial link, for a computer: frames, JSON messages, a
screenshot as a PNG, and a small local control port so another shell can press keys and take
screenshots while a host program runs.

    python eink_host.py PORT demo          # a demo menu, to try the terminal with no other host
    python eink_host.py key up|down|ok|menu|back     # to a running host program
    python eink_host.py shot FILE.png
    python eink_host.py PORT card info|ls DIR|get PATH FILE|put FILE PATH|mkdir PATH|rm PATH|mv FROM TO
                                           # the SD card, with no host program holding the port

Needs pyserial. The messages are described in src/ui/ui.h.
"""
import asyncio
import json
import struct
import sys
import time
import zlib

CH_UI, CH_FILES, CH_SHOT = 0, 1, 254
CONTROL_PORT = 47815
W, H = 792, 272


def crc16(data, crc=0xFFFF):
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021 if crc & 0x8000 else crc << 1) & 0xFFFF
    return crc


def frame(channel, payload):
    body = bytes([channel]) + struct.pack("<H", len(payload)) + payload
    return b"\xA5\x5A" + body + struct.pack("<H", crc16(body))


def split_frames(buf):
    """The whole frames at the start of `buf`: ([(channel, payload)], what is left, damaged ones)."""
    frames, bad = [], 0
    while True:
        start = buf.find(b"\xA5\x5A")
        if start < 0:
            return frames, buf[-1:], bad
        if len(buf) < start + 5:
            return frames, buf[start:], bad
        n = struct.unpack("<H", buf[start + 3:start + 5])[0]
        end = start + 5 + n + 2
        if n > 4096:
            buf = buf[start + 2:]
            bad += 1
            continue
        if len(buf) < end:
            return frames, buf[start:], bad
        body = buf[start + 2:end - 2]
        if crc16(body) == struct.unpack("<H", buf[end - 2:end])[0]:
            frames.append((body[0], body[3:]))
            buf = buf[end:]
        else:
            bad += 1
            buf = buf[start + 2:]


class Term:
    """The serial link to a terminal. poll() returns the frames that have arrived."""

    def __init__(self, port, baud=230400):
        import serial
        self.s = serial.Serial()
        self.s.port, self.s.baudrate, self.s.timeout = port, baud, 0
        self.s.dtr = self.s.rts = False   # do not hold the board in reset
        self.s.open()
        self.buf = b""
        self.bad = 0
        self.shot = bytearray()

    def send(self, channel, payload):
        self.s.write(frame(channel, payload))

    def say(self, **message):
        self.send(CH_UI, json.dumps(message, separators=(",", ":")).encode())

    def poll(self):
        frames, self.buf, bad = split_frames(self.buf + self.s.read(65536))
        self.bad += bad
        return frames


def png(bits, w=W, h=H):
    """A 1-bit picture (a set bit is white, rows padded to bytes) as PNG bytes."""
    stride = (w + 7) // 8
    raw = b"".join(b"\0" + bytes(bits[y * stride:(y + 1) * stride]) for y in range(h))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 1, 0, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


class Host:
    """Runs a Term inside asyncio: calls on_message(dict) for each JSON message, and serves the
    control port (key presses and screenshots from another shell)."""

    def __init__(self, port, on_message, on_frame=None):
        self.term = Term(port)
        self.on_message = on_message
        self.on_frame = on_frame     # the frames of other channels (the SD card's replies)
        self.shot_waiters = []
        self.log = []          # the last messages from the terminal, for "log"

    async def run(self):
        server = await asyncio.start_server(self.control, "127.0.0.1", CONTROL_PORT)
        async with server:
            while True:
                for channel, payload in self.term.poll():
                    if channel == CH_SHOT:
                        off = struct.unpack("<I", payload[:4])[0]
                        if off == 0:
                            self.term.shot = bytearray()
                        self.term.shot += payload[4:]
                    elif channel == CH_UI:
                        try:
                            m = json.loads(payload)
                        except ValueError:
                            continue
                        self.log = (self.log + [m])[-200:]
                        if m.get("t") == "shot_end":
                            for f in self.shot_waiters:
                                if not f.done():   # one that timed out is cancelled
                                    f.set_result(bytes(self.term.shot))
                            self.shot_waiters = []
                        else:
                            r = self.on_message(m)
                            if asyncio.iscoroutine(r):
                                await r
                    elif self.on_frame:
                        self.on_frame(channel, payload)
                await asyncio.sleep(0.004)

    async def control(self, reader, writer):
        words = (await reader.readline()).decode().split()
        reply = "ok"
        if words[:1] == ["key"]:
            for k in words[1:]:
                self.term.say(t="key", k=k)
                await asyncio.sleep(0.05)
        elif words[:1] == ["shot"]:
            f = asyncio.get_running_loop().create_future()
            self.shot_waiters.append(f)
            self.term.say(t="shot")
            try:
                bits = await asyncio.wait_for(f, 8)
                open(words[1], "wb").write(png(bits))
                reply = f"saved {words[1]} ({len(bits)} bytes, {self.term.bad} bad frames so far)"
            except asyncio.TimeoutError:
                reply = "no screenshot arrived"
        elif words[:1] == ["log"]:
            reply = "\n".join(json.dumps(m) for m in self.log[-int(words[1]) if len(words) > 1 else -20:])
        writer.write((reply + "\n").encode())
        await writer.drain()
        writer.close()


def control(*words):
    """Send one command to a running host program and print the answer."""
    import socket
    with socket.create_connection(("127.0.0.1", CONTROL_PORT), timeout=15) as s:
        s.sendall((" ".join(words) + "\n").encode())
        print(s.makefile().read().strip())


STATUS = {1: "no card", 2: "not found", 3: "already there", 4: "card error", 5: "bad request"}


class Card:
    """The terminal's SD card (src/files/files.h), straight over its port."""

    def __init__(self, port):
        self.term = Term(port)
        self.tag = 0
        time.sleep(0.2)
        self.term.poll()

    def ask(self, op, body=b""):
        self.tag = (self.tag + 1) & 255
        self.term.send(CH_FILES, bytes([ord(op), self.tag]) + body)
        end = time.time() + 5
        while time.time() < end:
            for channel, p in self.term.poll():
                if channel == CH_FILES and len(p) >= 3 and p[0] == ord(op) | 0x80 and p[1] == self.tag:
                    if p[2]:
                        raise IOError(STATUS.get(p[2], f"status {p[2]}"))
                    return p[3:]
            time.sleep(0.002)
        raise TimeoutError("the terminal did not answer")

    @staticmethod
    def path(p):
        b = p.encode()
        return bytes([len(b)]) + b

    def info(self):
        total, used = struct.unpack("<II", self.ask("I"))
        return total, used

    def ls(self, d):
        out, start = [], 0
        while True:
            r = self.ask("L", struct.pack("<H", start) + self.path(d))
            more, at = r[2], 3
            while at < len(r):
                flags, size, n = r[at], struct.unpack("<I", r[at + 1:at + 5])[0], r[at + 5]
                out.append((r[at + 6:at + 6 + n].decode(errors="replace"), bool(flags & 1), size))
                at += 6 + n
            if not more or len(out) == start:
                return out
            start = len(out)

    def get(self, p):
        data, size = bytearray(), None
        while size is None or len(data) < size:
            r = self.ask("R", struct.pack("<IH", len(data), 4000) + self.path(p))
            size = struct.unpack("<I", r[:4])[0]
            if len(r) == 8:
                break
            data += r[8:]
        return bytes(data)

    def put(self, p, data):
        for at in range(0, max(len(data), 1), 3900):
            self.ask("W", struct.pack("<IB", at, 1 if at == 0 else 0) + self.path(p) + data[at:at + 3900])

    def mkdir(self, p):
        self.ask("M", self.path(p))

    def rm(self, p):
        self.ask("D", self.path(p))

    def mv(self, a, b):
        self.ask("N", self.path(a) + self.path(b))


def card(port, cmd, *args):
    c = Card(port)
    t = time.time()
    if cmd == "info":
        total, used = c.info()
        print(f"{total / 1024:.0f} MB, {used / 1024:.0f} MB used")
    elif cmd == "ls":
        for name, folder, size in sorted(c.ls(args[0] if args else "/"), key=lambda e: (not e[1], e[0].lower())):
            print(f"{name}/" if folder else f"{name}  {size}")
    elif cmd == "get":
        data = c.get(args[0])
        open(args[1], "wb").write(data)
        print(f"{len(data)} bytes in {time.time() - t:.1f} s")
    elif cmd == "put":
        data = open(args[0], "rb").read()
        c.put(args[1], data)
        print(f"{len(data)} bytes in {time.time() - t:.1f} s")
    elif cmd in ("mkdir", "rm", "mv"):
        getattr(c, cmd)(*args)
        print("ok")
    else:
        sys.exit(__doc__)


def demo(port):
    """A small menu with no real host behind it."""
    def on_message(m):
        if m.get("t") == "hello":
            t = host.term
            t.say(t="reset")
            t.say(t="n", id=1, k="p", n="Home", dial=11, ok=12)
            t.say(t="n", id=10, p=1, k="t", x="eink terminal demo", px=16, py=50, f=3)
            t.say(t="n", id=11, p=1, k="v", n="Dial", max=20, v=5, x="5", px=16, py=110, f=2)
            t.say(t="n", id=12, p=1, k="a", n="Press")
            t.say(t="n", id=2, k="m", n="Menu")
            for i in range(12):
                t.say(t="n", id=20 + i, p=2, k="v", n=f"Value {i + 1}", max=100, v=i * 8, x=f"{i * 8}%")
            t.say(t="n", id=40, p=2, k="l", n="List")
            t.say(t="l", id=40, i=["One", "Two", "Three"], sel=1)
            t.say(t="ready", home=1, menu=2)
        elif m.get("t") == "v":
            host.term.say(t="v", id=m["id"], x=f"{m['v']}%" if m["id"] >= 20 else str(m["v"]))
        if m.get("t") != "drawn":
            print(m)
    host = Host(port, on_message)
    asyncio.run(host.run())


if __name__ == "__main__":
    a = sys.argv[1:]
    if len(a) >= 2 and a[1] == "demo":
        demo(a[0])
    elif len(a) >= 3 and a[1] == "card":
        card(a[0], *a[2:])
    elif a:
        control(*a)
    else:
        print(__doc__)
