"""An invented access point: Spotify's side of the player's link, on this machine only.

It signs an invented account in, describes the songs of the lists of
tools/check_library.py, gives their keys and streams them encrypted. The web
side is that tool's server with the sign-in added. Both can misbehave on request.

    python3 tools/make_audio.py build/radio --radio                     (once: numpy, ffmpeg)
    PPSSPP_HEADLESS=... uv run --with cryptography tools/access_point.py build/run-radio     (needs a dev build)

From Python: AccessPoint() and Web(ap), then what an AccessPoint says of itself
below. Only a dev build reads the addresses that prepare() writes.
"""
import base64
import fcntl
import hashlib
import hmac
import json
import mmap
import os
import queue
import re
import secrets
import socket
import struct
import subprocess
import sys
import threading
import time
from collections import deque
from dataclasses import dataclass, replace
from pathlib import Path

from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

import psp
from check_library import Handler, Spotify, name, number, pb, song

RADIO = psp.ROOT / 'build/radio'
USER, SECRET, COUNTRY = 'radio', b'an invented password', 'FR'
PRIME = int('ffffffffffffffffc90fdaa22168c234c4c6628b80dc1cd129024e088a67cc74020bbea63b139b22514a08798e3404dd'
            'ef9519b3cd3a431b302b0a6df25f14374fe1356d6d51c245e485b576625e7ec6f44c42e9a63a3620ffffffffffffffff', 16)
IV = 0x72e067fbddcbcf77ebe8bc643f630d93
FIRST = 7 * 62 ** 20                    # the gid of song 0, see song()
SONGS, SHORT, LONG = 12, 12, 13         # as in make_audio.py, which wants numpy
VOLUMES = [(0, 1), (-6, .5), (-3, .9), (2, 1.25)]       # dB and peak, as Spotify measures them
RATES = 96, 160, 320                    # Track.file.format is the place in this list
PACKET = 4096
MASK = 0xffffffff


# --- The Shannon cipher, as vendor/cspot/src/Shannon.cpp.

TWICE, KONST = 0x100000001, 0x6996c53a


def cycle(r, konst):
    """r: the register, its oldest word first. Returns the next one and a word of the stream."""
    t = r[12] ^ r[13] ^ konst
    d = t * TWICE
    t ^= (d >> 27 | d >> 25) & MASK
    d = t * TWICE
    t ^= (d >> 13 | d >> 10) & MASK
    r = [*r[1:], (t ^ (r[0] << 1 | r[0] >> 31)) & MASK]
    t = r[2] ^ r[15]
    d = t * TWICE
    t ^= (d >> 25 | d >> 10) & MASK
    d = t * TWICE
    t ^= (d >> 27 | d >> 13) & MASK
    r[0] ^= t
    return r, t ^ r[8] ^ r[12]


def load(r, key):
    """Folds a key in. Returns the register and the start of the checksum."""
    for k in *struct.unpack(f'<{len(key) // 4}I', key), len(key):
        r[13] ^= k
        r, _ = cycle(r, KONST)
    crc = r[:]
    for _ in range(16):
        r, _ = cycle(r, KONST)
    return [a ^ b for a, b in zip(r, crc)], crc


class Shannon:
    """One direction of a link: each packet has the next nonce."""

    def __init__(self, key):
        r = [1, 1]
        while len(r) < 16:
            r.append(r[-1] + r[-2])
        self.key, _ = load(r, key)
        self.packets = 0

    def start(self):
        return load(self.key[:], struct.pack('>I', self.packets))

    def peek(self, head):
        """The first three bytes of a packet, which hold its length."""
        r, _ = self.start()
        return bytes(a ^ b for a, b in zip(head, cycle(r, r[0])[1].to_bytes(4, 'little')))

    def run(self, data, sealing):
        """The packet in its other form, and its four bytes of proof."""
        r, c = self.start()
        self.packets += 1
        konst, whole, left = r[0], len(data) // 4, len(data) % 4
        words = struct.unpack(f'<{whole + bool(left)}I', data + bytes(-len(data) % 4))
        out, p = [], 0
        for i, w in enumerate(words):
            # cycle(), written here on lists that only grow: this is where the time goes.
            t = r[p + 12] ^ r[p + 13] ^ konst
            d = t * TWICE
            t ^= (d >> 27 | d >> 25) & MASK
            d = t * TWICE
            t ^= (d >> 13 | d >> 10) & MASK
            first = r[p]
            r.append((t ^ (first << 1 | first >> 31)) & MASK)
            p += 1
            t = r[p + 2] ^ r[p + 15]
            d = t * TWICE
            t ^= (d >> 25 | d >> 10) & MASK
            d = t * TWICE
            t ^= (d >> 27 | d >> 13) & MASK
            r[p] ^= t
            s = t ^ r[p + 8] ^ r[p + 12]
            if i == whole:
                s &= (1 << 8 * left) - 1
            plain = w if sealing else w ^ s
            out.append(w ^ s)
            c.append(c[i] ^ c[i + 2] ^ c[i + 15] ^ plain)
            r[p + 13] ^= plain
        r, c = r[p:p + 16], c[len(words):]
        r, _ = cycle(r, konst)
        r[13] ^= KONST ^ ((4 - left) % 4 * 8 << 3)
        r = [a ^ b for a, b in zip(r, c)]
        for _ in range(16):
            r, _ = cycle(r, konst)
        return struct.pack(f'<{len(out)}I', *out)[:len(data)], cycle(r, konst)[1].to_bytes(4, 'little')


# --- The songs.

def fields(data):
    """A protobuf message: number -> values, those with a length as bytes."""
    out, at = {}, 0

    def varint():
        nonlocal at
        n = shift = 0
        while True:
            b = data[at]
            at += 1
            n |= (b & 127) << shift
            shift += 7
            if b < 128:
                return n
    while at < len(data):
        tag = varint()
        if tag & 7 == 0:
            value = varint()
        else:
            size = {1: 8, 5: 4}.get(tag & 7) or varint()
            value = data[at:at + size]
            at += size
        out.setdefault(tag >> 3, []).append(value)
    return out


@dataclass(frozen=True)
class Song:
    """What the access point has of a song. Change it with AccessPoint.change()."""
    number: int
    audio: int                  # which one of make_audio.py
    rates: tuple = RATES
    known: bool = True
    here: bool = True           # False: not in the country of the account
    instead: int | None = None  # the version offered then, another song
    seconds: float = 180        # announced
    sound: bool = True          # False: every chunk of it is refused


class Audio:
    """A file as the player gets it: Spotify's page of 167 bytes, then the Ogg, encrypted."""

    def __init__(self, k, rate):
        with open(RADIO / f'{k}-{rate}.ogg', 'rb') as f:
            self.ogg = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        gain, peak = VOLUMES[k % 4]
        self.head = (b'OggS' + bytes(140) + struct.pack('<ff', gain, peak)).ljust(167, b'\0')
        self.size = (167 + len(self.ogg) + 3) // 4 * 4

    def read(self, start, end, key):
        plain = (self.head[start:end] + self.ogg[max(0, start - 167):max(0, end - 167)]).ljust(end - start, b'\0')
        skip = start % 16
        counter = ((IV + start // 16) % 2 ** 128).to_bytes(16, 'big')
        return Cipher(algorithms.AES(key), modes.CTR(counter)).encryptor().update(bytes(skip) + plain)[skip:]


def file_id(n, rate):
    return struct.pack('>12sII', b'invented ogg', n, rate)


def key_of(file):
    return hashlib.md5(file).digest()


def level(k):
    """How loud the player must play it, 1 for untouched."""
    gain, peak = VOLUMES[k % 4]
    return min(1., 10 ** (gain / 20), 1 / peak)


# --- The links.

HELLO, NOTIFY, LOAD, PLAY, PAUSE, SEEK, PREVIOUS, NEXT, VOLUME, REPEAT = 1, 10, 20, 21, 22, 24, 25, 26, 27, 29


class Link:
    """One console connected."""

    def __init__(self, ap, sock):
        self.ap, self.sock = ap, sock
        self.lock, self.wanted = threading.Lock(), queue.Queue()
        self.alive, self.silent, self.uris = True, False, []

    def exact(self, n):
        out = b''
        while len(out) < n:
            part = self.sock.recv(n - len(out))
            if not part:
                raise ConnectionError('closed')
            out += part
        return out

    def packet(self):
        """Before the cipher: a length that counts itself, then the message."""
        size = self.exact(4)
        return size + self.exact(struct.unpack('>I', size)[0] - 4)

    def handshake(self):
        self.sock.settimeout(20)
        hello = self.exact(2)
        assert hello == b'\0\4', f'the player says hello with {hello}'
        size = self.exact(4)
        body = self.exact(struct.unpack('>I', size)[0] - 6)
        theirs = fields(fields(fields(body)[50][0])[10][0])[10][0]
        mine = secrets.randbelow(PRIME)
        answer = pb((10, pb((10, pb((10, pb((10, pow(2, mine, PRIME).to_bytes(96, 'big')))))))))
        answer = struct.pack('>I', len(answer) + 4) + answer
        self.sock.sendall(answer)
        shared = pow(int.from_bytes(theirs, 'big'), mine, PRIME).to_bytes(96, 'big')
        said = hello + size + body + answer
        keys = b''.join(hmac.digest(shared, said + bytes([i]), 'sha1') for i in range(1, 6))
        proof = fields(fields(fields(self.packet()[4:])[10][0])[10][0])[10][0]
        assert proof == hmac.digest(keys[:20], said, 'sha1'), 'the player has the same secret'
        self.reads, self.writes = Shannon(keys[20:52]), Shannon(keys[52:84])

    def receive(self):
        head = self.exact(3)
        body = self.exact(struct.unpack('>H', self.reads.peek(head)[1:])[0])
        plain, mac = self.reads.run(head + body, False)
        assert self.exact(4) == mac, 'a packet the player altered'
        return plain[0], plain[3:]

    def send(self, command, body=b''):
        with self.lock:
            if self.silent or not self.alive:
                return
            sealed, mac = self.writes.run(struct.pack('>BH', command, len(body)) + body, True)
            try:
                self.sock.sendall(sealed + mac)
            except OSError:
                self.alive = False

    def close(self):
        self.alive = False
        try:
            self.sock.shutdown(socket.SHUT_RDWR)
        except OSError:
            pass

    def run(self):
        try:
            self.handshake()
            command, body = self.receive()
            who = fields(fields(body)[10][0])
            if command != 0xab or who[10][0] != USER.encode() or who[30][0] != SECRET or self.ap.refuse_login:
                self.send(0xad, pb((10, 12)))
                return
            self.ap.logins += 1
            self.send(0xac, pb((10, USER), (20, 0), (25, 0), (30, 1), (40, SECRET)))
            self.sock.settimeout(None)
            self.ap.links.append(self)
            threading.Thread(target=self.stream, daemon=True).start()
            threading.Thread(target=self.ping, daemon=True).start()
            self.send(0x1b, COUNTRY.encode())
            self.send(0x50, f'<products><product><type>{self.ap.plan}</type></product></products>'.encode())
            answers = {0x08: self.chunk, 0x0c: self.key, 0xb2: self.mercury, 0xb3: self.mercury, 0xb4: self.mercury}
            while True:
                command, body = self.receive()
                if command in answers:
                    answers[command](command, body)
        except (OSError, ConnectionError):
            pass
        finally:
            self.close()
            self.wanted.put(None)
            self.sock.close()

    def ping(self):
        while self.alive:
            self.send(0x04, struct.pack('>I', int(time.time())))
            time.sleep(60)

    def mercury(self, command, body):
        sequence, count, size = body[:10], *struct.unpack('>HH', body[11:15])
        head = fields(body[15:15 + size])
        uri, method = head[1][0].decode(), head[3][0].decode()
        parts, at = [], 15 + size
        for _ in range(count - 1):
            size, = struct.unpack('>H', body[at:at + 2])
            parts.append(body[at + 2:at + 2 + size])
            at += 2 + size
        answer = []
        if m := re.fullmatch(r'hm://metadata/3/track/(\w{32})', uri):
            answer = self.ap.describe(int(m[1], 16) - FIRST)
        elif uri.startswith('hm://remote/') and method == 'SUB':
            self.uris.append(uri)
        elif uri.startswith('hm://remote/') and parts:
            self.ap.heard(parts[0])
        self.answer(command, sequence, uri, answer)

    def answer(self, command, sequence, uri, parts):
        head = pb((1, uri), (4, 400 if parts else 0))
        self.send(command, sequence + b'\1' + struct.pack('>H', len(parts) + 1) + b''.join(struct.pack('>H', len(p)) + p for p in (head, *parts)))

    def key(self, _, body):
        ap, file, sequence = self.ap, body[:20], body[36:40]
        _, n, rate = struct.unpack('>12sII', file)
        ap.keys.append((n, rate))
        # The key goes with the version that holds the file.
        code = ap.refuse_song[n] if n in ap.refuse_song else ap.refuse.popleft() if ap.refuse else 0 if int.from_bytes(body[20:36], 'big') == FIRST + n else 1
        reply = (0x0e, sequence + struct.pack('>H', code)) if code else (0x0d, sequence + key_of(file))
        if ap.key_delay:
            threading.Timer(ap.key_delay, self.send, reply).start()
        else:
            self.send(*reply)

    def chunk(self, _, body):
        ap = self.ap
        ap.asked += 1
        file, (start, end) = body[18:38], struct.unpack('>II', body[38:46])
        _, n, rate = struct.unpack('>12sII', file)
        ap.chunks.append((n, rate, start * 4, end * 4))
        fault = ap.spoiled.pop(ap.asked, '') or ('' if ap.song(n).sound else 'fail')
        if fault:
            ap.harmed.append((fault, *ap.chunks[-1]))
        self.wanted.put((body[:2], file, start * 4, end * 4, fault))

    def pieces(self, sequence, file, start, end, fault):
        """The packets that answer a request for a chunk."""
        if fault == 'lose':
            return
        if fault == 'fail':
            yield 0x0a, sequence + b'\0\2'
            return
        _, n, rate = struct.unpack('>12sII', file)
        audio = self.ap.audio(self.ap.song(n).audio, rate)
        yield 0x09, sequence + struct.pack('>HBI', 4, 3, audio.size // 4) + bytes(15)
        end = min(end, audio.size)
        data = audio.read(start, end, key_of(file)) if start < end else b''
        if fault in ('short', 'cut'):
            data = data[:len(data) // 8 * 4]
        for at in range(0, len(data), PACKET):
            yield 0x09, sequence + data[at:at + PACKET]
        if fault == 'cut':
            self.close()
        yield 0x09, sequence

    def stream(self):
        """Sends the chunks: in their order, or as ap.order says."""
        ap, free = self.ap, time.monotonic()
        while (first := self.wanted.get()) and self.alive:
            jobs = [first]
            if ap.order:
                time.sleep(.15)     # the player asks for two at once
                while not self.wanted.empty() and self.wanted.queue[0]:
                    jobs.append(self.wanted.get())
                jobs.reverse()
            turns = [self.pieces(*job) for job in jobs]
            while turns and self.alive:
                turn = turns.pop(0)
                packet = next(turn, None)
                if packet is None:
                    continue
                turns.insert(len(turns) if ap.order == 'mixed' else 0, turn)
                self.send(*packet)
                if ap.kbps:
                    free = max(free, time.monotonic()) + len(packet[1]) * 8 / ap.kbps / 1000
                    time.sleep(max(0, free - time.monotonic()))


class AccessPoint:
    """Listens on 127.0.0.1. Everything here may be changed while the player runs."""

    def __init__(self):
        self.refuse = deque()       # codes for the next keys, 0 gives the key
        self.refuse_song = {}       # the code for one song, however often it is asked for
        self.refuse_login = False
        self.plan = 'premium'       # what the account is, told at each login
        self.key_delay = 0          # seconds
        self.kbps = 0               # of the songs, 0 for no limit
        self.order = ''             # 'reversed': the last chunk asked for first; 'mixed': all at once
        self.closed = False         # True: a new link is hung up at once
        self.changed, self.spoiled, self.files = {}, {}, {}
        # What the player did: songs described, (song, rate) of the keys, (song, rate, from, to) of the chunks.
        self.tracks, self.keys, self.chunks = deque(maxlen=5000), deque(maxlen=5000), deque(maxlen=5000)
        self.harmed = []            # the same for those that spoil() met
        self.asked = self.logins = 0
        self.links, self.told, self.frames, self.said = [], {}, 0, 0
        self.server = socket.create_server(('127.0.0.1', 0))
        self.address = f'127.0.0.1:{self.server.getsockname()[1]}'
        threading.Thread(target=self.listen, daemon=True).start()

    def listen(self):
        while True:
            sock, _ = self.server.accept()
            if self.closed:
                sock.close()
                continue
            sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            threading.Thread(target=Link(self, sock).run, daemon=True).start()

    def song(self, n):
        return self.changed.get(n) or Song(n, n % SONGS)

    def change(self, n, **what):
        """A song like no other: change(1002, rates=(96,)), or here=False, instead=1005."""
        self.changed[n] = replace(self.song(n), **what)

    def audio(self, k, rate):
        if (k, rate) not in self.files:
            self.files[k, rate] = Audio(k, rate)
        return self.files[k, rate]

    def spoil(self, fault, nth=1):
        """What becomes of the nth chunk asked for from now on: lose, fail, short (half of it) or cut (half, then no link)."""
        self.spoiled[self.asked + nth] = fault

    def cut(self):
        """The link goes away, as a Wi-Fi loss."""
        self.links[-1].close()

    def silence(self):
        """The link stays open and says nothing more. A new one answers."""
        self.links[-1].silent = True

    def describe(self, n):
        self.tracks.append(n)
        s = self.song(n)
        if not s.known or not 0 <= n < 10 ** 6:
            return []

        def files(v):
            return [(12, pb((1, file_id(v.number, r)), (2, RATES.index(r)))) for r in v.rates]
        gid = (FIRST + n).to_bytes(16, 'big')
        picture = bytes.fromhex('ab67616d00001e02') + bytes(11) + bytes([n % 30])
        about = [(1, gid), (2, name(n)), (3, pb((1, (n % 30 + 1).to_bytes(16, 'big')), (2, f'Album {n % 30}'), (17, pb((1, pb((1, picture)))))))]
        about += [(4, pb((1, (n % 50 + 1).to_bytes(16, 'big')), (2, f'Artist {n % 50:02}'))), (7, int(2000 * s.seconds))]
        if s.here:
            return [pb(*about, *files(s))]
        about.append((11, pb((3, 'DE' + COUNTRY))))
        if s.instead is not None:
            v = self.song(s.instead)
            about.append((13, pb((1, (FIRST + v.number).to_bytes(16, 'big')), (7, int(2000 * v.seconds)), (11, pb((2, COUNTRY))), *files(v))))
        return [pb(*about)]

    def heard(self, frame):
        """What the player tells the other devices of the account."""
        f = fields(frame)
        s, d = fields(f[12][0]) if 12 in f else {}, fields(f[7][0])
        self.frames += 1
        self.told = dict(kind=f[5][0], ident=f[2][0].decode(), active=bool(d.get(10, [0])[0]), status=s.get(5, [0])[0], position=s.get(4, [0])[0],
                         index=s.get(26, [0])[0], songs=[int.from_bytes(fields(t)[1][0], 'big') - FIRST for t in s.get(27, [])],
                         shuffle=bool(s.get(13, [0])[0]), repeat=bool(s.get(14, [0])[0]))

    def phone(self, kind, songs=(), at=0, position=0, playing=True, volume=65535, active=False, repeat=False):
        """A frame from an invented phone of the same account, for the player."""
        self.said += 1
        state = pb((2, 'spotify:playlist:phone'), (4, position), (5, 1 if playing else 2), (14, int(repeat)), (26, at),
                   *[(27, pb((1, (FIRST + n).to_bytes(16, 'big')), (2, song(n)))) for n in songs])
        frame = pb((1, 1), (2, 'phone'), (3, '2.0.0'), (4, self.said), (5, kind), (7, pb((1, 'invented'), (10, int(active)), (11, 1), (12, volume), (13, 'Phone'), (15, int(time.time() * 1000)))),
                   (12, state), (13, position), (14, volume), (18, self.told['ident']))
        link = self.links[-1]
        for uri in link.uris:
            link.answer(0xb5, struct.pack('>HQ', 8, self.said), uri, [frame])


class WebHandler(Handler):
    def do_GET(self):
        if self.path.startswith('/apresolve.spotify.com/'):
            self.server.asked['/apresolve'] += 1
            return self.answer(json.dumps({'accesspoint': [self.server.ap.address], 'dealer': ['127.0.0.1:9']}).encode())
        super().do_GET()

    def do_POST(self):
        if '/clienttoken' in self.path or '/login5' in self.path:
            self.rfile.read(int(self.headers['Content-Length']))
            self.server.asked['/' + self.path.split('/')[1]] += 1
            return self.answer(pb((1, 1), (2, pb((1, 'invented')))) if '/clienttoken' in self.path else pb((1, pb((1, USER), (2, 'invented'), (4, 3600)))))
        super().do_POST()


class Web(Spotify):
    """The lists of check_library.py, and what a sign-in asks for. The dealer has no websocket."""

    def __init__(self, ap, **lists):
        super().__init__(**lists)
        self.RequestHandlerClass, self.ap = WebHandler, ap
        self.address = f'http://127.0.0.1:{self.server_port}'
        threading.Thread(target=self.serve_forever, daemon=True).start()


def prepare(game, ap, web):
    """The addresses, and an account that exists nowhere else."""
    (game / 'access-point.flag').write_text(ap.address)
    (game / 'server.flag').write_text(web.address)
    for old in ('authBlob.json.bak', 'ui-demo.flag', 'state.json', 'command.json'):
        (game / old).unlink(missing_ok=True)
    (game / 'authBlob.json').write_text(json.dumps(dict(username=USER, authData=base64.b64encode(SECRET).decode(), authType=1)))


def settings(fat=False):
    """No name can be looked up from the emulator, whatever the program asks for."""
    return psp.settings(True, fat) + 'InfrastructureAutoDNS = False\nPrimaryDNSServer = 127.0.0.1\nSecondaryDNSServer = 127.0.0.1\n'


def alone():
    """A network without any way out, for this process and those it starts. Before any thread."""
    if [n for _, n in socket.if_nameindex()] == ['lo']:
        return
    uid, gid = os.getuid(), os.getgid()
    try:
        os.unshare(os.CLONE_NEWUSER | os.CLONE_NEWNET)
    except OSError as e:
        sys.exit(f'This system gives no network of their own to a player and its invented Spotify ({e}): nothing was started.')
    for file, text in ('setgroups', 'deny'), ('uid_map', f'{uid} {uid} 1'), ('gid_map', f'{gid} {gid} 1'):
        Path(f'/proc/self/{file}').write_text(text)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        fcntl.ioctl(s, 0x8914, struct.pack('16sH14x', b'lo', 0x41))     # SIOCSIFFLAGS: up, running


def start(app, ap, web, seconds, fat=False, extra=()):
    """The player on its memory stick, signed in to these two. Returns the process and its folder."""
    game = psp.install(psp.ROOT / 'build/dev/EBOOT.PBP', app)
    prepare(game, ap, web)
    config = Path(app) / 'network.ini'
    config.write_text(settings(fat))
    with open(Path(app) / 'emulator.log', 'w') as log:
        return subprocess.Popen([*psp.arguments(app, seconds, 5 * seconds), '--realtime', f'--appendconfig={config}', *extra, str(game / 'EBOOT.PBP')],
                                stdout=log, stderr=subprocess.STDOUT), game


def main():
    alone()
    ap = AccessPoint()
    child, game = start(sys.argv[1], ap, Web(ap), 3600)
    print(f'The player runs for an hour, or until Ctrl-C. From another terminal: PSP_APP={game} python3 tools/pspctl.py play --index 0')
    try:
        child.wait()
    except KeyboardInterrupt:
        child.terminate()


if __name__ == '__main__':
    main()
