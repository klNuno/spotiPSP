"""Verify that the browsing-only mode never starts audio or a transfer. Needs a signed-in account.

Certificate refusals are checked offline by check_tls.py.
"""
import argparse
import json
import time
from pathlib import Path

from emulator import STATE, launch, stop
from pspctl import APP, command, screenshot, wait_for


def check(eboot, out):
    if STATE.exists():
        raise RuntimeError('Stop the previous private emulator first')
    out.mkdir(parents=True, exist_ok=True)
    flag = APP / 'network-only.flag'
    kept = flag.exists()
    APP.mkdir(parents=True, exist_ok=True)
    flag.touch()
    try:
        launch(eboot.resolve())
        until = time.monotonic() + 20
        while not (APP / 'state.json').exists() and time.monotonic() < until:
            time.sleep(.1)
        state = wait_for(lambda s: s['status'] == 3 and s['browsing_only'] and not s['busy'] and s['rows'] > 1, 90)
        assert 'pcm_bytes' not in state
        command('here')     # Must not transfer playback.
        command('play', index=0)
        log = (APP / 'spotipsp.log').read_text(errors='replace')
        assert 'diagnostic mode: browsing only' in log
        assert 'audio channel=' not in log and 'cspot ready' not in log
        screenshot(out / 'browsing-only.png')
        (out / 'account-api.json').write_text(json.dumps(dict(browsing_mode_no_audio_or_transfer=True, library_rows=state['rows']), indent=2) + '\n')
        print('PASS account API: browsing mode never starts audio')
    finally:
        stop()
        if not kept:
            flag.unlink(missing_ok=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--eboot', type=Path, default=Path('build/dev/EBOOT.PBP'))
    parser.add_argument('--out', type=Path, default=Path('build/evidence/account-api'))
    args = parser.parse_args()
    check(args.eboot, args.out)
