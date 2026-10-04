"""Check normal controller sorting, cached browsing and Cross-to-play in PPSSPP."""
import argparse
import json
import time
from pathlib import Path
from pspctl import command, state, wait_for


def check(out, playback=True):
    out.mkdir(parents=True, exist_ok=True)
    command('library')
    s = wait_for(lambda s: not s['busy'] and s['is_library'])
    assert s['rows'] > 1 and not s['error'], 'Library failed'
    original_sort, bitrate = s['library_sort'], s['bitrate']
    command('row', index=1)
    chosen = state()['items'][1]['uri']
    requests = state()['http_requests']
    modes = []
    for _ in range(4):
        command('button', index=32768)  # Square, through the normal handler.
        s = state()
        assert s['items'][0]['uri'] == 'spotify:collection:tracks', 'Liked Songs moved'
        # Selection can move beyond the 50 diagnostic rows, so compare when visible.
        if s['selected'] < len(s['items']):
            assert s['items'][s['selected']]['uri'] == chosen, 'Sorting changed selection'
        assert s['bitrate'] == bitrate, 'Library sort changed audio quality'
        modes.append(s['library_sort'])
    assert set(modes) == {0, 1, 2, 3} and modes[-1] == original_sort
    assert state()['http_requests'] == requests, 'Sort used the network'
    # Return to Spotify order to exercise the same playlist after restart.
    while state()['library_sort'] != 0:
        command('button', index=32768)
    command('open', index=1)
    s = wait_for(lambda s: not s['busy'] and s['rows'] > 0, 120)
    assert not s['error'] and not s['items'][0]['name'].startswith('Track ')
    count = s['rows']
    if count > 24:
        command('row', index=20)
        s = wait_for(lambda s: not s['busy'] and s['selected'] == 20)
        assert not s['items'][20]['name'].startswith('Track '), 'Next metadata window failed'
    requests = state()['http_requests']
    command('library')
    wait_for(lambda s: not s['busy'])
    command('open', index=1)
    s = wait_for(lambda s: not s['busy'])
    assert s['rows'] == count and s['http_requests'] == requests, 'Warm browse missed cache'
    result = {'sort_modes': modes, 'selection_preserved': True,
              'warm_requests': s['http_requests'] - requests, 'playlist_rows': count,
              'cache_bytes': s['browse_cache_bytes']}
    if playback:
        assert not s['browsing_only'], 'Remove network-only.flag before checking audio'
        initial = s.get('pcm_bytes', 0)
        command('button', index=16384)  # Cross, through the normal handler.
        s = wait_for(lambda s: s.get('pcm_bytes', 0) > initial + 176400 * 3
                     and s.get('nonzero_blocks', 0) > 0 and not s['loading'], 120)
        assert not s['playback_error'], 'Cross-to-play failed'
        command('button', index=8)
        wait_for(lambda s: s['paused'])
        time.sleep(.5)
        pcm = state()['pcm_bytes']
        time.sleep(2)
        assert state()['pcm_bytes'] == pcm, 'Start did not stop PCM'
        result['cross_audio_and_start_pause'] = True
    command('library')
    wait_for(lambda s: not s['busy'])
    requests = state()['http_requests']
    command('button', index=1)  # Select forces a fresh library.
    s = wait_for(lambda s: not s['busy'] and s['is_library'])
    assert s['http_requests'] > requests and not s['error'], 'Refresh did not refetch'
    assert s['browse_cache_bytes'] == 0, 'Refresh retained stale cached lists'
    result['refresh'] = True
    result['passed'] = True
    (out / 'usability.json').write_text(json.dumps(result, indent=2))
    print('PASS usability: ' + json.dumps(result))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, default=Path('build/evidence'))
    parser.add_argument('--browsing-only', action='store_true')
    args = parser.parse_args()
    try:
        check(args.out, not args.browsing_only)
    finally:
        if not args.browsing_only:
            command('localpause')
