"""Install the pinned Windows PPSSPP build into this project's build directory."""
import hashlib
import io
import os
import urllib.request
import zipfile
from pathlib import Path

VERSION = '1.20.4'
URL = f'https://github.com/hrydgard/ppsspp/releases/download/v{VERSION}/PPSSPP-v{VERSION}-Windows-x64.zip'
SHA256 = 'fbc9cd2f5131b159a92424e5c458c35ce43ba603cdded64dfc98e4bd4f17ff93'
ROOT = Path(os.environ.get('PPSSPP_ROOT', Path(__file__).resolve().parents[1] / 'build/ppsspp'))

def install():
    if os.name != 'nt':
        raise SystemExit('This hidden-desktop emulator helper requires Windows')
    if (ROOT / 'harness.json').exists():
        raise SystemExit('Stop the private emulator before installing')
    with urllib.request.urlopen(URL, timeout=60) as response:
        data = response.read()
    if hashlib.sha256(data).hexdigest() != SHA256:
        raise SystemExit('PPSSPP archive checksum mismatch')
    ROOT.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        for info in archive.infolist():
            target = (ROOT / info.filename).resolve()
            if not target.is_relative_to(ROOT.resolve()):
                raise SystemExit('Unsafe archive path')
        archive.extractall(ROOT)
    print(f'PPSSPP {VERSION} installed at {ROOT}')

if __name__ == '__main__':
    install()
