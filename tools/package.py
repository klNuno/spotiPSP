"""Package only the executable and public assets, never runtime credentials."""
import argparse
import hashlib
import json
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

def package(build, destination):
    eboot = build / 'EBOOT.PBP'
    if eboot.read_bytes()[:4] != b'\x00PBP':
        raise SystemExit('Not a PSP EBOOT.PBP')
    files = [(eboot, 'EBOOT.PBP'), (ROOT / 'LICENSE', 'LICENSE'),
             (ROOT / 'THIRD_PARTY.md', 'THIRD_PARTY.md')]
    files += [(p, 'assets/' + p.name) for p in sorted((ROOT / 'assets').iterdir()) if p.is_file()]
    files += [(p, 'licenses/' + p.name) for p in sorted((ROOT / 'licenses').iterdir()) if p.is_file()]
    destination.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(destination, 'w', zipfile.ZIP_DEFLATED) as out:
        for path, name in files:
            out.write(path, 'spotiPSP/' + name)
    digest = hashlib.sha256(destination.read_bytes()).hexdigest()
    destination.with_suffix('.sha256').write_text(digest + '  ' + destination.name + '\n')
    print(json.dumps({'package': str(destination), 'files': len(files), 'sha256': digest}))

if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--build', type=Path, default=ROOT / 'build/release')
    p.add_argument('--out', type=Path, default=ROOT / 'dist/spotiPSP.zip')
    a = p.parse_args()
    package(a.build, a.out)
