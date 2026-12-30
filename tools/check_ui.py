"""Offline: drives the interface with the PSP's buttons on the invented library.

    python3 tools/demo.py build/demo       (needs numpy and pillow, once)
    PPSSPP_HEADLESS=... python3 tools/check_ui.py        (needs a dev build)
"""
import json
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

import psp

STICK = Path(os.environ.get('UI_STICK', psp.ROOT / 'build/run-ui'))
os.environ['PSP_APP'] = str(STICK / 'PSP/GAME/spotiPSP')
from pspctl import APP, command, state, wait_for  # noqa: E402

CAPTURES = psp.ROOT / 'build/evidence/ui'


def start(scene='play,paused', fat=False, network=''):
    """network: the address of the invented Spotify of check_library.py."""
    game = psp.install(psp.ROOT / 'build/dev/EBOOT.PBP', STICK)
    (game / 'ui-demo.flag').write_text(scene)
    (game / 'state.json').unlink(missing_ok=True)
    (game / 'server.flag').write_text(network)
    shutil.copytree(psp.ROOT / 'build/demo', game / 'demo', dirs_exist_ok=True)
    config = STICK / 'model.ini'
    config.write_text(psp.settings(bool(network), fat))
    child = subprocess.Popen([*psp.arguments(STICK, 90, 100), '--realtime', f'--appendconfig={config}', str(game / 'EBOOT.PBP')],
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    until = time.monotonic() + 20
    while not (APP / 'state.json').exists():
        assert child.poll() is None and time.monotonic() < until, 'the program did not start'
        time.sleep(.05)
    return child


def written():
    try:
        return (APP / 'state.json').stat().st_mtime_ns
    except FileNotFoundError:   # The program is replacing it.
        return None


def press(name, wait=lambda s: True):
    command('button', index=psp.BUTTONS[name])
    # The state is written again 0.15 s after the command: read that one.
    stamp = written()
    until = time.monotonic() + 5
    while written() in (stamp, None) and time.monotonic() < until:
        time.sleep(.02)
    return wait_for(lambda s: not s['busy'] and wait(s), 10)


SECTIONS = ['home', 'search', 'library', 'queue', 'settings']


def menu():
    """Left opens it from everywhere: after the first column, on Home."""
    s = state()
    while not s['menu_open']:
        s = press('left')
    return s


def go(section):
    s = menu()
    while s['menu'] != SECTIONS.index(section):
        s = press('down' if s['menu'] < SECTIONS.index(section) else 'up', lambda n, at=s['menu']: n['menu'] != at)
    return press('cross', lambda s: not s['menu_open'])


def sort(name):
    """Square, then the order in the list, then Cross."""
    s = press('square', lambda s: s['choices'])
    while s['choices'][s['choice']] != name:
        s = press('down' if s['choice'] < s['choices'].index(name) else 'up')
    return press('cross', lambda s: not s['choices'])


def names(s):
    return [i['name'] for i in s['items']]


def uris(s):
    return [i['uri'] for i in s['items']]


def capture(name):
    from PIL import Image
    command('shot')
    CAPTURES.mkdir(parents=True, exist_ok=True)
    Image.open(APP / 'screen.ppm').save(CAPTURES / f'{name}.png')


def playlist():
    return press('cross', lambda s: not s['is_library'])


def lists():
    """The pages, the menu at the left, and the orders."""
    child = start()
    try:
        s = state()
        assert s['section'] == 0 and s['tile'] == 0, 'Home opens first'
        assert press('right')['tile'] == 1 and press('down')['tile'] == 3, 'two columns of playlists'
        press('up')
        s = playlist()
        assert s['page'] == 'Evening drive' and s['rows'] == 12, 'a tile opens its playlist'
        assert press('up')['button'] and not press('down')['button'], 'Up from the first song reaches the green button'
        s = press('left', lambda s: s['menu_open'])
        assert s['menu'] == 0, 'Left opens the menu from inside a playlist'
        s = press('down')
        assert s['menu'] == 1 and s['page'] == 'Evening drive' and s['section'] == 0, 'the menu moves without leaving the playlist'
        capture('menu')
        s = press('circle', lambda s: not s['menu_open'])
        assert s['page'] == 'Evening drive' and s['rows'] == 12, 'Circle closes it, on the same playlist'
        s = press('circle', lambda s: s['is_library'])
        assert s['section'] == 0 and s['tile'] == 1, 'Back returns to the same tile'
        capture('home')
        assert press('left')['tile'] == 0 and press('left')['menu_open'], 'Left goes to the first column, then to the menu'
        press('right', lambda s: not s['menu_open'])

        s = go('library')
        assert s['is_library'] and s['rows'] == 12, 'the whole library'
        first = names(s)
        s = press('down')
        chosen = s['selected_uri']
        for order, want in (('Alphabetical', lambda n: sorted(n, key=str.casefold)), ('Alphabetical', lambda n: sorted(n, key=str.casefold)[::-1]),
                            ('Custom order', lambda n: n)):
            s = sort(order)
            assert names(s) == [first[0], *want(first[1:])], f'the library, {order}'
            assert s['selected_uri'] == chosen, 'sorting keeps the selected playlist'

        s = playlist()
        assert s['rows'] == 12 and not s['error'], 'a playlist opens'
        songs = names(s)
        requests = s['http_requests']
        s = press('square', lambda s: s['choices'])
        assert s['choices'] == ['Custom order', 'Recently added', 'Title', 'Artist', 'Album'], 'the orders of a playlist'
        s = press('down')
        assert names(s) == songs and not s['sorting'], 'nothing is sorted while choosing'
        capture('sort')
        s = press('circle', lambda s: not s['choices'])
        assert names(s) == songs, 'Circle leaves the order as it was'
        s = sort('Recently added')
        dates = [i['added'] for i in s['items']]
        assert dates == sorted(dates, reverse=True) and names(s) != songs, 'the last song added comes first'
        dates = [i['added'] for i in sort('Recently added')['items']]
        assert dates == sorted(dates), 'chosen again, the first one added'
        titles = names(sort('Title'))
        assert titles != songs and names(sort('Title')) == titles[::-1], 'A to Z, Z to A'
        assert names(sort('Custom order')) == songs, 'back to the order of the playlist'
        assert names(sort('Title')) == titles
        s = press('circle', lambda s: s['is_library'])
        assert s['selected'] == 1, 'Back returns to the same playlist'
        s = playlist()
        assert names(s) == titles, 'a playlist keeps its order'
        assert s['http_requests'] == requests, 'opening it again uses no network'
        press('circle')
        press('down')
        assert s['track_sort'] and not playlist()['track_sort'], 'the next playlist has its own'
        go('settings')
        press('down')
        assert press('cross')['light'], 'the light colours'
        capture('light')
        used = go('home')['heap_used']
    finally:
        stop(child)
    child = start()
    try:
        assert state()['light'], 'the light colours survive a restart'
        press('right')
        s = playlist()
        assert s['track_sort'] and names(s) == titles, 'the order of a playlist survives a restart'
    finally:
        stop(child)
    return used


def player():
    """The player, its lyrics, the queue."""
    child = start()
    try:
        s = press('select', lambda s: s['player_open'])
        capture('player')
        playing = s['uri']
        s = press('square', lambda s: s['shuffle'])
        assert [press('triangle')['repeat'] for _ in range(4)] == [1, 2, 0, 1], 'repeat list, repeat song, off'

        s = press('down', lambda s: s['lyrics_open'] and s['lyrics_state'] == 1)
        assert s['lyrics_count'] > 15, 'the lyrics'
        for at, line in ((1000, -1), (9000, 0), (14000, 1), (236000, s['lyrics_count'] - 1)):
            command('seek', index=at)
            wait_for(lambda s, at=at, line=line: abs(s['position_ms'] - at) < 1500 and s['lyrics_line'] == line, 5)
            wait_for(lambda s: s['lyrics_height'] == 172 * 2 // 5, 3)      # the first and the last too, clear of the fade
        command('seek', index=14000)
        wait_for(lambda s: s['lyrics_line'] == 1, 5)
        time.sleep(.6)
        capture('lyrics')
        assert press('down')['lyrics_chosen'] > 14000, 'Down chooses the next line'
        s = press('cross', lambda s: s['lyrics_line'] == 2)
        assert s['lyrics_chosen'] == -1, 'Cross plays from it'
        press('circle', lambda s: not s['lyrics_open'] and s['player_open'])
        press('circle', lambda s: not s['player_open'])

        s = go('queue')
        mixed = uris(s)
        assert s['selected_uri'] == playing and s['rows'] == s['queue_size'] == 20, 'the queue opens on the playing song'
        s = press('square', lambda s: not s['shuffle'])
        assert sorted(uris(s)) == sorted(mixed) and uris(s) != mixed, 'shuffle off restores the order'
        assert s['selected_uri'] == playing, 'the playing song does not change'

        go('library')
        s = playlist()
        for _ in range(5):
            s = press('down')
        added = s['selected_uri']
        s = press('triangle', lambda s: s['choices'])
        assert s['choices'][0] == 'Add to queue', 'what can be done with a song'
        capture('song')
        press('cross', lambda s: s['queue_size'] == 21)
        s = go('queue')
        assert uris(s)[s['selected'] + 1] == added, 'a song added plays next'
        press('square', lambda s: s['shuffle'])
        capture('queue')
        s = go('home')
        used = s['heap_used']
    finally:
        stop(child)
    child = start()
    try:
        s = state()
        assert s['shuffle'] and s['repeat'] == 1, 'shuffle and repeat survive a restart'
        press('select', lambda s: s['player_open'])
        press('square', lambda s: not s['shuffle'])
        press('square', lambda s: s['shuffle'])
        press('circle', lambda s: not s['player_open'])
        again = uris(go('queue'))
        assert sorted(again) == sorted(mixed) and again != mixed, 'shuffle draws another order at each launch'
        # Without times, without words.
        press('select', lambda s: s['player_open'])
        command('song', value='1')
        wait_for(lambda s: s['title'] == 'Song of 1', 5)
        press('down', lambda s: s['lyrics_open'])
    finally:
        stop(child)
    return used


def thousands():
    """3,764 songs in the memory of a PSP-1000."""
    child = start('play,paused,big', fat=True)
    try:
        press('right')
        s = playlist()
        assert s['rows'] == 3764, 'a long playlist'
        s = wait_for(lambda s: s['titled'] == 3764, 20)
        for order in ('Title', 'Artist', 'Recently added', 'Album'):
            began = time.monotonic()
            s = sort(order)
            took = time.monotonic() - began
            assert len(names(s)) == 50 and not s['sorting'], order
            assert took < 5, f'{order} took {took:.1f} s'
        capture('thousands')
        s = go('home')
        used = s['heap_used']
        assert s['free'] > 6 << 20, f"the Wi-Fi and the stacks keep their room ({s['free']} bytes)"
    finally:
        stop(child)
    return used


def setting(index):
    s = state()
    while s['setting'] != index:
        s = press('down' if s['setting'] < index else 'up', lambda n, at=s['setting']: n['setting'] != at)
    return s


def comfort():
    """The equalizer, the two sleeps, and all of it at the next start."""
    child = start()
    try:
        go('settings')
        setting(2)
        s = press('cross', lambda s: s['tuning'])
        assert s['tones'] == [0] * 5 and s['band'] == 0, 'flat at first'
        s = press('square')
        assert s['tones'] == [6, 3, 0, 0, 0], 'Square: the first curve ready made'
        for _ in range(4):
            s = press('square')
        capture('equalizer')
        assert s['tones'] == [4, 2, -1, 2, 4], 'Rock'
        for _ in range(9):
            s = press('up')
        assert s['tones'][0] == 12, 'twelve at most'
        press('right')
        s = press('right')
        assert s['band'] == 2 and s['section'] == 4 and not s['menu_open'], 'Left and Right choose a band'
        s = press('down')
        assert s['tones'] == [12, 2, -2, 2, 4], 'Down turns it down'
        capture('equalizer-own')
        press('circle', lambda s: not s['tuning'])
        setting(3)
        s = press('cross', lambda s: s['choices'])
        assert s['choices'] == ['Off', '15 minutes', '30 minutes', '45 minutes', '1 hour', 'End of playlist'] and s['choice'] == 0
        press('down')
        press('down')
        capture('timer')
        s = press('cross', lambda s: not s['choices'])
        assert s['sleep_timer'] == 30 and '30 minutes' in s['said'], 'half an hour'
        capture('settings')
        press('cross', lambda s: s['choice'] == 2)
        for _ in range(3):
            press('down')
        assert press('cross', lambda s: not s['choices'])['sleep_timer'] == -1, 'the end of the playlist'
        setting(4)
        assert [press('cross')['sleep_after'] for _ in range(5)] == [30, 0, 5, 10, 30], 'when nothing plays'
        setting(9)
        capture('settings-end')
        used = state()['heap_used']
    finally:
        stop(child)
    child = start()
    try:
        s = state()
        assert s['tones'] == [12, 2, -2, 2, 4] and s['sleep_after'] == 30, 'both survive a restart'
        assert s['sleep_timer'] == 0, 'the timer does not'
    finally:
        stop(child)
    return used


def stop(child):
    child.terminate()
    child.wait()


PARTS = {f.__name__: f for f in (lists, player, thousands, comfort)}


def main():
    if len(sys.argv) > 1:
        shutil.rmtree(STICK, ignore_errors=True)
        print(json.dumps({sys.argv[1]: PARTS[sys.argv[1]]()}))
        return
    # Each part has its own emulator and its own memory stick.
    runs = {name: subprocess.Popen([sys.executable, __file__, name], env={**os.environ, 'UI_STICK': f'{STICK}-{name}'}) for name in PARTS}
    failed = [name for name, run in runs.items() if run.wait()]
    assert not failed, f'failed: {failed}'
    print(f'captures: {CAPTURES}')
    print('PASS interface: menu, pages, orders, lyrics, player, queue, shuffle, repeat, equalizer, sleep timer, saved choices, 3,764 songs in 24 MB')


if __name__ == '__main__':
    main()
