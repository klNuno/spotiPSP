"""Check playlist title ordering and playback options through normal PSP controls."""
import argparse
import json
from pathlib import Path
from pspctl import command, state, wait_for, screenshot


def check(out, playback=True):
    out.mkdir(parents=True, exist_ok=True)
    command('library')
    wait_for(lambda s: not s['busy'] and s['is_library'])
    while state()['library_sort'] != 0:
        command('button', index=32768)
    command('open', index=1)
    s = wait_for(lambda s: not s['busy'] and s['rows'] > 0, 240)
    while s['track_sort'] != 0:
        command('button', index=32768)
        s = wait_for(lambda s: not s['busy'], 240)
    command('row', index=min(3, s['rows'] - 1))
    s = wait_for(lambda s: not s['busy'])
    occurrence, chosen = s['selected_source'], s['selected_uri']
    rate = s['bitrate']
    modes = []
    for mode in (1, 2, 3, 0):
        command('button', index=32768)
        s = wait_for(lambda s: not s['busy'], 240)
        assert s['track_sort'] == mode and not s['error'], 'Track sorting failed'
        assert s['selected_source'] == occurrence and s['selected_uri'] == chosen, 'Sort changed the selected occurrence'
        assert s['bitrate'] == rate, 'Track sort changed quality'
        assert not any(i['name'].startswith('Track ') for i in s['items']), 'Sorting left unnamed rows'
        screenshot(out / f'track-sort-{mode}.png')
        modes.append(mode)
    assert [i['source_index'] for i in s['items']] == list(range(len(s['items']))), 'Spotify order was not restored'
    # A prepared list can be reopened with its complete title snapshot.
    command('button', index=32768)
    wait_for(lambda s: not s['busy'], 240)
    requests = state()['http_requests']
    command('library')
    wait_for(lambda s: not s['busy'])
    command('open', index=1)
    s = wait_for(lambda s: not s['busy'], 240)
    assert s['http_requests'] == requests, 'Sorted warm reopening downloaded titles again'
    assert s['track_sort'] == 1, 'Track preference was lost on reopen'
    result = {'modes': modes, 'occurrence_retained': True, 'warm_requests': 0, 'rows': s['rows']}
    if playback:
        assert s['rows']>1
        command('row', index=0)
        chosen, following = state()['items'][0]['uri'], state()['items'][1]['uri']
        before = state()['pcm_bytes']
        command('button', index=16384)
        s = wait_for(lambda s: s['uri'] == chosen and not s['loading'] and s['pcm_bytes'] > before + 176400 * 3, 120)
        assert not s['playback_error'], 'Sorted Cross-to-play failed'
        # Reordering the screen must not change the already playing queue.
        command('button', index=32768)
        wait_for(lambda s: not s['busy'])
        command('button', index=512)  # R, skip in the existing A-Z queue.
        s = wait_for(lambda s: s['uri'] == following and not s['loading'] and not s['paused'], 120)
        assert not s['playback_error'], 'Sorted queue order changed after display sorting'
        command('button', index=8)
        wait_for(lambda s: s['paused'])
        result['sorted_playback_and_queue_snapshot'] = True
    command('button', index=1)
    wait_for(lambda s: s['options_open'])
    screenshot(out / 'playback-options.png')
    if not state()['browsing_only']:
        command('button', index=16384)
        wait_for(lambda s: s['bitrate'] != rate)
        command('button', index=16384)
        wait_for(lambda s: s['bitrate'] == rate)
    command('button', index=8192)
    wait_for(lambda s: not s['options_open'])
    result['quality_menu'] = not state()['browsing_only']
    result['passed'] = True
    (out / 'track-sort.json').write_text(json.dumps(result, indent=2))
    print('PASS track sorting: ' + json.dumps(result), flush=True)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--out', type=Path, default=Path('build/evidence/track-sort'))
    p.add_argument('--browsing-only', action='store_true')
    a = p.parse_args()
    check(a.out, not a.browsing_only)
