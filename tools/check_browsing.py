"""Exercise real Spotify browsing while playback can continue independently."""
import argparse
import json
from pathlib import Path
from pspctl import command, screenshot, state, wait_for

def check(out):
    out.mkdir(parents=True, exist_ok=True)
    results = {}
    command('library')
    s = wait_for(lambda s: not s['busy'])
    assert not s['error'] and s['rows'] > 0, s['error']
    results['library_rows'] = s['rows']
    screenshot(out / 'library.png')
    command('open', index=0)
    s = wait_for(lambda s: not s['busy'], 120)
    assert not s['error'] and s['rows'] > 0, 'Liked Songs failed'
    assert not s['items'][0]['name'].startswith('Track '), 'Metadata did not resolve'
    results['liked_rows'] = s['rows']
    screenshot(out / 'liked.png')
    for kind in range(4):
        command('search', 'Daft Punk', kind)
        s = wait_for(lambda s: not s['busy'])
        assert not s['error'] and s['rows'] > 0, f'Search kind {kind} failed'
        results[f'search_{kind}'] = s['rows']
        if kind == 0:
            screenshot(out / 'search.png')
        if kind in (1, 2, 3):
            command('open', index=0)
            s = wait_for(lambda s: not s['busy'], 90)
            assert not s['error'] and s['rows'] > 0, f'Open search kind {kind} failed'
            results[f'open_{kind}'] = s['rows']
    command('library')
    wait_for(lambda s: not s['busy'])
    results['passed'] = True
    (out / 'browsing.json').write_text(json.dumps(results, indent=2))
    print('PASS: ' + json.dumps(results))

if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--out', type=Path, default=Path('build/evidence'))
    check(p.parse_args().out)
