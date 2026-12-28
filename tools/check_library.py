"""Offline: what the interface does with Spotify's own answers, from an invented Spotify on this machine.

Lists longer than a page, kept on the memory stick with their order, a request
lost in the middle of a sort, a list emptied elsewhere, covers fetched once,
and songs put in the queue by hand.

    PPSSPP_HEADLESS=... python3 tools/check_library.py        (needs a dev build and build/demo)
"""
import http.server
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import time
from collections import Counter
from concurrent.futures import ThreadPoolExecutor

import psp

ALPHABET = '0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ'
LIKED = 'spotify:collection:tracks'
WORDS = 'salt paper glass winter orbit harbour canopy tiger lantern meadow copper violet'.split()


def varint(n):
    out = b''
    while n >= 0x80:
        out, n = out + bytes([n & 0x7f | 0x80]), n >> 7
    return out + bytes([n])


def pb(*fields):
    """(number, value): an int, or bytes and text with their length."""
    out = b''
    for number, value in fields:
        if isinstance(value, int):
            out += varint(number << 3) + varint(value)
        else:
            value = value.encode() if isinstance(value, str) else value
            out += varint(number << 3 | 2) + varint(len(value)) + value
    return out


def base62(n):
    out = ''
    while len(out) < 22:
        n, digit = divmod(n, 62)
        out = ALPHABET[digit] + out
    return out


def song(n):
    return f'spotify:track:{base62(7 * 62 ** 20 + n)}'


def number(uri):
    n = 0
    for c in uri.rsplit(':', 1)[1]:
        n = n * 62 + ALPHABET.index(c)
    return n - 7 * 62 ** 20


def name(n):
    """In an order of its own: neither that of the numbers nor its reverse."""
    return f'{WORDS[n * 5 % 12]} {WORDS[n * 7 % 11]} {n * 7919 % 1000:03}'


def gid(n):
    return n.to_bytes(16, 'big')


class Spotify(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, liked=650, short=6):
        super().__init__(('127.0.0.1', 0), Handler)
        self.liked, self.lists = list(range(liked)), {'one': list(range(1000, 1000 + short)), 'two': list(range(2000, 2400))}
        self.asked, self.lose, self.slow = Counter(), [], 0

    def handle_error(self, *_):
        pass


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def answer(self, body, status=200):
        self.send_response(status)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        s = self.server
        path = self.path.partition('?')[0]
        s.asked[path] += 1
        if '/rootlist' in path:
            ids = [f'spotify:playlist:{base62(9 * 62 ** 20 + i)}' for i in range(len(s.lists))]
            items = [(3, pb((1, u))) for u in ids]
            meta = [(4, pb((2, pb((1, f'List {n}'))), (3, len(songs)))) for n, songs in s.lists.items()]
            return self.answer(pb((5, pb(*items, *meta))))
        if m := re.search(r'/playlist/v2/playlist/(\w+)', path):
            time.sleep(s.slow)
            songs = list(s.lists.values())[ALPHABET.index(m[1][-1])]
            return self.answer(pb((5, pb(*[(3, pb((1, song(n)), (2, pb((2, (1700000000 + n) * 1000))))) for n in songs]))))
        if m := re.search(r'/image/(\w+)', path):
            return self.answer((psp.ROOT / f'build/demo/{int(m[1][-2:], 16) % 9}.jpg').read_bytes())
        self.answer(b'', 404)

    def do_POST(self):
        s = self.server
        body = self.rfile.read(int(self.headers['Content-Length'] or 0))
        s.asked[self.path] += 1
        if '/collection/v2/paging' in self.path:
            token = re.search(rb'page(\d+)', body)
            at = int(token[1]) if token else 0
            if at:
                time.sleep(s.slow)
            part = s.liked[at:at + 200]
            more = [(2, f'page{at + 200}')] if at + 200 < len(s.liked) else []
            return self.answer(pb(*[(1, pb((1, song(n)), (2, 1700000000 - n))) for n in part], *more))
        if '/extended-metadata' in self.path:
            wanted = re.findall(rb'spotify:track:\w{22}', body)
            if s.lose and song(s.lose[0]).encode() in wanted:
                s.lose.pop()
                return self.answer(b'', 503)
            entities = []
            for uri in wanted:
                n = number(uri.decode())
                picture = bytes.fromhex('ab67616d00001e02') + bytes(11) + bytes([n % 30])
                album = pb((1, gid(n % 30 + 1)), (2, f'Album {n % 30}'), (17, pb((1, pb((1, picture), (2, 0))))))
                track = pb((2, name(n)), (3, album), (4, pb((1, gid(n % 50 + 1)), (2, f'Artist {n % 50:02}'))), (7, 2 * 180000))
                entities.append((3, pb((2, uri), (3, pb((2, track))))))
            return self.answer(pb((2, pb(*entities))))
        self.answer(b'', 404)

    def log_message(self, *_):
        pass


failures = []


def check(ok, what):
    print('ok  ' if ok else 'FAIL', what, flush=True)
    if not ok:
        failures.append(what)


def begin(server):
    from check_ui import start
    return start('server', fat=True, network=f'http://127.0.0.1:{server.server_port}')


def end(child):
    child.terminate()
    child.wait()


def tap(button, wait):
    """As press() of check_ui, without waiting for the titles."""
    from check_ui import command, wait_for
    command('button', index=psp.BUTTONS[button])
    return wait_for(wait, 10)


def kept():
    """A list longer than a page, its order, and the next start."""
    from check_ui import names, wait_for
    spotify = Spotify()
    spotify.slow = 1.5
    threading.Thread(target=spotify.serve_forever, daemon=True).start()
    child = begin(spotify)
    try:
        wait_for(lambda s: s['tiles'] == 3, 15)
        # Sorted while the other pages are still on their way.
        tap('cross', lambda s: 200 <= s['rows'] < 650)
        tap('square', lambda s: s['choices'])
        tap('down', lambda s: s['choices'][s['choice']] == 'Title')
        s = tap('cross', lambda s: not s['choices'])
        check(s['rows'] < 650 and s['track_sort'] == 1, f"sorted before the last page ({s['rows']} songs)")
        s = wait_for(lambda s: s['rows'] == 650 and not s['busy'], 40)
        want = sorted((name(n) for n in range(650)), key=str.casefold)
        check(names(s) == want[:50], 'Liked Songs sorted by title, pages that came after included')
    finally:
        end(child)
    pages = spotify.asked['/spclient.wg.spotify.com/collection/v2/paging']
    child = begin(spotify)
    try:
        wait_for(lambda s: s['tiles'] == 3, 15)
        s = tap('cross', lambda s: s['rows'] == 650)
        check(spotify.asked['/spclient.wg.spotify.com/collection/v2/paging'] < 2 * pages, f"after a restart the list is on screen before Spotify answers ({s['rows']} songs)")
        s = wait_for(lambda s: not s['busy'], 30)
        check(s['track_sort'] == 1 and names(s) == want[:50], 'and in the order he chose')
    finally:
        end(child)


def lost():
    """A request that fails in the middle of a sort, and a list emptied elsewhere."""
    from check_ui import go, names, press, sort, state, wait_for
    spotify = Spotify()
    threading.Thread(target=spotify.serve_forever, daemon=True).start()
    child = begin(spotify)
    try:
        wait_for(lambda s: s['tiles'] == 3, 15)
        press('down')
        spotify.lose = [2399, 2399]             # while it is read, then while it is sorted
        s = press('cross', lambda s: s['page'] == 'List two')
        sort('Title')
        try:
            s = wait_for(lambda s: not s['busy'], 15)
        except TimeoutError:
            s = state()
        check(s['titled'] == 400 and names(s) == sorted((name(n) for n in range(2000, 2400)), key=str.casefold)[:50],
              f"a sort goes to its end after a lost request ({s['titled']} titles of 400)")
        press('circle', lambda s: s['is_library'])
        # Every small cover once, whatever the way it came.
        time.sleep(1)
        images = Counter({k: v for k, v in spotify.asked.items() if '/image/' in k})
        s = state()
        check(images and max(images.values()) == 1 and s['covers_placed'] <= len(images), f"{len(images)} covers, {sum(images.values())} requests, {s['covers_placed']} placed")
        go('library')
        s = press('down')
        s = press('cross', lambda s: s['page'] == 'List one')
        check(s['rows'] == 6, 'a short list')
        spotify.lists['one'] = []
    finally:
        end(child)
    child = begin(spotify)
    try:
        wait_for(lambda s: s['tiles'] == 3, 15)
        press('right')
        press('cross', lambda s: s['page'] == 'List one')
        wait_for(lambda s: s['rows'] == 0, 10)
        press('circle', lambda s: s['is_library'])
    finally:
        end(child)
    child = begin(spotify)
    try:
        wait_for(lambda s: s['tiles'] == 3, 15)
        press('right')
        # Opened from the memory stick, long before Spotify answers.
        spotify.slow = 1
        tap('cross', lambda s: s['page'] == 'List one')
        rows, until = set(), time.monotonic() + 2
        while time.monotonic() < until:
            s = state()
            if s['page'] == 'List one':
                rows.add(s['rows'])
        check(rows == {0}, f'a list emptied elsewhere stays empty ({rows})')
    finally:
        end(child)


def queue():
    """Songs put in the queue by hand, and the way back from it."""
    from check_ui import command, go, press, state, wait_for
    spotify = Spotify()
    threading.Thread(target=spotify.serve_forever, daemon=True).start()
    child = begin(spotify)

    def heard(n):
        command('song', value=song(n).rsplit(':', 1)[1])

    def add():
        s = press('triangle', lambda s: s['choices'])
        assert s['choices'][0] == 'Add to queue', s['choices']
        press('cross', lambda s: not s['choices'])
        return [number(u) for u in state()['queue']]

    try:
        wait_for(lambda s: s['tiles'] == 3, 15)
        press('right')
        press('cross', lambda s: s['page'] == 'List one')
        wait_for(lambda s: s['titled'] == 6, 10)
        press('cross')
        heard(1000)
        # The song at row 4 is asked for; the old one is still heard.
        for _ in range(3):
            press('down')
        press('cross')
        press('down')
        got = add()
        check(got == [1000, 1001, 1002, 1003, 1004, 1004, 1005], f'a song added while another loads comes after the one that loads ({got})')
        heard(1003)
        press('up', lambda s: s['selected'] == 3)
        press('up')
        got = add()
        check(got == [1000, 1001, 1002, 1003, 1004, 1002, 1004, 1005], f'a second one comes after the first ({got})')
        heard(1004)
        press('up')
        got = add()
        check(got == [1000, 1001, 1002, 1003, 1004, 1002, 1001, 1004, 1005], f'and a third after both, once the first plays ({got})')
        # Back from an album opened out of the queue.
        go('queue')
        s = press('triangle', lambda s: s['choices'])
        while s['choices'][s['choice']] != 'Go to album':
            s = press('down')
        press('cross', lambda s: s['page'].startswith('Album'))
        s = press('circle', lambda s: not s['page'].startswith('Album'))
        check(s['page'] == 'Queue' and not s['is_library'] and s['rows'] == 9, f"Circle goes back to the queue ({s['page']})")
    finally:
        end(child)


PARTS = {'kept': kept, 'lost': lost, 'queue': queue}


def main():
    if len(sys.argv) > 1:
        PARTS[sys.argv[1]]()
        raise SystemExit(bool(failures))

    def part(which):
        stick = psp.ROOT / f'build/run-library-{which}'
        shutil.rmtree(stick, ignore_errors=True)
        return subprocess.run([sys.executable, __file__, which], env={**os.environ, 'UI_STICK': str(stick)}, capture_output=True, text=True)

    with ThreadPoolExecutor(len(PARTS)) as pool:
        results = list(pool.map(part, PARTS))
    for r in results:
        print(r.stdout, r.stderr[-1500:], sep='', end='')
    if any(r.returncode for r in results):
        raise SystemExit('FAIL library')
    print('PASS library: long lists kept with their order, lost requests, emptied lists, covers once, songs added by hand')


if __name__ == '__main__':
    main()
