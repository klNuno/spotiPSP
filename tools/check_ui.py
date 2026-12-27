"""Offline: drives the interface with the PSP's buttons on the invented library.

    python3 tools/demo.py build/demo       (needs numpy and pillow, once)
    PPSSPP_HEADLESS=... python3 tools/check_ui.py        (needs a dev build)
"""
import json
import os
import shutil
import subprocess
import time
from pathlib import Path

import psp

STICK = Path(os.environ.get('UI_STICK', psp.ROOT / 'build/run-ui'))
os.environ['PSP_APP'] = str(STICK / 'PSP/GAME/spotiPSP')
from pspctl import APP, command, state, wait_for  # noqa: E402

CAPTURES = psp.ROOT / 'build/evidence/ui'


def start():
    game = psp.install(psp.ROOT / 'build/dev/EBOOT.PBP', STICK)
    (game / 'ui-demo.flag').write_text('play,paused')
    (game / 'state.json').unlink(missing_ok=True)
    shutil.copytree(psp.ROOT / 'build/demo', game / 'demo', dirs_exist_ok=True)
    child = subprocess.Popen([*psp.arguments(STICK, 90, 100), '--realtime', str(game / 'EBOOT.PBP')], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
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


def go(section):
    """Circle opens the menu, Up and Down show each section, Cross goes back in."""
    s = press('circle', lambda s: s['menu_open'])
    while s['section'] != SECTIONS.index(section):
        way = 1 if s['section'] < SECTIONS.index(section) else -1
        s = press('down' if way > 0 else 'up', lambda n, at=s['section'] + way: n['section'] == at)
    return press('cross', lambda s: not s['menu_open'])


def names(s):
    return [i['name'] for i in s['items']]


def uris(s):
    return [i['uri'] for i in s['items']]


def capture(name):
    from PIL import Image
    command('shot')
    CAPTURES.mkdir(parents=True, exist_ok=True)
    Image.open(APP / 'screen.ppm').save(CAPTURES / f'{name}.png')


def main():
    shutil.rmtree(STICK, ignore_errors=True)
    child = start()
    try:
        s = state()
        assert s['section'] == 0 and s['tile'] == 0, 'Home opens first'
        assert press('right')['tile'] == 1 and press('down')['tile'] == 3, 'two columns of playlists'
        press('up')
        s = press('cross', lambda s: not s['is_library'])
        assert s['page'] == 'Evening drive' and s['rows'] == 12, 'a tile opens its playlist'
        assert press('up')['button'] and not press('down')['button'], 'Up from the first song reaches the green button'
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
        orders = []
        for _ in range(4):
            s = press('square')
            orders.append((s['library_sort'], names(s)))
            assert s['items'][0]['uri'] == 'spotify:collection:tracks', 'Liked Songs stays first'
            assert s['selected_uri'] == chosen, 'sorting keeps the selected playlist'
        assert [o for o, _ in orders] == [1, 2, 3, 0] and orders[3][1] == first, 'four orders, then the first again'
        assert orders[0][1][1:] == sorted(first[1:], key=str.casefold), 'A to Z'

        s = press('cross', lambda s: not s['is_library'])
        assert s['rows'] > 3 and not s['error'], 'a playlist opens'
        songs, sources = names(s), [i['source_index'] for i in s['items']]
        s = press('down')
        chosen = s['selected_uri']
        titles = {}
        for _ in range(4):
            s = press('square')
            titles[s['track_sort']] = names(s)
            assert s['selected_uri'] == chosen, 'sorting keeps the selected song'
        assert titles[0] == songs and sources == sorted(sources), 'back to the playlist order'
        assert titles[2] == titles[1][::-1] != songs, 'A to Z, Z to A'
        press('square')
        requests = state()['http_requests']
        s = press('circle', lambda s: s['is_library'])
        assert s['selected'] == 1, 'Back returns to the same playlist'
        s = press('cross', lambda s: not s['is_library'])
        assert s['track_sort'] == 1 and names(s) == titles[1], 'the song order is kept'
        assert s['http_requests'] == requests, 'opening it again uses no network'
        press('circle')

        s = press('select', lambda s: s['player_open'])
        capture('player')
        playing = s['uri']
        s = press('square', lambda s: s['shuffle'])
        assert [press('triangle')['repeat'] for _ in range(4)] == [1, 2, 0, 1], 'repeat list, repeat song, off'
        press('circle', lambda s: not s['player_open'])
        s = go('queue')
        mixed = uris(s)
        assert s['selected_uri'] == playing and s['rows'] == s['queue_size'], 'the queue opens on the playing song'
        s = press('square', lambda s: not s['shuffle'])
        assert sorted(uris(s)) == sorted(mixed) and uris(s) != mixed, 'shuffle off restores the order'
        assert s['selected_uri'] == playing, 'the playing song does not change'
        press('square', lambda s: s['shuffle'])
        capture('queue')
        go('settings')
        s = go('home')
        used = state()['heap_used']
    finally:
        child.terminate()
        child.wait()
    child = start()
    try:
        s = state()
        assert s['shuffle'] and s['repeat'] == 1, 'shuffle and repeat survive a restart'
        go('library')
        press('down')
        s = press('cross', lambda s: not s['is_library'])
        assert s['track_sort'] == 1, 'the song order survives a restart'
        press('circle')
        press('select', lambda s: s['player_open'])
        press('square', lambda s: not s['shuffle'])
        press('square', lambda s: s['shuffle'])
        press('circle', lambda s: not s['player_open'])
        again = uris(go('queue'))
        assert sorted(again) == sorted(mixed) and again != mixed, 'shuffle draws another order at each launch'
    finally:
        child.terminate()
        child.wait()
    print(json.dumps(dict(captures=str(CAPTURES), heap_used=used)))
    print('PASS interface: sorting, selection, cache, player, queue, shuffle, repeat, saved choices')


if __name__ == '__main__':
    main()
