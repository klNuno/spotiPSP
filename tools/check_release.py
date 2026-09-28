"""Boot the release, verify live Spotify startup and capture its PSP framebuffer."""
import argparse
import base64
import hashlib
import json
import re
import subprocess
import sys
import time
from pathlib import Path

import emulator


def check(eboot, out):
    from PIL import Image

    if emulator.STATE.exists():
        raise SystemExit('Stop the private emulator before checking the release')
    out.mkdir(parents=True, exist_ok=True)
    app = emulator.ROOT / 'memstick/PSP/GAME/spotiPSP'
    log = app / 'spotipsp.log'
    log.unlink(missing_ok=True)
    try:
        emulator.launch(eboot.resolve())
        deadline = time.monotonic() + 90
        rows = None
        while time.monotonic() < deadline:
            text = log.read_text(errors='replace') if log.exists() else ''
            match = re.search(r'library HTTP=200 rows=(\d+)', text)
            if 'API ready' in text and 'cspot ready' in text and match:
                rows = int(match[1])
                break
            time.sleep(.5)
        assert rows and rows > 1, 'Release did not authenticate and load the library'
        assert not (app / 'state.json').exists(), 'Release exposed dev state'
        # Draw.cpp uses two 512x272 RGBA framebuffers at the start of PSP VRAM.
        # Read VRAM through PPSSPP, without adding diagnostics to the release.
        emulator.request('cpu.stepping')
        try:
            for index in range(2):
                reply = emulator.request('memory.read', address=0x04000000 + index * 512 * 272 * 4,
                                         size=512 * 272 * 4)
                pixels = base64.b64decode(reply['base64'])
                image = Image.frombytes('RGBA', (512, 272), pixels).convert('RGB').crop((0, 0, 480, 272))
                image.save(out / f'release-frame-{index}.png')
        finally:
            emulator.request('cpu.resume')
        result = {'binary_sha256': hashlib.sha256(eboot.read_bytes()).hexdigest(),
                  'binary_bytes': eboot.stat().st_size,
                  'authenticated': True, 'library_rows': rows, 'dev_state_absent': True,
                  'framebuffers_captured': 2, 'passed': True}
        (out / 'release.json').write_text(json.dumps(result, indent=2))
        print('PASS: ' + json.dumps(result))
    finally:
        subprocess.run([sys.executable, str(Path(__file__).with_name('emulator.py')), 'stop'], check=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--eboot', type=Path, default=Path('build/release/EBOOT.PBP'))
    parser.add_argument('--out', type=Path, default=Path('build/evidence'))
    args = parser.parse_args()
    check(args.eboot, args.out)
