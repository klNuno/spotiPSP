"""Verify that a rejected HTTPS certificate blocks playback startup and can recover."""
import argparse
import datetime
import json
from pathlib import Path
import subprocess
import sys
import time

from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import rsa
from cryptography.x509.oid import NameOID

from emulator import STATE, launch
from pspctl import APP, command, wait_for


def check(eboot, out):
    if STATE.exists():
        raise RuntimeError('Stop the previous private emulator first')
    out.mkdir(parents=True, exist_ok=True)
    ca = APP / 'assets/cacert.pem'
    original = (Path(__file__).resolve().parents[1] / 'assets/cacert.pem').read_bytes()
    flag = APP / 'network-only.flag'
    original_flag = flag.read_bytes() if flag.exists() else None
    flag.unlink(missing_ok=True)
    def stop():
        subprocess.run([sys.executable, str(Path(__file__).with_name('emulator.py')), 'stop'], check=True)
    def boot():
        launch(eboot.resolve())
        until = time.monotonic() + 20
        while not (APP / 'state.json').exists() and time.monotonic() < until:
            time.sleep(.1)
        if not (APP / 'state.json').exists():
            raise RuntimeError('Development app did not publish startup state')
    def capture(path):
        from PIL import Image
        command('shot')
        Image.open(APP / 'screen.ppm').save(path)
    key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
    name = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, 'spotiPSP test root')])
    now = datetime.datetime.now(datetime.timezone.utc)
    untrusted = (x509.CertificateBuilder().subject_name(name).issuer_name(name)
                 .public_key(key.public_key()).serial_number(1)
                 .not_valid_before(now - datetime.timedelta(days=1))
                 .not_valid_after(now + datetime.timedelta(days=1))
                 .add_extension(x509.BasicConstraints(ca=True, path_length=None), critical=True)
                 .sign(key, hashes.SHA256()).public_bytes(serialization.Encoding.PEM))
    try:
        boot()
        wait_for(lambda s: s['status'] == -6, 30)
        ca.write_bytes(untrusted)
        command('button', index=0x4000)
        state = wait_for(lambda s: s['status'] == -8, 60)
        assert not state['token'] and 'pcm_bytes' not in state
        log = (APP / 'spotipsp.log').read_text(errors='replace')
        assert 'tls_verify=' in log and 'transport failure code=60' in log
        assert 'audio channel=' not in log and 'cspot ready' not in log
        capture(out / 'certificate-rejected.png')
        ca.write_bytes(original)
        command('button', index=0x4000)
        state = wait_for(lambda s: s['status'] == 3 and s['token'] and s['rows'] > 1 and not s['busy'], 90)
        report = dict(certificate_rejected=True, playback_not_started=True,
                      normal_x_retry_recovers=True, library_rows=state['rows'],
                      physical_hardware_verified=False)
        stop()
        flag.write_bytes(b'')
        boot()
        state = wait_for(lambda s: s['status'] == 3 and s['browsing_only'] and not s['busy'] and s['rows'] > 1, 90)
        assert 'pcm_bytes' not in state
        command('button', index=1)  # Select must not transfer playback.
        command('play', index=0)
        log = (APP / 'spotipsp.log').read_text(errors='replace')
        assert 'diagnostic mode: browsing only' in log
        assert 'audio channel=' not in log and 'cspot ready' not in log
        capture(out / 'browsing-only.png')
        report['browsing_mode_no_audio_or_transfer'] = True
        (out / 'account-api.json').write_text(json.dumps(report, indent=2) + '\n')
        print('PASS account API: TLS rejection blocks playback, X retry restores library, browsing mode never starts audio')
    finally:
        ca.write_bytes(original)
        if STATE.exists():
            stop()
        flag.unlink(missing_ok=True)
        if original_flag is not None:
            flag.write_bytes(original_flag)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--eboot', type=Path, default=Path('build/dev/EBOOT.PBP'))
    parser.add_argument('--out', type=Path, default=Path('build/evidence/account-api'))
    args = parser.parse_args()
    check(args.eboot, args.out)
