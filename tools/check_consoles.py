"""Offline: the player on each PSP, and what happens to it there.

A PSP-1000, 2000, 3000, Go and Street, a 2000 or 3000 whose custom firmware
refuses the extra memory, then one thing going wrong at a time: headphones pulled
out, a sleep, the WLAN switch, a full memory stick, a flat battery's date. The
player starts for real, on an invented account whose link to Spotify never says a
word, with the test song playing and an invented Spotify for the lists.

    PPSSPP_HEADLESS=... python3 tools/check_consoles.py [part ...]
        (needs a dev build, build/demo, and an emulator built by
        tools/build_emulator.sh: tools/ppsspp/consoles.patch does the consoles)

Every part runs in a network of its own that holds nothing but this machine's
loopback, so nothing here can reach Spotify, nor anybody else. Captures and the
memory left at each step: build/evidence/consoles.

What none of this can tell, for want of the console:
- speed: an Allegrex takes longer, a PSP-1000's memory stick and Wi-Fi more so.
  Nothing here says whether the sound holds or the screen is smooth.
- the memory a system dialog takes. The keyboard loads modules into the memory
  kept outside the heap, the emulator draws its own and takes none.
- modules: PPSSPP answers every import whatever the firmware. A function missing
  from 5.50 or 6.20, or from a Street, would stop the program at its start there.
- the radio: WPA2 on 6.60 and its plugins, channels, a weak signal, the seconds
  a real access point takes.
- a real suspend: here the calendar jumps, the Wi-Fi dies and the callbacks come,
  but no thread is frozen in the middle of a transfer, and no driver restarts.
- the Go's pause of a game, its Bluetooth headset and its cradle; the analog
  sound and the volume keys; the remote's microphone.
- a stick pulled out while the firmware writes to it, and what is left on it.
- custom firmware: its settings, plugins and patches (ARK, PRO, LME).
"""
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import psp
from check_ui import SECTIONS, command, go, menu, press       # names the stick of UI_STICK to pspctl
import pspctl

EVIDENCE = psp.ROOT / 'build/evidence/consoles'
EBOOT = psp.ROOT / 'build/dev/EBOOT.PBP'
THOUSANDS = 3764
SWITCH_OFF, NO_PROFILE = 1, 2                   # WifiProblem in include/Utils.h
# Ours, which must be written even on a full or a slow stick.
BESIDES = 'state.tmp+state.json+command.tmp+command.json+screen.ppm'
failures = []
# No network but its own loopback, and what it started ends with it.
ALONE = ['unshare', '-rnpf', '--kill-child']


def check(ok, what):
    print('ok  ' if ok else 'FAIL', what, flush=True)
    if not ok:
        failures.append(what)
    return ok


# ---- The invented Spotify

def spotify():
    from check_library import Handler, Spotify, song

    class Answers(Handler):
        """What check_library.py's does not answer: a search, and where to connect."""

        def do_GET(self):
            if 'apresolve' in self.path:
                self.server.asked[self.path] += 1
                kind = self.path.rpartition('=')[2]
                return self.answer(json.dumps({kind: ['127.0.0.1:9']}).encode())
            super().do_GET()

        def do_POST(self):
            if '/pathfinder/' not in self.path:
                return super().do_POST()
            asked = json.loads(self.rfile.read(int(self.headers['Content-Length'])))
            words = asked['variables']['searchTerm']
            self.server.searched.append(words)
            items = [{'item': {'data': {'uri': song(5000 + n), 'name': f'{words} {n}', 'duration': {'totalMilliseconds': 180000}}}} for n in range(8)]
            self.answer(json.dumps({'data': {'searchV2': {'tracksV2': {'totalCount': 8, 'items': items}}}}).encode())

    server = Spotify()
    server.RequestHandlerClass = Answers
    server.lists['thousands'] = list(range(10000, 10000 + THOUSANDS))
    server.searched = []
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server


def state():
    """The program's, even when it takes its time to write it."""
    for _ in range(5):
        try:
            return pspctl.state()
        except RuntimeError:
            pass
    raise AssertionError('the program does not say its state any more')


class AccessPoint:
    """Takes every connection and never says a word."""

    def __init__(self):
        self.links, self.listener = [], socket.create_server(('127.0.0.1', 0))
        threading.Thread(target=self.serve, daemon=True).start()

    def serve(self):
        while True:
            self.links.append(self.listener.accept()[0])

    @property
    def address(self):
        return '127.0.0.1:%d' % self.listener.getsockname()[1]


# ---- One console

class Console:
    def __init__(self, model='3000', **setup):
        self.model, self.setup, self.count = model, setup, 0
        self.stick = Path(os.environ['CONSOLE_STICK'])
        self.game = psp.storage(self.stick, setup) / 'PSP/GAME/spotiPSP'
        self.server, self.point, self.child, self.memory = spotify(), AccessPoint(), None, {}

    def start(self, scene='sound', files=(), **more):
        """scene: "sound" for the player, None for its start without an account, or one of src/Devkit.cpp."""
        setup = {'stick-besides': BESIDES, **self.setup, **more}
        psp.install(EBOOT, self.stick, setup)
        shutil.copytree(psp.ROOT / 'build/demo', self.game / 'demo', dirs_exist_ok=True)
        for name in 'state.json', 'command.json', 'ui-demo.flag', 'fetch.flag', 'authBlob.json':
            (self.game / name).unlink(missing_ok=True)
        if scene:
            (self.game / 'ui-demo.flag').write_text(f'sound {self.point.address}' if scene == 'sound' else scene)
        (self.game / 'server.flag').write_text(f'http://127.0.0.1:{self.server.server_port}')
        for name, text in files:
            (self.game / name).write_text(text)
        self.stick.mkdir(parents=True, exist_ok=True)
        config, self.count = self.stick / 'network.ini', self.count + 1
        config.write_text(psp.settings(network=True))
        self.events = self.stick.with_name(f'{self.stick.name}-{self.count}.events')
        self.events.write_text('')
        self.output = self.stick.with_name(f'{self.stick.name}-{self.count}.log')
        with self.output.open('wb') as output:
            self.child = subprocess.Popen(
                [*psp.arguments(self.stick, 100, 110), '--realtime', f'--appendconfig={config}',
                 *psp.simulate(self.stick, self.model, setup, self.events), str(self.game / 'EBOOT.PBP')], stdout=output, stderr=subprocess.STDOUT)
        self.until(lambda: (self.game / 'state.json').exists(), 20, 'the program did not start')
        return self

    def until(self, ready, seconds, what):
        end = time.monotonic() + seconds
        while not (got := ready()):
            if self.child.poll() is not None:
                raise AssertionError(f'{what}: the program ended. {self.crash() or self.output.read_text(errors="replace")[-600:]}')
            if time.monotonic() > end:
                raise AssertionError(what)
            time.sleep(.03)
        return got

    def wait(self, wanted, seconds=10, what='it did not come'):
        """The state that answers `wanted`."""
        def ready():
            s = state()
            return s if wanted(s) else None
        return self.until(ready, seconds, what)

    def holds(self, wanted, seconds):
        """Whether `wanted` stays true that long."""
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            if not wanted(state()):
                return False
            time.sleep(.05)
        return True

    def soon(self, wanted, seconds=5):
        try:
            return self.wait(wanted, seconds)
        except AssertionError as error:
            if 'ended' in str(error):
                raise
            return None

    def event(self, text):
        """It happens to the console now."""
        before = self.output.read_bytes().count(b'EVENT')
        with self.events.open('a') as f:
            f.write(text + '\n')
        self.until(lambda: self.output.read_bytes().count(b'EVENT') > before, 5, f'the emulator did not do {text}')

    def journal(self):
        try:
            return (self.game / 'spotipsp.log').read_text(errors='replace')
        except FileNotFoundError:
            return ''

    def logged(self, pattern, seconds=5):
        end = time.monotonic() + seconds
        while not (found := re.search(pattern, self.journal())) and time.monotonic() < end and self.child.poll() is None:
            time.sleep(.05)
        return found

    def playing(self):
        """In the player, the song heard, the library on screen."""
        self.wait(lambda s: s['status'] == 3, 25, 'the player did not start')
        return self.wait(lambda s: s['blocks'] > 5 and s['tiles'] >= 3 and not s['busy'], 15, 'neither sound nor library')

    def step(self, name):
        """What memory is left, and a picture."""
        s = command('memory')
        self.memory[name] = {'outside_heap_kb': s['free'] >> 10, 'largest_block_kb': s['largest'] >> 10, 'heap_used_kb': s['heap_used'] >> 10}
        self.capture(name)
        return s

    def capture(self, name):
        command('shot')
        EVIDENCE.mkdir(parents=True, exist_ok=True)
        path = EVIDENCE / f'{PART}-{name}'
        try:
            from PIL import Image
            Image.open(self.game / 'screen.ppm').save(path.with_suffix('.png'))
        except ImportError:
            shutil.copy2(self.game / 'screen.ppm', path.with_suffix('.ppm'))

    def crash(self):
        found = re.search(r'.*(?:SIGSEGV|Bad memory access|MIPS call stack|[Uu]nknown instruction).*', self.output.read_text(errors='replace'))
        return found and found[0][:200]

    def home(self, what='HOME closes it'):
        """HOME, then Yes."""
        began = time.monotonic()
        self.event('quit')
        try:
            self.child.wait(6)
        except subprocess.TimeoutExpired:
            check(False, f'{what}: still there after 6 s')
            return self.stop()
        took = time.monotonic() - began
        check('exit requested' in self.journal() and not self.crash(), f'{what} ({took:.1f} s) {self.crash() or ""}'.rstrip())

    def stop(self):
        self.child.terminate()
        self.child.wait()
        if self.crash():
            check(False, f'no bad memory access: {self.crash()}')


# ---- Each console

def whole(console, street=False):
    """All of the player on one console."""
    c = console
    small = c.model == '1000' or c.setup.get('memory') == 24
    c.start(scene=None)
    if street:
        s = c.wait(lambda s: s['status'] == -1, 15, 'it says nothing about the missing Wi-Fi')
        c.capture('sign-in')
        words = ' '.join(s['words'].split())
        check('A PSP Street has no Wi-Fi' in words, f'it says why: "{words}"')
        return c.home('HOME closes it, without Wi-Fi')
    s = c.wait(lambda s: s['status'] == -2, 25, 'no sign-in screen')
    check('Log in with your phone' in s['words'], 'the sign-in screen')
    c.step('sign-in')
    c.home('HOME closes the sign-in screen')

    c.start()
    s = c.playing()
    channel = c.logged(r'audio channel=(-?\d+)')
    check(channel and int(channel[1]) >= 0, f'the sound has its channel ({channel and channel[1]})')
    check((s['buffered_bytes'] <= 256 << 10) == small, f"{s['buffered_bytes'] >> 10} KB of sound ahead, for {'24' if small else '52'} MB of memory")
    c.step('home')
    go('library')
    s = c.wait(lambda s: s['is_library'] and s['rows'] == 4, 10, 'no library')
    while s['items'][s['selected']]['name'] != 'List thousands':
        s = press('down')
    s = press('cross', lambda s: s['page'] == 'List thousands' and s['rows'] == THOUSANDS)
    s = c.wait(lambda s: s['titled'] >= min(THOUSANDS, 50) and not s['busy'], 30, 'the titles did not come')
    check(s['rows'] == THOUSANDS and not s['error'], f"{s['rows']} songs, {s['titled']} titles read")
    c.step('thousands')

    # The program waits in the console's keyboard: only its own buttons are heard.
    go('search')
    command('button', index=psp.BUTTONS['cross'])
    time.sleep(1.2)
    for key in 'pad-cross', 'pad-right', 'pad-cross', 'pad-start':
        c.event(key)
        time.sleep(.35)
    s = c.wait(lambda s: s['page'] != 'Search' and s['rows'] == 8 and not s['busy'], 10, 'the keyboard gave no word')
    check(c.server.searched and s['page'] == c.server.searched[-1], f"the keyboard, then the search for \"{s['page']}\"")
    c.step('search')

    s = press('select', lambda s: s['player_open'])
    c.step('player')
    s = press('down', lambda s: s['lyrics_open'] and s['lyrics_state'] == 1)
    check(s['lyrics_count'] > 15, f"the player page and {s['lyrics_count']} lines of lyrics")
    s = c.step('lyrics')
    check(not s['paused'] and s['underruns'] == 0, f"the sound went on meanwhile ({s['blocks']} blocks, {s['underruns']} gaps)")
    outside, block = (min(m[k] for m in c.memory.values()) for k in ('outside_heap_kb', 'largest_block_kb'))
    check(outside > 4096 and block > 1024, f'memory left at worst: {outside} KB outside the heap, a block of {block} KB in it')
    EVIDENCE.mkdir(parents=True, exist_ok=True)
    (EVIDENCE / f'{PART}-memory.json').write_text(json.dumps(c.memory, indent=1))

    # What is chosen survives.
    press('circle', lambda s: not s['lyrics_open'])
    press('circle', lambda s: not s['player_open'])
    look()
    c.home()
    c.start(scene='server')
    check(c.wait(lambda s: s['tiles'] >= 3, 15)['light'], 'its settings survive a restart')
    c.home('HOME closes it again')
    if c.setup.get('ef0'):
        check(not list((c.stick / 'PSP').rglob('*.*')), 'nothing was written on the memory stick')


def look():
    """The colours, day or night, in the settings."""
    before = setting('Appearance')['light']
    return press('cross', lambda s: s['light'] != before)


SETTINGS = 'Streaming quality', 'Appearance', 'Equalizer', 'Sleep timer', 'Sleep when nothing plays', 'Play on this PSP', 'Wi-Fi network', 'Reload your library'


def setting(name):
    """In the settings, on that line."""
    s = go('settings')
    assert name in s['words'], f'no line {name}'
    line = SETTINGS.index(name)
    while s['setting'] != line:
        s = press('down' if s['setting'] < line else 'up')
    return s


def psp1000():
    whole(Console('1000'))


def psp2000():
    whole(Console('2000'))


def psp3000():
    whole(Console('3000'))


def refused():
    """A 3000 whose custom firmware gives no more than 24 MB."""
    whole(Console('3000', memory=24))


def go_alone():
    whole(Console('go', ef0='only'))


def go_empty_stick():
    whole(Console('go', ef0='empty'))


def street():
    whole(Console('street'), street=True)


# ---- What happens to it

def silent(c, seconds):
    """Paused, and not one block of sound for that long."""
    blocks = state()['blocks']
    return c.holds(lambda s: s['paused'] and s['blocks'] <= blocks + 1, seconds)


def headphones():
    c = Console().start()
    c.playing()
    c.event('headphones-in')
    check(c.holds(lambda s: not s['paused'], 1), 'plugging headphones in changes nothing')
    c.event('headphones-out')
    check(c.soon(lambda s: s['paused'], 3), 'pulled out, it pauses')
    check(silent(c, 1.5), 'and says nothing more')
    c.event('headphones-in')
    check(silent(c, 2), 'plugged in again, it does not play by itself')
    c.home('HOME closes it while paused')


def remote():
    """The keys of the headphones' wire."""
    c = Console(headphones='remote').start()
    c.playing()
    c.event('remote-play')
    check(c.soon(lambda s: s['paused'], 2), 'the play key of the remote pauses')
    command('sound', index=1)
    c.wait(lambda s: not s['paused'])
    c.event('remote-hold=1')
    c.event('remote-volup')
    check(c.holds(lambda s: not s['paused'], 1), 'its HOLD and its volume leave the song alone')
    c.stop()


def hold():
    c = Console().start()
    c.playing()
    c.event('hold-on')
    c.event('pad-start')
    check(c.holds(lambda s: not s['paused'], 1), 'with HOLD on the buttons do nothing and the song goes on')
    c.event('hold-off')
    c.event('pad-start')
    check(c.soon(lambda s: s['paused'], 2), 'with HOLD off Start pauses')
    c.stop()


def asleep(c, what):
    c.playing()
    links, asked = len(c.point.links), c.server.asked['/spclient.wg.spotify.com/playlist/v2/user/demo/rootlist']
    c.event('sleep=28800')
    check(c.soon(lambda s: s['paused'], 3), f'a sleep pauses the song{what}')
    check(silent(c, 3), 'and it wakes silent, for good')
    joined = c.until(lambda: len(c.point.links) > links or None, 25, 'the Wi-Fi was not joined again') if links else None
    check(joined and c.logged(r'(?s)network connected in.*network connected in'), 'the Wi-Fi and the link to Spotify are made again')
    setting('Reload your library')
    press('cross', lambda s: s['is_library'])
    check(c.server.asked['/spclient.wg.spotify.com/playlist/v2/user/demo/rootlist'] > asked, 'and the library comes from Spotify again')
    command('sound', index=1)
    blocks = c.wait(lambda s: not s['paused'])['blocks']
    check(c.soon(lambda s: s['blocks'] > blocks + 10, 5), 'the song goes on once it is asked for')
    c.home('HOME closes it after a sleep')


def sleep():
    asleep(Console().start(), '')


def sleep_small():
    asleep(Console('1000').start(), ' on a PSP-1000')


def sleep_silent():
    """As the console does it at times: the sockets of before never say they died."""
    c = Console(**{'dead-sockets': 'silent'}).start()
    c.playing()
    c.event('sleep=600')
    check(c.soon(lambda s: s['paused'], 3), 'a sleep pauses the song, the old sockets left silent')
    check(c.logged(r'(?s)network connected in.*network connected in', 25), 'the Wi-Fi is joined again even if no socket says it died')
    c.stop()


MINUTE = [('browser-settings.json', '{"sleep_after":1}')]


def rest():
    """It sleeps by itself when nothing plays. One minute, by its settings file."""
    c = Console(battery=60).start(files=MINUTE)
    c.playing()
    command('sound', index=0)
    check(c.logged('nothing plays: sleep', 66) and c.soon(lambda s: b' sleep' in c.output.read_bytes()), 'a minute of silence sends it to sleep')
    check(silent(c, 1), 'and it wakes silent')
    c.stop()


def no_rest():
    c = Console(battery=60).start(files=MINUTE)
    c.playing()
    time.sleep(62)
    s = state()
    check(not s['paused'] and s['underruns'] == 0 and 'nothing plays' not in c.journal(), 'a minute of music without a button does not')
    c.stop()


def early():
    """Without its Wi-Fi, then after a sleep, before anybody logged in."""
    c = Console().start(scene=None)
    for event, what in ('wifi-lost', 'lost on the sign-in screen, the Wi-Fi'), ('sleep=600', 'after a sleep on the sign-in screen it'):
        s = c.wait(lambda s: s['status'] == -2 and s['pairing_address'], 25, 'no sign-in screen')
        joined = c.journal().count('network connected in')
        c.event(event)
        check(c.until(lambda: c.journal().count('network connected in') > joined or None, 25, f'{what} is not joined again'), f'{what} is joined again')
    check(c.soon(lambda s: s['status'] == -2, 10), 'and it waits for a phone again')
    c.home()


def switch():
    """The WLAN switch, while a song plays."""
    c = Console().start()
    c.playing()
    links = len(c.point.links)
    c.event('wifi-off')
    s = c.wait(lambda s: s['trouble'] == 1, 8, 'the lost Wi-Fi is not seen')
    check(not s['paused'], 'the song goes on while there is some of it left')
    s = c.soon(lambda s: 'switch' in s['words'], 4) or c.wait(lambda s: True)
    c.capture('switch-off')
    check('switch' in s['words'], f"it says that the switch is off, not only: {[w for w in s['words'].splitlines() if 'Wi-Fi' in w or 'WLAN' in w]}")
    c.event('wifi-on')
    check(c.until(lambda: len(c.point.links) > links or None, 30, 'the Wi-Fi was not joined again'), 'switched on again, it joins by itself')
    c.home('HOME closes it after the switch')


def lost():
    """The access point goes away, and is back at once."""
    c = Console().start()
    c.playing()
    links = len(c.point.links)
    c.event('wifi-lost')
    check(c.soon(lambda s: s['trouble'] and 'Wi-Fi' in s['words'], 8), 'it says that the Wi-Fi is lost')
    check(c.until(lambda: len(c.point.links) > links or None, 30, 'the Wi-Fi was not joined again'), 'and joins it again by itself')
    c.stop()


def mute():
    """The access point is out of reach and the console has not noticed: a list never seen is asked for."""
    c = Console().start()
    c.playing()
    go('library')
    c.event('wifi-silent')
    began = time.monotonic()
    command('open', index=1)
    s = c.wait(lambda s: not s['busy'] and s['page'] != 'Library', 75, 'a list nobody answers never ends')
    check(s['rows'] == 0 and 'did not arrive' in s['words'], f"a list nobody answers says so after {time.monotonic() - began:.0f} s")
    c.home('HOME closes it on a silent network')


def mute_kept():
    """The same for a list the memory stick has."""
    c = Console()
    for silence in False, True:
        c.start()
        c.playing()
        go('library')
        if silence:
            c.event('wifi-silent')
        press('down')
        began = time.monotonic()
        command('button', index=psp.BUTTONS['cross'])
        s = c.wait(lambda s: s['page'] == 'List one' and s['rows'] == 6, 10, 'no list')
        if silence:
            check(time.monotonic() - began < 2, 'a list seen before is there at once on a silent network')
            check(c.wait(lambda s: 'as you last saw it' in s['words'], 70, 'nothing says that it is old')['rows'] == 6, f'and says that it is old after {time.monotonic() - began:.0f} s')
        else:
            c.wait(lambda s: not s['busy'])
        c.stop()


def battery():
    c = Console(battery=9).start()
    c.playing()
    for left in 4, 1:
        c.event(f'battery={left}')
    check(c.holds(lambda s: not s['paused'], 1.5), 'a low battery stops nothing')
    c.stop()


# ---- The settings of the console

def refusal(c, problem, words):
    s = c.wait(lambda s: s['status'] == -1, 30, 'no word about the Wi-Fi')
    c.capture('words')
    said = ' '.join(s['words'].split())
    return check(s['wifi_problem'] == problem and words in said, f'"{words}": {said[:90]}')


def switched_off():
    c = Console().start(scene=None, wifi='off')
    refusal(c, SWITCH_OFF, 'The WLAN switch is off')
    c.event('wifi-on')
    command('button', index=psp.BUTTONS['cross'])
    check(c.soon(lambda s: s['status'] == -2, 20), 'switched on, Cross goes on to the sign-in screen')
    c.home()


def no_connection():
    c = Console().start(scene=None, connections='none')
    refusal(c, NO_PROFILE, 'No Wi-Fi is set up')
    # The console's own window, then back without a choice.
    command('button', index=psp.BUTTONS['square'])
    time.sleep(2)
    c.event('pad-circle')
    check(c.soon(lambda s: 'No Wi-Fi is set up' in s['words'], 10), "the console's own Wi-Fi window opens and closes")
    c.home('HOME closes it without a connection')


def many_connections():
    """The first ones fail, the third works, and comes first the next time."""
    c = Console(connections='fail+fail+ok').start(scene=None)
    check(c.soon(lambda s: s['status'] == -2, 45), 'two saved connections fail, the third one takes')
    c.home()
    c.start(scene=None)
    c.wait(lambda s: s['status'] == -2, 30, 'no sign-in screen')
    first = c.logged(r'network profile (\d+) of 3')
    check(first and first[1] == '3', f'the next start tries number {first and first[1]} first')
    c.stop()


def flat_battery():
    """2004-01-01: no certificate is valid yet."""
    c = Console(clock='2004-01-01').start(scene='status-8', files=[('fetch.flag', f'http://127.0.0.1:9/\n')])
    s = c.wait(lambda s: s['words'], 15)
    c.capture('words')
    check('The date is wrong' in s['words'], f'a flat battery\'s date has its own words: {" ".join(s["words"].split())[:90]}')
    check('clock_wrong=1' in c.journal(), 'and the program knows that its clock is wrong')
    c.stop()
    c.start(clock='2004-01-01')
    c.playing()
    check(True, 'the sound plays all the same')
    c.stop()


def power_save():
    c = Console(**{'wlan-power-save': 1}).start()
    s = c.playing()
    check(s['wifi_saving'] and 'WLAN Power Save' in s['words'], 'WLAN Power Save is on: it says so')
    c.stop()


def japanese():
    """Circle confirms, on a console in Japanese."""
    c = Console(confirm='circle', language=0).start()
    c.playing()

    def search(button):
        menu()
        while press('down')['menu'] != SECTIONS.index('search'):
            pass
        return press(button, lambda s: not s['menu_open'])['section'] == SECTIONS.index('search')
    yes = 'circle' if search('circle') else 'cross'
    check(yes == 'circle', 'Circle opens a page, as everywhere on that console')
    if yes == 'cross':
        search(yes)
    command('button', index=psp.BUTTONS[yes])
    time.sleep(1.2)
    for key in 'pad-circle', 'pad-right', 'pad-circle', 'pad-start':
        c.event(key)
        time.sleep(.35)
    c.soon(lambda s: s['rows'] == 8, 4)
    check(len((c.server.searched or [''])[-1]) == 2, f'and types in the keyboard ({c.server.searched})')
    c.stop()


def firmware(version):
    def part():
        c = Console('1000' if version == 550 else '3000', firmware=version).start()
        c.playing()
        check(True, f'firmware {version / 100:.2f}: the player starts and plays')
        c.home(f'firmware {version / 100:.2f}: HOME closes it')
    return part


# ---- The memory stick

def full_stick():
    c = Console().start()
    c.playing()
    look()                                     # day, saved
    c.event('stick-full')
    s = look()                                 # night, which has no room
    said = c.soon(lambda s: 'memory stick' in s['words'], 2)
    c.capture('full')
    check(said, 'a setting that could not be saved says so where it is changed')
    s = go('library')
    check(s['rows'] == 4, 'the lists still come')
    c.stop()
    c.start(scene='server')
    check(c.wait(lambda s: s['tiles'] >= 3, 15)['light'], 'the settings of before are still there')
    c.stop()


def born_full():
    """No room from the start, for a first launch."""
    c = Console(**{'stick-room': 0}).start()
    s = c.playing()
    check('was not saved' in s['words'], 'an account that could not be saved is told')
    check(c.holds(lambda s: not s['paused'] and s['underruns'] == 0, 2), 'on a full stick the player plays')
    c.stop()


def slow_stick():
    c = Console(**{'stick-write-ms': 60, 'stick-open-ms': 120}).start()
    s = c.playing()
    began = time.monotonic()
    press('right', lambda s: s['tile'] == 1)
    took = time.monotonic() - began
    s = c.wait(lambda s: s['blocks'] > 120, 15, 'no sound')
    check(s['underruns'] == 0 and took < 3, f"a slow stick: no gap in the sound, a button answers in {took:.1f} s")
    c.stop()


def stick_out():
    c = Console().start()
    blocks = c.playing()['blocks']
    c.event('stick-out')
    # Nothing can be read from the program any more: its state is on the stick.
    time.sleep(3)
    check(c.child.poll() is None, 'without its memory stick the player goes on')
    c.event('stick-in')
    s = c.wait(lambda s: s['blocks'] > blocks + 80, 8, 'no sound after the stick')
    check(s['underruns'] == 0, 'and so did the sound')
    look()
    check((c.game / 'browser-settings.json').exists(), 'put back, it is written to again')
    c.home('HOME closes it after the stick')


PARTS = {f.__name__.replace('_', '-'): f for f in (
    psp1000, psp2000, psp3000, refused, go_alone, go_empty_stick, street,
    headphones, remote, hold, sleep, sleep_small, sleep_silent, rest, no_rest, early, switch, lost, mute, mute_kept, battery,
    switched_off, no_connection, many_connections, flat_battery, power_save, japanese,
    full_stick, born_full, slow_stick, stick_out)}
PARTS.update({f'firmware-{v}': firmware(v) for v in (661, 660, 620, 550)})
PART = ''


def alone():
    """In a network of its own, or not at all. Every address of the world is this side of its loopback, where names
    have an answer, for an emulator that stops everything until it gets one, and nobody takes a connection."""
    if {name for _, name in socket.if_nameindex()} != {'lo'}:
        raise SystemExit('a part starts through check_consoles.py, without a network')
    for line in 'link set lo up', 'addr add 192.168.1.30/24 dev lo', 'route add local default dev lo src 192.168.1.30':
        subprocess.run(['ip', *line.split()], check=True)
    threading.Thread(target=names, args=(socket.socket(socket.AF_INET, socket.SOCK_DGRAM),), daemon=True).start()


def names(s):
    """Every name is 192.168.1.1, said by whichever server was asked."""
    s.setsockopt(socket.IPPROTO_IP, socket.IP_PKTINFO, 1)
    s.bind(('', 53))
    while True:
        asked, extra, _, who = s.recvmsg(512, 64)
        end = asked.index(b'\0', 12) + 5
        found = b'\xc0\x0c' + asked[end - 4:end] + b'\0\0\0<\0\4' + bytes((192, 168, 1, 1))
        answer = asked[:2] + b'\x81\x80\0\1\0\1\0\0\0\0' + asked[12:end] + found
        there = extra[0][2]
        s.sendmsg([answer], [(socket.IPPROTO_IP, socket.IP_PKTINFO, bytes(4) + there[8:12] + bytes(4))], 0, who)


def part(name):
    global PART
    PART = name
    alone()
    try:
        PARTS[name]()
    except (AssertionError, TimeoutError) as error:
        check(False, str(error))
    raise SystemExit(bool(failures))


def main():
    if len(sys.argv) == 3 and sys.argv[1] == '--part':
        part(sys.argv[2])
    wanted = sys.argv[1:] or list(PARTS)
    if subprocess.run([*ALONE, 'true'], capture_output=True).returncode:
        sys.exit('unshare does not work here: nothing would keep the player from the Internet')

    def run(name):
        stick = psp.ROOT / f'build/run-consoles/{name}'
        shutil.rmtree(stick.parent / name, ignore_errors=True)
        shutil.rmtree(stick.parent / f'{name}-ef0', ignore_errors=True)
        stick.mkdir(parents=True)
        ef0 = name.startswith('go-')
        env = {**os.environ, 'CONSOLE_STICK': str(stick), 'UI_STICK': f'{stick}-ef0' if ef0 else str(stick)}
        began = time.monotonic()
        done = subprocess.run([*ALONE, sys.executable, __file__, '--part', name], env=env, capture_output=True, text=True)
        return done, time.monotonic() - began

    began, bad = time.monotonic(), 0
    with ThreadPoolExecutor(int(os.environ.get('CHECK_JOBS', 16))) as pool:
        for name, (done, took) in zip(wanted, pool.map(run, wanted)):
            print(f'== {name} ({took:.0f} s)')
            print(done.stdout, done.stderr[-1500:], sep='', end='', flush=True)
            bad += len(re.findall('^FAIL', done.stdout, re.M)) or bool(done.returncode)
    took = time.monotonic() - began
    if bad:
        raise SystemExit(f'FAIL consoles: {bad} checks failed in {len(wanted)} parts, {took:.0f} s')
    print(f'PASS consoles: {len(wanted)} parts, {took:.0f} s')


if __name__ == '__main__':
    main()
