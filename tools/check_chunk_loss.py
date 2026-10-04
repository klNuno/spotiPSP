"""Verify that an unanswered audio chunk request no longer freezes the next track.

A PSP-3000 hung on "Chunk not loaded, waiting" after the end chunk of the next
track got no reply. The dev build drops the reply to the Nth chunk registered
after arming; the second chunk of a load is that end chunk.
"""
import argparse
import hashlib
import json
import time
from pathlib import Path
from pspctl import APP, command, state, wait_for


def log_text():
    path = APP / 'spotipsp.log'
    return path.read_text(errors='replace') if path.exists() else ''


def check(out):
    command('search', 'Daft Punk')
    wait_for(lambda s: not s['busy'] and s['rows'] > 2)
    command('quality', index=96)
    before = state()['pcm_bytes']
    command('play', index=0)
    wait_for(lambda s: not s['loading'] and s['pcm_bytes'] > before + 176400, 20)
    # Pause first so no load-ahead request of this track is the one dropped.
    command('localpause')
    time.sleep(1)
    command('chunkdrop', index=2)
    started = time.monotonic()
    before = state()['pcm_bytes']
    command('play', index=1)
    wait_for(lambda s: not s['loading'] and s['pcm_bytes'] > before + 2 * 176400, 60)
    recovered = round(time.monotonic() - started, 1)
    time.sleep(0.5)
    text = log_text()
    assert 'will be dropped' in text, 'Injection did not arm'
    assert 'timed out, requesting it again' in text, 'Lost chunk was not requested again'
    report = {'binary_sha256': hashlib.sha256((APP / 'EBOOT.PBP').read_bytes()).hexdigest(),
              'dropped_chunk': 'end chunk of the next track', 'recovered_seconds': recovered,
              'timeout_logged': True, 'passed': True}
    (out / 'chunk-loss.json').write_text(json.dumps(report, indent=2))
    print('PASS chunk loss: ' + json.dumps(report))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, default=Path('build/evidence'))
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    try:
        check(args.out)
    finally:
        command('chunkdrop', index=0)
        command('localpause')
