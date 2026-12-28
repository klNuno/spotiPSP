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
        self.asked, self.lose, self.slow, self.shut = Counter(), [], 0, False      # shut: the library does not come
        self.recent = None                                      # (address, milliseconds)
        self.written, self.refuse, self.stale = [], 0, None     # stale: the liked songs as a list asked for just after still has them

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
        if '/rootlist' in path and not s.shut:
            ids = [f'spotify:playlist:{base62(9 * 62 ** 20 + i)}' for i in range(len(s.lists))]
            items = [(3, pb((1, u))) for u in ids]
            meta = [(4, pb((2, pb((1, f'List {n}'))), (3, len(songs)))) for n, songs in s.lists.items()]
            return self.answer(pb((5, pb(*items, *meta))))
        if '/recently-played' in path and s.recent:
            return self.answer(json.dumps({'playContexts': [{'uri': u, 'lastPlayedTime': t, 'lastPlayedTrackUri': song(1)} for u, t in s.recent]}).encode())
        if '/playlist/v2/playlist/08' in path:
            return self.answer(pb((2, 4), (3, pb((1, 'Mix of the week'), (3, bytes.fromhex('ab67706c0000da84') + bytes(11) + bytes([4])))), (5, pb(*[(3, pb((1, song(n)))) for n in range(3000, 3004)]))))
        if '/playlist/v2/playlist/07' in path:
            return self.answer(b'', 404)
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
            liked = s.liked if s.stale is None else s.stale
            part = liked[at:at + 200]
            more = [(2, f'page{at + 200}')] if at + 200 < len(liked) else []
            return self.answer(pb(*[(1, pb((1, song(n)), (2, 1700000000 - n))) for n in part], *more))
        if '/collection/v2/write' in self.path:
            time.sleep(s.slow)
            uri, on = re.search(rb'spotify:track:\w{22}', body)[0].decode(), not body.endswith(b'\x18\x01')
            s.written.append((number(uri), on, self.headers['Content-Type'], body))
            if s.refuse:
                s.refuse -= 1
                return self.answer(b'', 500)
            s.liked = [n for n in s.liked if n != number(uri)]
            if on:
                s.liked.insert(0, number(uri))
            return self.answer(b'')
        if '/extended-metadata' in self.path:
            wanted = re.findall(rb'spotify:track:\w{22}', body)
            if s.lose and song(s.lose[0]).encode() in wanted:
                s.lose.pop()
                return self.answer(b'', 503)
            entities = []
            for uri in re.findall(rb'spotify:(?:album|artist):\w{22}', body):
                n, album = int(uri[-2:]), b':album:' in uri
                cover = (17, pb((1, pb((1, bytes.fromhex('ab67616d00001e02') + bytes(11) + bytes([n])), (2, 0)))))
                fields = [(2, f'Album {n}'), (3, pb((1, gid(n)), (2, 'Ivo Lind'))), (4, 1), *[(11, pb((3, pb((1, gid(7 * 62 ** 20 + i)))))) for i in range(3)]] if album else [(2, f'Artist {n}'), (3, 50)]
                entities.append((3, pb((2, uri), (3, pb((2, pb(*fields, cover)))))))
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


def likes():
    """The heart of a song: from its menu, from the player, refused, and in a list Spotify has not brought up to date."""
    from check_ui import capture, command, go, press, state, uris, wait_for
    spotify = Spotify(liked=250)
    threading.Thread(target=spotify.serve_forever, daemon=True).start()
    child = begin(spotify)

    def menu(what):
        s = press('triangle', lambda s: s['choices'])
        while s['choices'][s['choice']] != what:
            s = press('down')
        return press('cross', lambda s: not s['choices'])

    def sent(count):
        until = time.monotonic() + 10
        while len(spotify.written) < count and time.monotonic() < until:
            time.sleep(.05)
        return [(n, on) for n, on, *_ in spotify.written]

    try:
        wait_for(lambda s: s['tiles'] == 3, 15)
        s = wait_for(lambda s: s['liked'] == 250, 20)
        check(s['is_library'], 'the hearts are known without opening Liked Songs')
        press('right')
        press('cross', lambda s: s['page'] == 'List one')
        wait_for(lambda s: s['titled'] == 6, 10)
        press('down')
        menu('Like this song')
        check(sent(1) == [(1001, True)], f'a heart from the menu of a song ({sent(1)})')
        kind, body = spotify.written[0][2:]
        fields = pb((1, 'demo'), (2, 'collection'))
        check(kind == 'application/vnd.collection-v2.spotify.proto' and body.startswith(fields), 'asked for as the official program does')
        s = wait_for(lambda s: s['selected_liked'], 5)
        capture('liked-row')
        # The list was asked for before Spotify brought it up to date.
        spotify.stale = list(range(250))
        go('library')
        press('cross', lambda s: s['page'] == 'Liked Songs')
        s = wait_for(lambda s: s['rows'] == 251 and not s['busy'], 20)
        check(uris(s)[0] == song(1001), 'it is the first of Liked Songs')
        # Out again, from the list itself: the row under the thumb leaves.
        menu('Unlike this song')
        s = wait_for(lambda s: s['rows'] == 250, 10)
        check(sent(2)[-1] == (1001, False) and s['liked'] == 250 and uris(s)[0] == song(0), 'and out of it again')
        # Up in the player, twice, faster than the answers.
        spotify.slow = .5
        command('song', value=song(1003).rsplit(':', 1)[1])
        press('select', lambda s: s['player_open'])
        s = press('up')
        check(s['playing_liked'] and not s['lyrics_open'], 'Up in the player: the heart is full before the answer')
        capture('player-liked')
        s = press('up')
        check(not s['playing_liked'], 'and empty again')
        check(sent(4)[2:] == [(1003, True), (1003, False)], f'both presses reach Spotify, in order ({sent(4)[2:]})')
        spotify.slow = 0
        spotify.refuse = 1
        press('up')
        s = wait_for(lambda s: not s['playing_liked'] and 'not added' in s['said'], 10)
        capture('like-refused')
        check(s['liked'] == 250, f"a heart Spotify refuses is taken back, and said ({s['said']})")
        press('up')
        sent(6)
        wait_for(lambda s: s['liked'] == 251, 5)
    finally:
        end(child)
    spotify.stale = None
    child = begin(spotify)
    try:
        wait_for(lambda s: s['tiles'] == 3, 15)
        spotify.slow = 2
        s = tap('cross', lambda s: s['rows'] >= 200)
        check(s['rows'] == 251 and uris(s)[0] == song(1003), f"the memory stick has the change after a restart ({s['rows']} songs)")
    finally:
        end(child)


def moves():
    """Songs of the queue that change places, or leave it."""
    from check_ui import capture, command, go, press, state, wait_for
    spotify = Spotify(short=30)
    threading.Thread(target=spotify.serve_forever, daemon=True).start()
    child = begin(spotify)

    def order():
        return [number(u) - 1000 for u in state()['queue']][:9]

    def menu(what):
        s = press('triangle', lambda s: s['choices'])
        while s['choices'][s['choice']] != what:
            s = press('down')
        return press('cross', lambda s: not s['choices'])

    try:
        wait_for(lambda s: s['tiles'] == 3, 15)
        press('right')
        press('cross', lambda s: s['page'] == 'List one')
        wait_for(lambda s: s['titled'] == 30, 10)
        press('cross')
        command('song', value=song(1001).rsplit(':', 1)[1])
        s = go('queue')
        check(s['selected'] == 1 and order() == list(range(9)), f'the queue as the list has it ({order()})')
        s = press('triangle', lambda s: s['choices'])
        check('Move' not in s['choices'] and 'Add to queue' not in s['choices'], 'the song that plays stays where it is')
        press('circle', lambda s: not s['choices'])
        for _ in range(4):
            press('down')
        menu('Move')
        capture('queue-move')
        s = press('up')
        check(s['carrying'] and s['selected'] == 4 and order() == [0, 1, 2, 3, 5, 4, 6, 7, 8], f'it goes up one place ({order()})')
        for _ in range(6):
            s = press('up')
        check(s['selected'] == 2 and order() == [0, 1, 5, 2, 3, 4, 6, 7, 8], f'and no higher than the next one ({order()})')
        s = press('cross', lambda s: not s['carrying'])
        check(s['queue'] == s['queue'] and s['items'][2]['uri'] == song(1005) and s['selected_uri'] == song(1005), 'the page shows the same order, on the same song')
        menu('Remove from queue')
        s = state()
        check(order() == [0, 1, 2, 3, 4, 6, 7, 8, 9] and s['queue_size'] == s['rows'] == 29, f'a song out of the queue ({order()})')
        # Added by hand, then moved: the next one added follows the first.
        go('library')
        press('down')
        press('cross', lambda s: s['page'] == 'List one')
        for _ in range(20):
            press('down')
        for _ in range(2):
            menu('Add to queue')
            press('down')
        check(order() == [0, 1, 20, 21, 2, 3, 4, 6, 7], f'two songs added ({order()})')
        go('queue')
        press('down')
        press('down')
        menu('Move')
        press('down')
        press('down')
        press('cross', lambda s: not s['carrying'])
        check(order() == [0, 1, 20, 2, 3, 21, 4, 6, 7], f'the second one goes further ({order()})')
        go('library')
        press('cross', lambda s: s['page'] == 'List one')
        for _ in range(25):
            press('down')
        menu('Add to queue')
        check(order() == [0, 1, 20, 25, 2, 3, 21, 4, 6], f'a third one comes after the first ({order()})')
        # The song plays while it is held: it can not move any more.
        go('queue')
        press('down')
        menu('Move')
        command('song', value=song(1020).rsplit(':', 1)[1])
        s = press('down')
        check(not s['carrying'] and order() == [0, 1, 20, 25, 2, 3, 21, 4, 6], f'a song that starts to play under the thumb stays ({order()})')
        press('square', lambda s: s['shuffle'])
        press('square', lambda s: not s['shuffle'])
        check(order() == [0, 1, 20, 25, 2, 3, 21, 4, 6], f'shuffle and back: the order he made ({order()})')
    finally:
        end(child)


def home():
    """What was played on another device, first on Home, with what the library does not have."""
    from check_ui import capture, press, state, wait_for
    spotify = Spotify()
    now = int(time.time()) * 1000
    spotify.recent = [('spotify:album:' + base62(5), now), (f'spotify:playlist:{base62(9 * 62 ** 20 + 1)}', now - 1000), ('spotify:artist:' + base62(6), now - 2000),
                      (f'spotify:playlist:{base62(8 * 62 ** 20)}', now - 3000), (f'spotify:playlist:{base62(7 * 62 ** 20)}', now - 3500), ('spotify:show:' + base62(7), now - 4000), ('spotify:user:demo:collection', now - 5000)]
    threading.Thread(target=spotify.serve_forever, daemon=True).start()
    child = begin(spotify)
    want = ['Album 5', 'List two', 'Artist 6', 'Mix of the week', 'Liked Songs', 'List one']
    try:
        s = wait_for(lambda s: s['tiles'] == 6, 25)
        check(s['home'] == want, f"played last, here or elsewhere ({s['home']})")
        time.sleep(1.5)
        capture('home-recent')
        # The choice stayed on the list it was on: the tiles moved, not the thumb.
        check(s['home'][s['tile']] == 'Liked Songs', f"the choice follows its list (tile {s['tile']})")
        press('up')
        press('up')
        s = press('cross', lambda s: s['page'] == 'Album 5')
        check(s['page'] == 'Album 5' and s['rows'] == 3, 'an album opens from Home')
        press('circle', lambda s: s['is_library'])
        press('down')
        press('right')
        s = press('cross', lambda s: s['page'] == 'Mix of the week')
        check(s['rows'] == 4, f"so does a playlist of somebody else ({s['rows']} songs)")
        press('cross')
        s = press('circle', lambda s: s['is_library'])
        want.insert(0, want.pop(3))
        check(s['home'] == want, f"played here, it is the first ({s['home']})")
        gone = spotify.asked[f'/spclient.wg.spotify.com/playlist/v2/playlist/{base62(7 * 62 ** 20)}']
        check(gone == 1, f'one that is gone is asked for once ({gone})')
    finally:
        end(child)
    # The next start, before anything answers.
    spotify.slow = 3
    child = begin(spotify)
    try:
        s = wait_for(lambda s: s['tiles'] == 6, 10)
        check(s['home'] == want, 'the next start shows them from the memory stick')
    finally:
        end(child)


def shut():
    """Liked Songs to its last page, though the library did not come."""
    from check_ui import go, wait_for
    spotify = Spotify()
    spotify.shut = True
    threading.Thread(target=spotify.serve_forever, daemon=True).start()
    child = begin(spotify)
    try:
        go('library')
        s = wait_for(lambda s: s['error'] and s['rows'], 20)
        check(s['rows'] == 1, f"only Liked Songs without the library ({s['error']})")
        tap('cross', lambda s: s['page'] == 'Liked Songs')
        try:
            s = wait_for(lambda s: s['rows'] == 650, 20)
        except TimeoutError:
            from check_ui import state
            s = state()
        check(s['rows'] == 650, f"and all of its songs ({s['rows']} of 650)")
    finally:
        end(child)


def network():
    """Another Wi-Fi chosen from Settings, in the console's own window."""
    from check_ui import APP, command, go, press, setting, state, wait_for
    spotify = Spotify()
    threading.Thread(target=spotify.serve_forever, daemon=True).start()
    child = begin(spotify)
    log = APP / 'spotipsp.log'
    try:
        wait_for(lambda s: s['tiles'] == 3, 15)
        go('settings')
        setting(6)
        joined = log.read_text().count('network connected')
        frames = state()['frames_built']
        command('button', index=psp.BUTTONS['cross'])
        time.sleep(.3)
        command('button', index=0)
        s = wait_for(lambda s: log.read_text().count('network connected') > joined, 25)
        text = log.read_text()
        check('wifi window result=00000000 up=1' in text, 'the window ends connected')
        check((APP / 'wifi.last').exists(), 'the next start joins this network first')
        press('circle')
        go('library')
        press('cross', lambda s: s['rows'] and not s['is_library'])
        check(not state()['error'], 'lists open through the new network')
    finally:
        end(child)


PARTS = {'kept': kept, 'lost': lost, 'queue': queue, 'likes': likes, 'moves': moves, 'home': home, 'shut': shut, 'network': network}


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
    print('PASS library: long lists kept with their order, lost requests, emptied lists, covers once, songs added by hand, moved and removed, hearts, what was played elsewhere')


if __name__ == '__main__':
    main()
