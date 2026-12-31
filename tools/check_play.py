"""Offline: plays songs from the invented access point and listens to what comes out.

Every song has a note of its own and a second one that rises all along
(tools/make_audio.py): the recorded sound alone says which song is heard, where
in it, how loud, and whether a sample is missing.

    python3 tools/make_audio.py build/radio --radio       (once: numpy, ffmpeg)
    PPSSPP_HEADLESS=... uv run --with numpy --with cryptography tools/check_play.py      (needs a dev build and build/demo)

[parts] picks some, --console 1000 or 3000 one of them, --long plays 15 minutes in one go,
or as many as it is told (at least 12: the heap is compared with 12 rounds before).
"""
import argparse
import functools
import json
import os
import shutil
import struct
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

import psp

RATE = 44100
NOTE, APART, RISE, SLOPE = 6000, 200, 9000, 20      # as in make_audio.py
WINDOW = 4096


class Sound:
    """The WAV that the emulator writes: its length is the console's clock."""

    def __init__(self, path):
        self.path = path

    def now(self):
        """In samples, since the console started."""
        try:
            return max(0, self.path.stat().st_size - 44) // 4
        except FileNotFoundError:
            return 0

    def read(self, start, count):
        with open(self.path, 'rb') as f:
            f.seek(44 + max(0, int(start)) * 4)
            return np.frombuffer(f.read(int(count) * 4), '<i2').reshape(-1, 2).astype(float)

    def hear(self, at=None):
        """(which file of make_audio.py, second in it, loudness) around a sample, the last ones by default. None: silence."""
        at = self.now() - WINDOW // 2 if at is None else at
        x = self.read(at - WINDOW // 2, WINDOW)
        if len(x) < WINDOW or np.abs(x).max() < 50:
            return None
        spectrum = np.abs(np.fft.rfft(x.mean(1) * np.hanning(WINDOW))) / WINDOW * 4 / 32767

        def peak(low, high):
            a, b = int(low * WINDOW / RATE), int(high * WINDOW / RATE)
            i = a + int(np.argmax(spectrum[a:b]))
            left, top, right = np.log(spectrum[i - 1:i + 2] + 1e-12)
            return (i + (left - right) / (2 * (left - 2 * top + right))) * RATE / WINDOW, spectrum[i]
        note, loud = peak(NOTE - 100, NOTE + 13.5 * APART)
        rise, second = peak(RISE - 50, RISE + 181 * SLOPE)
        if loud < .01 or second < .005 or abs(note - NOTE - APART * round((note - NOTE) / APART)) > 25:
            return None
        return round((note - NOTE) / APART), (rise - RISE) / SLOPE, loud / .18

    def holes(self, start, end):
        """Silences between two samples: [(where, seconds)]."""
        quiet = np.abs(self.read(start, end - start)).max(1) < 8
        edges = np.flatnonzero(np.diff(np.concatenate([[0], quiet, [0]]).astype(int)))
        return [(int(start + a), (b - a) / RATE) for a, b in edges.reshape(-1, 2) if b - a > 64]


@functools.cache
def reference(k, rate):
    """The same file through another decoder."""
    from access_point import RADIO
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', RADIO / f'{k}-{rate}.ogg', '-t', '200', '-f', 's16le', '-'], capture_output=True, check=True).stdout
    return np.frombuffer(raw, '<i2').reshape(-1, 2)


def place(got, want, near):
    """Where the sound `got` begins in the song `want`, not far from a sample of it."""
    first = max(0, near - RATE // 2)
    want = want[first:near + RATE // 2 + len(got)].astype(float)
    n = 1 << (len(got) + len(want)).bit_length()
    match = np.fft.irfft(np.fft.rfft(want.mean(1), n) * np.conj(np.fft.rfft(got.mean(1), n)), n)
    return first + int(np.argmax(match[:len(want) - len(got) + 1]))


failures = []


def check(ok, what):
    print('ok  ' if ok else 'FAIL', what, flush=True)
    if not ok:
        failures.append(what)
    return ok


class Console:
    """A PSP that plays, its invented Spotify, and an ear."""

    def __init__(self, seconds=100, refuse_login=False, plan='premium', **lists):
        from access_point import AccessPoint, Web, start
        self.fat = os.environ['PLAY_CONSOLE'] == '1000'
        self.stick = Path(os.environ['PLAY_STICK'])
        self.ap = AccessPoint()
        self.ap.refuse_login, self.ap.plan = refuse_login, plan
        self.web = Web(self.ap, **lists)
        self.sound = Sound(self.stick / 'sound.wav')
        self.began = time.monotonic()
        self.child, self.game = start(self.stick, self.ap, self.web, seconds, self.fat, [f'--dump-audio={self.sound.path}'])
        import pspctl
        self.pspctl = pspctl

    def __enter__(self):
        if self.ap.refuse_login:
            s = self.until(lambda s: s['status'] == -3, 30)
            check(s.get('status') == -3, 'an account that Spotify refuses: the screen says so')
            self.ap.refuse_login = False
            return self
        s = self.until(lambda s: s['status'] == 3 and 'pcm_bytes' in s and s['tiles'], 30)
        check(s.get('status') == 3 and 'pcm_bytes' in s and self.ap.logins == 1, f'an invented account signs in ({time.monotonic() - self.began:.1f} s after the start)')
        return self

    def __exit__(self, kind, error, _):
        self.child.terminate()
        self.child.wait()
        if error:
            check(False, f'{kind.__name__}: {error}')
        return True

    def state(self):
        try:
            return self.pspctl.state()
        except RuntimeError:
            assert self.child.poll() is None, 'the program stopped'
            return {}

    def clock(self):
        """Seconds of the console, which runs slower than ours on a busy machine."""
        return self.sound.now() / RATE

    def patience(self, seconds):
        """Tells whether that much of the console's time is over (five times that of ours if it stands still)."""
        end, limit = self.clock() + seconds, time.monotonic() + 5 * seconds
        return lambda: self.clock() > end or time.monotonic() > limit

    def wait(self, seconds):
        over = self.patience(seconds)
        while not over():
            assert self.child.poll() is None, 'the program stopped'
            time.sleep(.02)

    def until(self, wanted, seconds):
        """The state once it is as wanted, or the last one."""
        over = self.patience(seconds)
        while True:
            s = self.state()
            if (s and wanted(s)) or over():
                return s
            assert self.child.poll() is None, 'the program stopped'
            time.sleep(.03)

    def do(self, action, index=0, value=''):
        return self.pspctl.command(action, value, index)

    def press(self, button):
        return self.do('button', psp.BUTTONS[button])

    def list(self, row):
        """Opens a list of the library."""
        self.do('library')
        self.until(lambda s: s['is_library'] and s['rows'] == 3, 10)
        self.do('open', row)
        return self.until(lambda s: not s['is_library'] and s['rows'] and not s['busy'], 30)

    def hears(self, n, what, within=5, at=None, by=1.5):
        """Waits for song n in the sound, at about a second of it. Returns the sample where it was heard."""
        k, start, over, heard = self.ap.song(n).audio, self.sound.now(), self.patience(within), None
        while not over():
            now = self.sound.now() - WINDOW // 2
            heard = self.sound.hear(now)
            if heard and heard[0] == k and (at is None or -.3 < heard[1] - at < by + (now - start) / RATE):
                check(True, f'{what} ({max(0, now - start) / RATE:.1f} s later)')
                return now
            time.sleep(.03)
        s = self.state()
        check(False, f"{what}: heard {heard and tuple(round(float(x), 2) for x in heard)}, wanted {k}{'' if at is None else f' at {at} s'}, "
                     f"the screen says '{s.get('title')}' {s.get('position_ms')} paused={s.get('paused')} loading={s.get('loading')} '{s.get('playback_error')}'")
        return self.sound.now()

    def quiet(self, seconds=.5):
        """Whether nothing is heard now."""
        self.wait(seconds)
        now = self.sound.now()
        return bool(np.abs(self.sound.read(now - RATE // 5, RATE // 5)).max() < 8)


    def play(self, row, n, what, within=5, **more):
        self.do('play', row)
        return self.hears(n, what, within, at=0, **more)

    def exact(self, what, start, *songs, seconds=1):
        """The samples heard since `start` are those of these songs, one after the other, none missing and none added."""
        # Clear of the block that fades in, where a jump lands.
        start, over = start + WINDOW, self.patience(seconds + 5)
        while self.sound.now() < start + seconds * RATE and not over():
            time.sleep(.05)
        from access_point import level
        got = self.sound.read(start, seconds * RATE)
        # Of the chunks: the player keeps the keys it was given, and may ask for none.
        rates = {n: rate for n, rate, *_ in list(self.ap.chunks)}
        files = [(self.ap.song(n).audio, rates.get(self.ap.song(n).instead or n)) for n in songs]
        heard = self.sound.hear(start + WINDOW)
        if not heard or None in [r for _, r in files]:
            return check(False, f'{what}: heard {heard}, files asked {rates}')
        at = place(got[:RATE // 4], reference(*files[0]), int(heard[1] * RATE) - WINDOW)
        want = np.concatenate([reference(k, rate)[at * (i == 0):][:len(got)] * level(k) for i, (k, rate) in enumerate(files)])[:len(got)]
        blocks = min(len(got), len(want)) // 1024
        got, want = (x[:blocks * 1024].reshape(blocks, -1) for x in (got, want))
        ratio = 10 * np.log10((want ** 2).sum(1) / np.maximum(1, ((got - want) ** 2).sum(1)))
        wrong = np.flatnonzero(ratio < 40)
        check(not len(wrong), f'{what}: {blocks * 1024 / RATE:.1f} s, ' + (
            f'sample for sample ({ratio.min():.0f} dB above what differs)' if not len(wrong) else
            f'{len(wrong)} blocks of {blocks} differ from {files}, from {wrong[0] * 1024 / RATE:.2f} s ({ratio[wrong[0]]:.0f} dB)'))

    def goes_on(self, what, start, seconds, allowed=0):
        """The song plays on, and only silence came between: nothing of it is lost."""
        start, end = start + WINDOW, start + seconds * RATE
        while self.sound.now() < end + WINDOW:
            assert self.child.poll() is None, 'the program stopped'
            time.sleep(.05)
        first, last, holes = self.sound.hear(start), self.sound.hear(end), self.sound.holes(start, end)
        silent = sum(s for _, s in holes)
        ok = first and last and first[0] == last[0] and abs(last[1] - first[1] - (end - start) / RATE + silent) < .1 and silent <= allowed
        check(ok, f'{what}: ' + (f'{silent:.1f} s of silence in {seconds} s, then the right place' if silent else f'{seconds} s without a hole') if ok else
              f'{what}: from {first} to {last} in {seconds} s, {silent:.1f} s of them silent in {len(holes)} holes')

    def smooth(self, what, start, end=None, allowed=0):
        """No silence between two samples."""
        start += WINDOW
        holes = self.sound.holes(start, end or self.sound.now())
        total = sum(s for _, s in holes)
        check(total <= allowed, f'{what}: ' + (f'{len(holes)} holes, {total:.2f} s in all, the first after {(holes[0][0] - start) / RATE:.2f} s' if holes else 'no hole'))

    def agrees(self, n):
        """The screen names the song that is heard, and where in it."""
        s, heard = self.do('row'), self.sound.hear() or (-1, -9, 0)
        check(number(s['uri']) == n and heard[0] == self.ap.song(n).audio and abs(s['position_ms'] / 1000 - heard[1]) < .4,
              f"the screen shows what the ear hears ({s['title']}, {s['position_ms'] / 1000:.1f} and {heard[1]:.1f} s)")
        return s

    def error(self, text, within=10):
        s = self.until(lambda s: text in s['playback_error'], within)
        check(text in s['playback_error'], f"the screen says '{s['playback_error']}'" + ('' if text in s['playback_error'] else f", wanted '{text}'"))


def start():
    """A song: its samples, its loudness, pause, jumps, and what Spotify is told."""
    with Console() as c:
        c.list(1)
        now = c.play(0, 1000, 'a song starts')
        c.exact('it is the file', now, 1000, seconds=3)
        c.agrees(1000)
        c.press('start')
        check(c.quiet(), 'a pause is silent')
        before = c.do('row', 0)['position_ms']
        c.wait(1.5)
        c.press('start')
        c.hears(1000, 'it goes on from there', at=before / 1000 - .2, by=.6)
        for to in 90, 10, 170:
            c.do('seek_to', to * 1000)
            now = c.hears(1000, f'a jump to {to} s', at=to)
            c.exact('the right samples after it', now, 1000)
        c.press('start')
        c.quiet()
        c.do('seek_to', 60000)
        check(c.quiet(1), 'a jump while paused is silent')
        c.press('start')
        now = c.hears(1000, 'and heard afterwards', at=60)
        s = c.until(lambda s: c.ap.told['status'] == 1, 3)
        check(c.ap.told['active'] and c.ap.told['songs'] == list(range(1000, 1006)) and c.ap.told['index'] == 0 and abs(c.ap.told['position'] - 60000) < 5000,
              f"the account is told the queue and the place in it ({c.ap.told['index']}, {c.ap.told['position']} ms)")
        for row in 1, 3:
            now = c.play(row, 1000 + row, 'another song')
            c.exact('as loud as Spotify measured it', now, 1000 + row)
        check(c.state()['underruns'] == 0, 'no gap was counted')


def queue():
    """Next, previous, a burst of skips, the passage from a song to the next, the end."""
    with Console() as c:
        c.list(1)
        c.play(0, 1000, 'a song starts')
        c.press('r')
        c.hears(1001, 'R: the next one', at=0)
        c.press('r')
        c.hears(1002, 'R again', at=0)
        c.press('l')
        c.hears(1001, 'L: the one before', at=0)
        c.wait(4)
        c.press('l')
        c.hears(1001, 'L after four seconds: its start', at=0)
        keys = len(c.ap.keys)
        for _ in range(3):
            c.press('r')
        c.hears(1004, 'three skips in a row', at=0)
        # A song may be prepared between two presses, and the one after them is.
        asked = [n for n, _ in list(c.ap.keys)[keys:] if n < 1005]
        check(len(asked) <= 2, f'they cost the keys of {asked}')
        c.do('seek_to', 176000)
        now = c.hears(1004, 'near the end', at=176, by=2)
        c.exact('the next one follows', now, 1004, 1005, seconds=7)
        check(c.agrees(1005)['queue_at'] == 5, 'and the queue too')
        c.do('seek_to', 177000)
        c.hears(1005, 'near the end of the queue', at=177, by=2)
        s = c.until(lambda s: s['paused'], 6)
        check(s['paused'] and c.quiet() and not s['playback_error'], 'the queue ends in silence, paused')
        end = c.sound.holes(c.sound.now() - 3 * RATE, c.sound.now())[-1][0]
        k, at, _ = c.sound.hear(end - 6000)
        check(k == 1005 % 12 and at > 179.5, f'its last song was heard to the end ({at:.2f} s)')
        c.press('start')
        c.hears(1000, 'Start plays it again from the first', at=0)
        c.play(3, 1003, 'the fourth song of the list')
        c.press('l')
        c.wait(1)
        heard = c.sound.hear()
        check(heard and heard[0] == 1002 % 12, 'L goes to the third')
        # Faster than the titles: the player counts from the song it is on.
        c.wait(3)
        for keys, song in (('rl', 1002), ('rll', 1001), ('lr', 1001), ('lrr', 1002), ('ll', 1000)):
            for key in keys:
                c.press(key)
            c.wait(1.5)
            heard = c.sound.hear()
            check(heard and heard[0] == song % 12 and c.state()['queue_at'] == song - 1000, f'{" ".join(keys.upper())} at once: song {song}')
        check(c.state()['underruns'] == 0, 'no gap was counted')


def modes():
    """Repeat and shuffle, with the buttons of the player."""
    with Console() as c:
        c.list(1)
        c.play(4, 1004, 'a song starts')
        c.press('select')

        def near(n, at=177):
            c.do('seek_to', at * 1000)
            return c.hears(n, 'near its end', at=at, by=2)
        c.press('triangle')
        c.press('triangle')
        s = c.until(lambda s: s['repeat'] == 2, 2)
        check(s['repeat'] == 2, 'Triangle twice: repeat this song')
        c.exact('it starts again', near(1004), 1004, 1004, seconds=5)
        c.press('r')
        c.hears(1005, 'R leaves it all the same', at=0)
        c.press('triangle')
        c.press('triangle')
        s = c.until(lambda s: s['repeat'] == 1, 2)
        check(s['repeat'] == 1, 'repeat the queue')
        c.exact('the first follows the last', near(1005), 1005, 1000, seconds=5)
        c.press('triangle')
        c.press('triangle')
        s = c.press('square')
        s = c.until(lambda s: s['shuffle'], 2)
        mixed = [number(u) for u in s['queue']]
        check(sorted(mixed) == list(range(1000, 1006)) and mixed[0] == 1000 and s['queue_at'] == 0, f'Square: shuffled, the song that plays first ({mixed})')
        c.exact('the music goes on', c.sound.now(), 1000)
        for n in mixed[1:3]:
            c.press('r')
            c.hears(n, 'the next one of that order', at=0)
        c.exact('and so does the passage', near(mixed[2]), mixed[2], mixed[3], seconds=5)
        s = c.press('square')
        s = c.until(lambda s: not s['shuffle'], 2)
        check([number(u) for u in s['queue']] == list(range(1000, 1006)) and s['queue_at'] == mixed[3] - 1000, 'Square again: the order of the list, at the same song')
        check(c.state()['underruns'] == 0, 'no gap was counted')


def reach(c, key, wanted, button):
    """Presses until the state is as wanted: one press shows in it a frame after it is taken."""
    for _ in range(12):
        before = c.state()[key]
        if before == wanted:
            return
        c.press(button(before) if callable(button) else button)
        c.until(lambda s: s[key] != before, 2)
    raise RuntimeError(f'{key} is {c.state()[key]}, never {wanted}')


def setting(c, row):
    """Opens Settings on a line, with the buttons."""
    if c.state()['section'] != 4:
        reach(c, 'menu_open', True, 'left')
        reach(c, 'menu', 4, 'down')
        reach(c, 'section', 4, 'cross')
    reach(c, 'setting', row, lambda at: 'down' if at < row else 'up')


def timer(c, choice):
    """Sets the sleep timer: 0 is Off, 5 the end of the playlist."""
    setting(c, 3)
    c.press('cross')
    c.until(lambda s: s['choices'], 2)
    reach(c, 'choice', choice, lambda at: 'down' if at < choice else 'up')
    reach(c, 'choices', [], 'cross')
    return c.state()


def bedtime():
    """The sleep timer at the end of a list, whatever repeats."""
    from access_point import REPEAT
    with Console() as c:
        def repeat(mode):
            reach(c, 'player_open', True, 'select')
            reach(c, 'repeat', mode, 'triangle')
            reach(c, 'player_open', False, 'select')

        def near(n):
            c.do('seek_to', 177000)
            return c.hears(n, 'near its end', at=177, by=2)

        def over(what, mode):
            s = c.until(lambda s: s['paused'], 6)
            check(s['paused'] and c.quiet() and not s['playback_error'], what)
            s = c.until(lambda s: not s['sleep_timer'], 1)
            check(s['sleep_timer'] == 0 and s['repeat'] == mode, 'the timer is spent, and what he repeats is as he left it')
        c.list(1)
        c.play(4, 1004, 'the last song but one')
        repeat(2)
        check(timer(c, 5)['sleep_timer'] == -1, 'the timer, with this song on repeat')
        near(1004)
        c.hears(1005, 'the last one follows all the same', at=0)
        near(1005)
        over('and there the music stops', 2)
        c.press('start')
        c.hears(1000, 'Start plays the list again', at=0)
        c.exact('that song repeats once more', near(1000), 1000, 1000, seconds=5)
        repeat(1)
        c.list(1)
        c.play(5, 1005, 'the last song, in a list on repeat')
        timer(c, 5)
        timer(c, 0)
        c.exact('the timer put off again: the first follows the last', near(1005), 1005, 1000, seconds=5)
        c.list(1)
        c.play(5, 1005, 'the last song again')
        timer(c, 5)
        near(1005)
        over('with the timer the music stops there', 1)
        repeat(0)
        c.list(1)
        c.play(5, 1005, 'the last song, nothing on repeat here')
        c.ap.phone(REPEAT, repeat=True)
        c.exact('a phone puts it on repeat', near(1005), 1005, 1005, seconds=5)
        timer(c, 5)
        c.ap.phone(REPEAT, repeat=True)
        near(1005)
        over('the timer stops it all the same', 0)
        check(c.state()['underruns'] == 0, 'no gap was counted')


def tones():
    """The equalizer on the console's own sound: what it raises, and what it leaves alone."""
    with Console() as c:
        def loud(levels):
            reach(c, 'tones', levels, 'square')
            c.wait(1)
            return c.sound.hear()[2]
        c.list(1)
        c.play(0, 1000, 'a song starts')
        setting(c, 2)
        reach(c, 'tuning', True, 'cross')
        flat = loud([0] * 5)
        bass = loud([6, 3, 0, 0, 0])
        check(abs(bass / flat - 1) < .02, f'more bass leaves a high note as loud as it was ({20 * np.log10(bass / flat):+.2f} dB)')
        treble = loud([0, 0, 0, 3, 6])
        check(1.15 < treble / flat < 1.23, f'more treble raises it as the curve says, 1.5 dB at 6,800 Hz ({20 * np.log10(treble / flat):+.2f} dB)')
        loud([0] * 5)
        c.exact('none again: the sound untouched', c.sound.now(), 1000)
        loud([6, 3, 0, 0, 0])
        reach(c, 'tuning', False, 'circle')
        c.press('r')
        now = c.hears(1001, 'a curve does not hold a skip back', at=0)
        c.wait(2)
        c.smooth('and leaves no hole', now)


def files():
    """The three qualities, and songs that lack something."""
    with Console() as c:
        c.ap.change(1002, rates=(96,))
        c.ap.change(1003, here=False, instead=2011)
        c.ap.change(1004, here=False)
        c.list(1)
        for rate in 96, 160, 320:
            c.do('quality', rate)
            now = c.play(int(rate == 160), 1000 + (rate == 160), f'a song at {rate} kbit/s')
            check(c.ap.keys[-1][1] == rate, f'its file is the one of {c.ap.keys[-1][1]} kbit/s')
            c.exact('the samples of that file', now, 1000 + (rate == 160))
        now = c.play(2, 1002, 'a song that has only 96 kbit/s')
        c.exact('its samples', now, 1002)
        c.do('play', 3)
        now = c.sound.now()
        k = c.ap.song(2011).audio
        c.ap.change(1003, audio=k)
        now = c.hears(1003, 'a song of other countries: its version for this one', at=0)
        s = c.until(lambda s: number(s['uri']) == 1003, 2)
        keyed = {n for n, _ in list(c.ap.keys)}
        check(number(s['uri']) == 1003 and 2011 in keyed and 1003 not in keyed, f"the screen keeps the song asked for ({s['title']}), the key is the version's")
        c.do('seek_to', 177000)
        now = c.hears(1003, 'near its end', at=177, by=2)
        c.exact('the next one, not available, is passed over', now, 1003, 1005, seconds=5)
        c.do('play', 4)
        c.error('This song is not available. Press R for the next.')
        check(c.quiet(), 'in silence')
        c.press('r')
        c.hears(1005, 'R goes on', at=0)
        c.ap.change(1000, known=False)
        c.do('play', 0)
        c.error('This song is not available. Press R for the next.')


def sizes():
    """Songs of five seconds, and one of ninety minutes."""
    from access_point import LONG, SHORT
    with Console() as c:
        for n in range(1000, 1004):
            c.ap.change(n, audio=SHORT, seconds=5)
        c.ap.change(1004, audio=LONG, rates=(160,), seconds=5400)
        c.list(1)
        now = c.play(0, 1000, 'a song of 5 s')
        c.exact('four of them in a row', now, 1000, 1001, 1002, 1003, seconds=19)
        c.hears(1004, 'then one of 90 minutes', 8, at=0)
        for to in 3630, 5000, 60:
            c.do('seek_to', to * 1000)
            now = c.hears(1004, f'a jump to {to // 60} min', 8, at=to % 180)
        c.do('seek_to', 5396000)
        now = c.hears(1004, 'its last seconds', 8, at=176, by=2.5)
        c.hears(1005, 'and the next song', 8, at=0)
        c.smooth('between them', now)


def thousands():
    """A queue of three thousand songs, of which the player holds a hundred at a time."""
    with Console(liked=3000) as c:
        began = c.clock()
        c.do('library')
        c.do('open', 0)
        s = c.until(lambda s: s['rows'] == 3000 and not s['list_busy'], 40)
        check(s['rows'] == 3000, f"a list of {s['rows']} songs after {c.clock() - began:.0f} s")
        c.play(2950, 2950, 'a song far in it', 8)
        s = c.state()
        check(s['queue_size'] == 3000 and s['queue_at'] == 2950, f"the queue has {s['queue_size']} songs")
        c.play(1500, 1500, 'another one', 8)
        for _ in range(99):
            c.press('r')
        c.hears(1599, '99 skips', 8, at=0)
        c.do('seek_to', 176000)
        now = c.hears(1599, 'near the end of the hundred', at=176, by=2)
        c.exact('the next hundred follows', now, 1599, 1600, seconds=6)
        s = c.until(lambda s: number(s['uri']) == 1600, 3)
        check(s['queue_at'] == 1600, f"at its place in the queue ({s['queue_at']})")
        c.until(lambda s: s['position_ms'] > 3500, 8)        # sooner, L is the song before
        c.press('l')
        c.hears(1600, 'L: its start', at=0)
        c.press('l')
        c.hears(1599, 'L goes back to the hundred before', at=0)
        s = c.until(lambda s: s['queue_at'] == 1599, 2)      # its state comes a moment after the sound
        check(s['queue_at'] == 1599, f"the queue too ({s['queue_at']})")
        c.press('select')
        s = c.press('square')
        s = c.until(lambda s: s['shuffle'], 2)
        c.press('r')
        c.hears(number(s['queue'][1]), f"shuffled, the next one is song {number(s['queue'][1])}", 8, at=0)
        s = c.state()
        check(s['underruns'] == 0, f"no gap was counted; {s['heap_used'] // 1024} KB of heap used, {(s['heap_free'] + s['free']) // 1024} KB free")


def keys():
    """Keys that Spotify refuses, or gives late."""
    with Console() as c:
        c.list(1)
        c.ap.refuse.extend([3, 3])
        # Those two before their turn: the player asks for the next key as soon as a song plays.
        c.ap.refuse_song = {1001: 3, 1002: 1}
        c.play(0, 1000, 'a key refused twice (3), then given', 6)
        c.do('play', 1)
        c.error('Audio key refused (3). Press Start to retry.')
        check(c.quiet() and c.state()['paused'], 'in silence, paused')
        del c.ap.refuse_song[1001]
        c.press('start')
        c.hears(1001, 'Start asks again', at=0)
        c.until(lambda s: 1002 in dict(c.ap.keys), 5)       # in advance, refused too
        asked = len(c.ap.keys)
        c.do('play', 2)
        c.error('Refused by Spotify: this account plays in official apps only.')
        c.wait(1)
        check(len(c.ap.keys) <= asked + 1, 'a refusal for good (1) is not asked again')
        c.ap.refuse_song.clear()
        c.ap.key_delay = 4
        began = c.clock()
        c.play(3, 1003, 'a key that takes 4 s', 9)
        c.ap.key_delay = 0
        # Of the song prepared in advance: the one that plays must not suffer.
        c.ap.refuse.append(2)
        c.do('seek_to', 165000)
        now = c.hears(1003, 'the key of the next one refused (2) meanwhile', at=165, by=3)
        c.hears(1004, 'it comes all the same', 22, at=0)
        c.smooth('in time', now)


def free():
    """An account without Premium: it signs in, and gets no key."""
    with Console(plan='free') as c:
        c.list(1)
        c.ap.refuse_song = {1000: 1}
        c.do('play', 0)
        c.error('Not Premium: Spotify does not let this account play songs here.')
        check(c.quiet() and c.state()['paused'], 'in silence, paused')


def rests():
    """Too many keys for Spotify: 10, 20, then 30 s of rest."""
    with Console() as c:
        c.list(1)
        c.ap.refuse.append(2)
        began = c.clock()
        c.do('play', 0)
        c.error('Too many songs in a row. This one starts in a moment.')
        c.hears(1000, 'a key refused for a while (2)', 20, at=0)
        s = c.do('row', 0)
        check(9 < c.clock() - began < 14 and not s['playback_error'], f'heard after {c.clock() - began:.0f} s, the message is gone')
        # Not the next one, whose key comes in advance.
        c.until(lambda s: 1001 in dict(c.ap.keys), 10)
        c.ap.refuse.extend([2] * 4)
        asked, began = len(c.ap.keys), c.clock()
        c.do('play', 3)
        c.error('Audio key refused (2). Press Start to retry.', 70)
        check(len(c.ap.keys) == asked + 4 and 55 < c.clock() - began < 66, f'given up after 4 requests in {c.clock() - began:.0f} s')


def cuts():
    """The link goes away, or says nothing more, while a song plays."""
    with Console() as c:
        c.list(1)
        now = c.play(0, 1000, 'a song starts')
        c.goes_on('it plays', now, 5)
        now = c.sound.now()
        c.ap.cut()
        c.goes_on('the link cut', now, 10)
        check(c.ap.logins == 2, f'signed in again ({c.ap.logins} times in all)')
        now = c.sound.now()
        c.ap.silence()
        c.goes_on('the link silent', now, 14, allowed=6 if c.fat else 0)
        check(c.ap.logins == 3, f'a new link was made ({c.ap.logins})')
        now, c.ap.closed = c.sound.now(), True
        c.ap.cut()
        c.wait(15)
        c.ap.closed = False
        c.goes_on('no link for 15 s', now, 34, allowed=20 if c.fat else 0)


def loads():
    """The link goes away while a song loads, and buttons are pressed meanwhile."""
    with Console() as c:
        c.list(1)
        c.ap.key_delay = 3
        c.do('play', 0)
        c.wait(1)
        c.ap.cut()
        c.ap.key_delay = 0
        c.hears(1000, 'the link cut before the key', 12, at=0)
        c.ap.key_delay = 3
        c.do('play', 1)
        c.wait(1)
        c.ap.silence()
        c.ap.key_delay = 0
        c.hears(1001, 'the link silent before the key', 16, at=0)
        c.ap.closed = True
        c.ap.cut()
        c.wait(1)
        c.press('r')
        c.wait(5)
        s = c.state()
        check(s['loading'] and not s['paused'], 'R without a link: the screen says it loads')
        c.ap.closed = False
        c.hears(1002, 'heard once the link is back', 12, at=0)
        c.ap.closed = True
        c.ap.cut()
        c.wait(1)
        c.press('start')
        check(c.quiet(), 'a pause does not need the link')
        c.ap.closed = False
        c.press('start')
        c.hears(1002, 'nor does going on')


def spoil(*faults):
    """A chunk that goes wrong: the one the ear waits for, then one ahead of it."""
    with Console() as c:
        c.list(1)
        now = c.play(0, 1000, 'a song starts')
        c.wait(2)
        for i, (fault, what, patience) in enumerate(faults):
            for nth, which, to in (1, 'where the jump lands', 60 + 50 * i), (2, 'the one after it', 85 + 50 * i):
                c.ap.spoil(fault, nth)
                c.do('seek_to', to * 1000)
                now = c.hears(1000, f'{what}, {which}', patience if nth == 1 else 5, at=to)
                c.goes_on('and the song goes on', now, 9, allowed=2.5 if c.fat else 0)
        check(len(c.ap.harmed) == 2 * len(faults), f'{len(c.ap.harmed)} chunks went wrong')


def lost():
    """Chunks without an answer, or refused."""
    spoil(('lose', 'a chunk that never comes', 11), ('fail', 'a chunk refused', 5))


def torn():
    """Chunks cut short."""
    spoil(('short', 'half a chunk', 11), ('cut', 'the link cut in the middle of a chunk', 11))


def disorder():
    """Chunks that come in another order than asked for."""
    with Console() as c:
        c.list(1)
        for row, way in enumerate(('reversed', 'mixed')):
            c.ap.order = way
            now = c.play(row, 1000 + row, f'chunks {way}', 8)
            c.exact('the right samples', now, 1000 + row, seconds=12)
            c.do('seek_to', 100000)
            now = c.hears(1000 + row, 'a jump', 8, at=100)
            # Past the first two seconds: on a busy machine the chunk after the first can come late.
            c.exact('the right samples', now + 2 * RATE, 1000 + row, seconds=8)


def slow():
    """A link that brings hardly enough, or not enough."""
    with Console() as c:
        c.list(1)
        c.ap.kbps = 640
        now = c.play(0, 1000, '320 kbit/s over a link of 640', 8)
        c.goes_on('it is enough', now, 12)
        # A chunk is read once it is whole: 128 KB take 2.3 s here, and the first
        # two halves of one are heard in 3.3 s.
        c.ap.kbps = 450
        now = c.play(3, 1003, 'over a link of 450', 8)
        c.goes_on('one wait at most', now, 12, allowed=3)
        gaps = c.state()['rebufferings']
        c.ap.kbps = 200
        now = c.play(1, 1001, 'over a link of 200', 14)
        c.goes_on('it is not', now, 25, allowed=16)
        s = c.state()
        check(s['rebufferings'] - gaps in range(1, 6) and not s['playback_error'], f"{s['rebufferings'] - gaps} waits, {s['underruns']} blocks of silence counted")
        c.do('quality', 96)
        # Behind the two chunks of the song before, 5 s each, that nothing calls back.
        now = c.play(2, 1002, 'a song at 96 kbit/s over the same link', 18)
        c.goes_on('it is enough again', now, 12)


def phone():
    """The phone of the account sends a queue here, drives it, then plays by itself."""
    from access_point import LOAD, NEXT, NOTIFY, PAUSE, PLAY, PREVIOUS, SEEK, VOLUME
    with Console() as c:
        c.ap.phone(LOAD, range(2100, 2110), at=2, position=30000)
        now = c.hears(2102, 'a queue sent by a phone', at=30)
        c.exact('the right samples', now, 2102)
        s = c.agrees(2102)
        check([number(u) for u in s['queue']] == list(range(2100, 2110)) and s['queue_at'] == 2, f"its queue is here ({s['queue_size']} songs, at {s['queue_at']})")
        c.ap.phone(PAUSE)
        check(c.quiet(.7), 'paused from there')
        c.ap.phone(PLAY)
        c.hears(2102, 'and played')
        c.ap.phone(NEXT)
        c.hears(2103, 'the next one', at=0)
        c.ap.phone(PREVIOUS)
        c.hears(2102, 'the one before', at=0)
        c.ap.phone(SEEK, position=60000)
        now = c.hears(2102, 'a jump', at=60)
        c.ap.phone(VOLUME, volume=32768)
        c.wait(.6)
        loud = c.sound.hear()
        check(loud and loud[2] < .8 * c.sound.hear(now + WINDOW)[2], f'the volume from there ({loud and loud[2]:.2f} of the loudest)')
        c.ap.phone(VOLUME)
        c.ap.phone(NOTIFY, range(2200, 2205), active=True)
        s = c.until(lambda s: s['paused'], 3)
        check(s['paused'] and c.quiet(), 'the phone plays by itself: silence here')
        check(not c.ap.told['active'], 'and the account knows')
        c.press('start')
        c.hears(2102, 'Start takes the sound back')
        c.until(lambda s: c.ap.told['active'], 3)
        check(c.ap.told['active'], 'and the account knows')


def mute():
    """Songs whose file cannot be had."""
    with Console() as c:
        for n in 1001, 1003, 1004, 1005:
            c.ap.change(n, sound=False)
        c.list(1)
        c.play(0, 1000, 'a song starts')
        c.do('seek_to', 176000)
        now = c.hears(1000, 'near its end', at=176, by=2)
        c.exact('the next one gives no sound and is passed over', now, 1000, 1002, seconds=7)
        c.do('play', 3)
        c.error('Audio stream failed. Press Start to retry.', 15)
        s = c.state()
        check(c.quiet() and s['paused'] and number(s['uri']) == 1005, f"three in a row: it stops there, silent ({s['title']})")
        c.ap.change(1005, sound=True)
        c.press('start')
        c.hears(1005, 'Start tries again', at=0)


def refused():
    """Spotify refuses the account, then takes it."""
    with Console(refuse_login=True) as c:
        c.press('cross')
        s = c.until(lambda s: s['status'] == 3 and 'pcm_bytes' in s and s['tiles'], 20)
        check(s['status'] == 3, 'X tries again, and it signs in')
        c.list(1)
        c.play(0, 1000, 'a song is heard')


def a_round(c, turn):
    """What a listener does in 38 seconds. The list and the quality change each time: the same pair comes back after 12."""
    began, first, row = c.sound.now(), (0, 1000, 2000)[turn % 3], turn * 7 % 3
    c.list(turn % 3)
    c.do('quality', (320, 160, 320, 96)[turn % 4])
    now = c.play(row, first + row, f'round {turn}: a song', 8)
    c.goes_on('it plays', now, 8)
    for i in range(2):
        c.press('r')
        c.hears(first + row + i + 1, 'R', 8, at=0)
    c.do('seek_to', 170000)
    now = c.hears(first + row + 2, 'a jump', 8, at=170, by=2)
    c.exact('the passage to the next song', now, first + row + 2, first + row + 3, seconds=14)
    c.press('start')
    check(c.quiet(), 'a pause')
    if turn % 4 == 3:
        c.ap.cut()
    c.press('start')
    now = c.hears(first + row + 3, 'and on')
    # Everything the song may have ahead is there: the same moment each time.
    c.goes_on('it plays', now, 12, allowed=2 if c.fat and turn % 4 == 3 else 0)
    s = c.state()
    used, free = s['heap_used'] / 1024, (s['heap_free'] + s['free']) / 1024
    print(f"     {(c.sound.now() - began) / RATE:.0f} s, heap used {used:.0f} KB, free {free:.0f} KB, silent blocks {s['underruns']}", flush=True)
    return used, free


def growth(used):
    """KB that the heap holds more than 12 rounds before, for each round that can tell. The first five
    are left out: it still grows there, by the same 46, 56, 6 and 66 KB on both consoles, then no more."""
    return [b - a for a, b in zip(used[5:], used[17:])]


def long(minutes=15):
    """A quarter of an hour of everything a listener does, the heap looked at each time round."""
    with Console(seconds=minutes * 60 + 120, liked=1500) as c:
        seen, end = [], c.clock() + minutes * 60
        while c.clock() < end:
            seen.append(a_round(c, len(seen)))
        more = growth([u for u, _ in seen])
        # One chunk of a song, 128 KB, may be there or not: the median does not see it.
        check(more and np.median(more) < 32, f'{len(seen)} rounds: the heap holds {[round(m) for m in more]} KB more than 12 rounds before')
        check(min(f for _, f in seen) > 512, f'{min(f for _, f in seen):.0f} KB free at the least')


PARTS = {f.__name__: f for f in (rests, modes, bedtime, tones, lost, torn, files, cuts, slow, queue, loads, thousands, start, keys, free, sizes, disorder, phone, mute, refused)}


def number(uri):
    from check_library import number
    return number(uri) if uri else -1


def one(part, console):
    from access_point import alone
    alone()
    os.environ['PSP_APP'] = str(Path(os.environ['PLAY_STICK']) / 'PSP/GAME/spotiPSP')
    (functools.partial(long, int(os.environ['PLAY_MINUTES'])) if part == 'long' else PARTS[part])()
    raise SystemExit(bool(failures))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('parts', nargs='*', default=[])
    p.add_argument('--console', choices=['1000', '3000'])
    p.add_argument('--one', action='store_true', help=argparse.SUPPRESS)
    p.add_argument('--long', nargs='?', type=int, const=15, metavar='MINUTES', help='that much play in one go (15), both consoles at the same time')
    p.add_argument('--jobs', type=int, default=8, help='consoles at the same time, fewer on a busy machine')
    a = p.parse_args()
    if a.one:
        return one(a.parts[0], a.console)

    def part(job):
        which, console = job
        stick = psp.ROOT / f'build/run-play-{which}-{console}'
        shutil.rmtree(stick, ignore_errors=True)
        began = time.monotonic()
        r = subprocess.run([sys.executable, __file__, which, '--one', '--console', console], capture_output=True, text=True,
                           env={**os.environ, 'PLAY_STICK': str(stick), 'PLAY_CONSOLE': console, 'PLAY_MINUTES': str(a.long),
                                'OPENBLAS_NUM_THREADS': '1'})     # alone() wants no thread before it
        print(f'== {which}, PSP-{console}, {time.monotonic() - began:.0f} s\n{r.stdout}{r.stderr[-3000:]}', end='', flush=True)
        return r.returncode
    jobs = [(which, console) for which in (['long'] if a.long else a.parts or PARTS) for console in ([a.console] if a.console else ['1000', '3000'])]
    with ThreadPoolExecutor(a.jobs) as pool:
        bad = [job for job, code in zip(jobs, pool.map(part, jobs)) if code]
    if bad:
        raise SystemExit(f'FAIL play: {bad}')
    print('PASS play')


if __name__ == '__main__':
    main()
