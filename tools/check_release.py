"""Offline: runs the release from its package, as a memory stick would hold it.

    python3 tools/package.py && PPSSPP_HEADLESS=... python3 tools/check_release.py

Started with R held it must run the hardware test and save the results;
without network it must say so. A release writes no development file.
"""
import argparse
import hashlib
import json
import shutil
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import psp


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--package', type=Path, default=psp.ROOT / 'dist/spotiPSP.zip')
    p.add_argument('--out', type=Path, default=psp.ROOT / 'build/evidence/release')
    a = p.parse_args()
    shutil.rmtree(a.out, ignore_errors=True)
    with zipfile.ZipFile(a.package) as package:
        package.extractall(a.out)
    eboot = a.out / 'spotiPSP/EBOOT.PBP'

    def boot(name, seconds, press, shot):
        return psp.run(eboot, a.out / name, seconds, press=press, shots=[f'{shot}:{a.out / name}.png'], timeout=100)
    with ThreadPoolExecutor() as pool:
        test = pool.submit(boot, 'hardware-test', 45, ['0:r:1.5', '43:cross'], 44.5)
        plain = pool.submit(boot, 'start', 8, [], 7)
        test, plain = test.result(), plain.result()
    results = json.loads((test / 'hardware-test.json').read_text())
    assert not [k for k in results if k.endswith('checksum')], 'the decoder gives the expected samples'
    assert results['play_gaps'] == 0 and results['play_blocks'] > 800, 'twenty seconds of sound without a gap'
    for game in test, plain:
        assert (game / 'spotipsp.log').exists() and not (game / 'state.json').exists(), 'no development file'
    print(json.dumps(dict(eboot_bytes=eboot.stat().st_size, sha256=hashlib.sha256(eboot.read_bytes()).hexdigest(), captures=str(a.out))))
    print('PASS release: runs from its package, hardware test saved')


if __name__ == '__main__':
    main()
