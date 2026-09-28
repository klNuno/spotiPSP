"""Verify PCM transport, cover art and optional paused Connect transfer."""
import argparse
import hashlib
import json
import time
from pathlib import Path
from pspctl import APP, command, state, wait_for, screenshot

def expect_remote_seek(remote, position):
    try:
        return wait_for(lambda s: s['connect']['active'] == remote and abs(s['connect']['position_ms']-position) < 1500, 15)
    except TimeoutError:
        raise AssertionError(f"Remote seek expected {position} ms, got {state()['connect']['position_ms']} ms") from None

def check(out, remote, muted_peer=False):
    out.mkdir(parents=True, exist_ok=True)
    result = {'binary_sha256': hashlib.sha256((APP / 'EBOOT.PBP').read_bytes()).hexdigest(),
              'remote_requested': bool(remote)}
    # A full album gives the receiving player a resolvable Spotify context.
    # A local search queue has no persistent context to transfer.
    command('search', 'Daft Punk Discovery', 2)
    wait_for(lambda s: not s['busy'] and s['rows'] > 2)
    command('open', index=0)
    wait_for(lambda s: not s['busy'] and s['rows'] > 2)
    command('quality', index=96)
    initial = state().get('pcm_bytes', 0)
    command('play', index=0)
    s = wait_for(lambda s: s.get('pcm_bytes', 0) > initial + 176400 * 3 and s['cover'])
    original_uri = s['uri']
    local_device = wait_for(lambda s: s['connect']['device'] == 'spotiPSP')['connect']['active']
    screenshot(out / 'playing.png')
    command('button', index=8)  # PSP_CTRL_START, through the regular UI handler.
    s = wait_for(lambda s: s['paused'])
    time.sleep(.5)
    pcm = state()['pcm_bytes']
    time.sleep(2)
    assert state()['pcm_bytes'] == pcm, 'PCM continued during pause'
    result['start_handler_pauses_pcm'] = True
    command('resume')
    wait_for(lambda s: s['pcm_bytes'] > pcm + 176400)
    result['resume'] = True
    command('seek_to', index=45000)
    wait_for(lambda s: not s['loading'] and 45000 <= s['position_ms'] < 60000)
    result['seek'] = True
    command('skip_next')
    wait_for(lambda s: s['uri'] != original_uri and not s['loading'])
    result['next'] = True
    command('skip_prev')
    wait_for(lambda s: s['uri'] == original_uri and not s['loading'])
    result['previous'] = True
    command('localpause')
    wait_for(lambda s: s['paused'])
    if remote:
        command('transfer', remote)
        wait_for(lambda s: s['connect']['active'] == remote and not s['connect']['playing'])
        command('seek_to', index=20000)
        wait_for(lambda s: s['connect']['active'] == remote and abs(s['connect']['position_ms']-20000) < 1500)
        screenshot(out / 'remote.png')
        result['remote_paused_transfer_and_seek'] = True
        command('library')
        wait_for(lambda s: not s['busy'])
        command('button', index=128)  # Left seeks the active device back 10 seconds.
        expect_remote_seek(remote, 10000)
        command('button', index=32)  # Right seeks it forward again.
        expect_remote_seek(remote, 20000)
        result['remote_seek_buttons'] = True
        if muted_peer:
            command('button', index=8)
            wait_for(lambda s: s['connect']['active'] == remote and s['connect']['playing'])
            time.sleep(2)
            command('button', index=8)
            wait_for(lambda s: s['connect']['active'] == remote and not s['connect']['playing'])
            result['remote_start_handler_resume_pause'] = True
            track = state()['connect']['track']
            command('button', index=512)
            wait_for(lambda s: s['connect']['active'] == remote and s['connect']['track'] and s['connect']['track'] != track)
            # Spotify restarts the current track on Previous after a few
            # seconds. Pause and rewind first so this checks queue navigation.
            if state()['connect']['playing']:
                command('pause')
                wait_for(lambda s: not s['connect']['playing'])
            command('seek_to', index=0)
            expect_remote_seek(remote, 0)
            command('button', index=256)
            try:
                wait_for(lambda s: s['connect']['active'] == remote and s['connect']['track'] == track)
            except TimeoutError:
                raise AssertionError(f"Previous expected {track}, got {state()['connect']['track']}") from None
            if state()['connect']['playing']:
                command('pause')
                wait_for(lambda s: not s['connect']['playing'])
            result['remote_skip_buttons'] = True
        command('here')
        wait_for(lambda s: s['connect']['active'] == local_device)
        result['transfer_here'] = True
    result['passed'] = True
    (out / 'playback.json').write_text(json.dumps(result, indent=2))
    print('PASS: ' + json.dumps(result))

if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--out', type=Path, default=Path('build/evidence'))
    p.add_argument('--remote', help='Device ID for a silent, paused Connect transfer test')
    p.add_argument('--peer', type=Path, help='librespot executable for a disposable, inaudible Connect peer')
    args = p.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    report = args.out / 'playback.json'
    report.write_text(json.dumps({'passed': False, 'status': 'running'}))
    try:
        if args.peer:
            from connect_peer import verification_peer
            with verification_peer(args.peer) as peer:
                check(args.out, peer, muted_peer=True)
        else:
            check(args.out, args.remote)
    except BaseException as error:
        report.write_text(json.dumps({'passed': False, 'error': str(error)}, indent=2))
        raise
    finally:
        command('localpause')
