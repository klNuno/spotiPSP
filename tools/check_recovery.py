"""Offline: what the interface does when things change under it, on the invented library.

A still screen is not drawn again, a cover lost with the Wi-Fi comes back, a
chosen tile follows its playlist, a jump stays in its song.

    PPSSPP_HEADLESS=... python3 tools/check_recovery.py        (needs a dev build)
"""
import os
import shutil
import time

import psp

os.environ['UI_STICK'] = str(psp.ROOT / 'build/run-recovery')
from check_ui import STICK, capture, go, press, start, names  # noqa: E402
from pspctl import APP, command, state, wait_for  # noqa: E402

failures = []


def check(ok, what):
    print('ok  ' if ok else 'FAIL', what, flush=True)
    if not ok:
        failures.append(what)


def drawn(seconds):
    """Pictures of the screen made while nothing happens."""
    command('button', index=0)
    before = state()['frames_built']
    time.sleep(seconds)
    command('button', index=0)
    return state()['frames_built'] - before


def main():
    shutil.rmtree(STICK, ignore_errors=True)
    child = start()
    try:
        # A tile moves to the front once its playlist plays.
        press('right')
        press('cross', lambda s: s['page'] == 'Evening drive' and not s['is_library'])
        press('cross')
        press('circle', lambda s: s['is_library'])
        s = press('cross', lambda s: not s['is_library'])
        check(s['page'] == 'Evening drive', f"the tile chosen before still opens its playlist (got {s['page']})")
        press('circle', lambda s: s['is_library'])

        # Past a long title before it slides, then nothing moves.
        s = go('library')
        while s['items'][s['selected']]['name'] != 'Harbour':
            s = press('down')
        s = press('cross', lambda s: not s['is_library'])
        long = next(i for i, n in enumerate(names(s)) if len(n) > 50)
        while state()['selected'] < long:
            press('down')
        press('down')
        time.sleep(1.5)
        still = drawn(1.5)
        check(still < 20, f'a still screen rests after a long title ({still} pictures in 1.5 s)')
        press('up')
        time.sleep(1.2)
        sliding = drawn(1)
        check(sliding > 25, f'a long title slides ({sliding} pictures in 1 s)')
        time.sleep(7)
        still = drawn(1.5)
        check(still < 20, f'and rests once back ({still} pictures in 1.5 s)')

        # The Wi-Fi goes, a cover fails, the Wi-Fi comes back.
        covers = APP / 'demo'
        (covers / '4.jpg').rename(covers / 'away.jpg')
        command('trouble', index=1)
        command('song', value='demo:4.jpg')
        s = wait_for(lambda s: not s['cover'], 5)
        time.sleep(1)
        (covers / 'away.jpg').rename(covers / '4.jpg')
        time.sleep(1)
        command('trouble', index=0)
        time.sleep(2)
        check(state()['cover'], 'a cover lost with the Wi-Fi comes back with it')

        # A jump waits 0.4 s for the thumb to rest; the next song starts meanwhile.
        press('select', lambda s: s['player_open'])
        command('button', index=psp.BUTTONS['right'])
        command('song', value='demo:5.jpg')
        time.sleep(1.5)
        command('button', index=0)
        at = state()['position_ms']
        check(at < 5000, f'a jump does not land in the next song (at {at} ms)')
        press('right')
        time.sleep(1.5)
        command('button', index=0)
        at = state()['position_ms']
        check(9000 < at < 12000, f'a jump lands in its own song (at {at} ms)')
        press('circle', lambda s: not s['player_open'])
        press('circle', lambda s: s['is_library'])
        go('settings')
        press('down')
        time.sleep(.3)
        capture('settings')
    finally:
        child.terminate()
        child.wait()
    if failures:
        raise SystemExit(f'{len(failures)} failed')
    print('PASS recovery: a still screen rests, covers come back, tiles keep their playlist, jumps keep their song')


if __name__ == '__main__':
    main()
