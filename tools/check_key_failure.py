"""Verify bounded audio-key retry, visible failure and subsequent recovery."""
import argparse
import hashlib
import json
from pathlib import Path
from pspctl import APP, command, state, wait_for, screenshot


def check(out):
    out.mkdir(parents=True, exist_ok=True)
    command('search', 'Daft Punk')
    wait_for(lambda s: not s['busy'] and s['rows'] > 2)
    command('quality', index=96)
    command('keyfail', index=1)
    before = state()['pcm_bytes']
    command('play', index=0)
    wait_for(lambda s: not s['loading'] and s['pcm_bytes'] > before + 176400, 30)     # asked again after 10 s
    command('localpause')
    command('keyfail', index=4)
    command('play', index=1)
    waiting = wait_for(lambda s: s.get('playback_error') and s['loading'], 15)
    assert 'in a moment' in waiting['playback_error']
    # Asked again after 10, 20 and 30 s, then given up.
    failed = wait_for(lambda s: 'refused' in s.get('playback_error', '') and not s['loading'], 80)
    assert '2' in failed['playback_error']
    screenshot(out / 'audio-key-error.png')
    command('keyfail', index=0)
    before = state()['pcm_bytes']
    command('play', index=0)
    wait_for(lambda s: not s['loading'] and not s.get('playback_error') and s['pcm_bytes'] > before + 176400, 45)
    report = {'binary_sha256': hashlib.sha256((APP / 'EBOOT.PBP').read_bytes()).hexdigest(),
              'single_refusal_retried': True, 'four_refusals_stop_loading': True,
              'error_visible': True, 'subsequent_play_recovers': True, 'passed': True}
    (out / 'key-failure.json').write_text(json.dumps(report, indent=2))
    print('PASS: ' + json.dumps(report))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, default=Path('build/evidence'))
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    report = args.out / 'key-failure.json'
    report.write_text(json.dumps({'passed': False, 'status': 'running'}))
    try:
        check(args.out)
    except BaseException as error:
        report.write_text(json.dumps({'passed': False, 'error': str(error)}, indent=2))
        raise
    finally:
        command('keyfail', index=0)
        command('localpause')
