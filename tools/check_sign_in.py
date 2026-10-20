"""Verify fresh pairing, saved-account switching and reconnect in muted PPSSPP."""
import argparse
import base64
import http.client
import json
from pathlib import Path
import shutil
import subprocess
import sys
import time

from emulator import STATE, launch
from pairing_client import pairing_form
from pspctl import APP, command, screenshot, wait_for


def stop():
    subprocess.run([sys.executable, str(Path(__file__).with_name('emulator.py')), 'stop'], check=True)


def check(eboot, out):
    if STATE.exists():
        raise RuntimeError('Stop the previous private emulator before this check')
    auth = APP / 'authBlob.json'
    credentials = json.loads(auth.read_bytes())
    out.mkdir(parents=True, exist_ok=True)
    backup = Path(__file__).resolve().parents[1] / '.auth' / f'sign-in-check-{time.time_ns()}'
    backup.mkdir(parents=True)
    preserved = []
    for path in [auth, APP / 'authBlob.json.bak']:
        if path.exists():
            shutil.copy2(path, backup / path.name)
            preserved.append(path.name)

    def request(address, method='GET', target='/spotify_info?action=getInfo', body=None):
        host, port = address.rsplit(':', 1)
        connection = http.client.HTTPConnection(host, int(port), timeout=8)
        try:
            connection.request(method, target, body,
                               {'Content-Type': 'application/x-www-form-urlencoded'} if body else {})
            response = connection.getresponse()
            return response.status, json.loads(response.read())
        finally:
            connection.close()

    def ready():
        return wait_for(lambda s: s['status'] == 3 and s['token'] and s['rows'] > 1 and not s['busy'], 120)

    def boot():
        launch(eboot.resolve())
        until=time.monotonic()+20
        while not (APP/'state.json').exists() and time.monotonic()<until:
            time.sleep(.1)
        if not (APP/'state.json').exists():
            raise RuntimeError('Development app did not publish startup state')

    try:
        for name in preserved:
            (APP / name).unlink()
        boot()
        state = wait_for(lambda s: s['status'] == -2 and s['pairing_address'], 45)
        screenshot(out / 'pairing.png')
        address = state['pairing_address']
        status, info = request(address)
        assert status == 200 and info['remoteName'] == 'spotiPSP'
        status, reply = request(address, 'POST', '/spotify_info', b'action=addUser&blob=bad')
        assert status == 400 and reply['status'] == 102 and not auth.exists()
        command('button', index=0x4000)
        state = wait_for(lambda s: s['status'] == -2 and s['pairing_address'] and s['pairing_address'] != address)
        address = state['pairing_address']
        status, info = request(address)
        assert status == 200
        status, reply = request(address, 'POST', '/spotify_info?action=addUser', pairing_form(info, credentials))
        assert status == 200 and reply['status'] == 101
        state = ready()
        assert state['credentials_saved'] and auth.exists()
        saved = json.loads(auth.read_bytes())
        assert saved['username'] == credentials['username'] and saved['authData']
        screenshot(out / 'paired-library.png')
        stop()

        boot()
        wait_for(lambda s: s['status'] == -6, 45)
        screenshot(out / 'saved-account.png')
        command('button', index=0x8000)
        state=wait_for(lambda s: s['status'] == -2 and s['saved_account'])
        screenshot(out / 'change-account.png')
        previous=auth.read_bytes()
        status, info=request(state['pairing_address'])
        rejected=dict(credentials, authType=1, authData=base64.b64encode(b'invalid-test-credential').decode())
        status, reply=request(state['pairing_address'], 'POST', '/spotify_info', pairing_form(info, rejected))
        assert status==200 and reply['status']==101
        wait_for(lambda s: s['status']==-3, 90)
        assert auth.read_bytes()==previous
        screenshot(out / 'rejected-account.png')
        command('button', index=0x8000)
        wait_for(lambda s: s['status']==-2 and s['saved_account'])
        command('button', index=0x2000)
        ready()
        stop()

        boot()
        ready()
        stop()
        auth.write_text('{}')
        boot()
        wait_for(lambda s: s['status'] == -2 and not s['saved_account'], 45)
        stop()
        report = dict(fresh_pairing=True, malformed_request_rejected=True, retry=True,
                      credentials_saved=True, account_switch_cancel=True, automatic_reconnect=True,
                      rejected_pairing_preserves_account=True,
                      invalid_saved_account_recovery=True, physical_phone_discovery_verified=False)
        (out / 'sign-in.json').write_text(json.dumps(report, indent=2) + '\n')
        print('PASS sign-in: fresh encrypted pairing, saved account, rejected-account recovery, switch/cancel, automatic reconnect, invalid-file recovery')
    finally:
        if STATE.exists():
            stop()
        for path in [auth, APP / 'authBlob.json.bak']:
            path.unlink(missing_ok=True)
            if path.name in preserved:
                shutil.copy2(backup / path.name, path)
        # Retain the private backup if a restoration failed; otherwise remove it.
        root=Path(__file__).resolve().parents[1]
        if not backup.resolve().is_relative_to(root.resolve()):
            raise RuntimeError('Private backup resolved outside the checkout')
        shutil.rmtree(backup)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--eboot', type=Path, default=Path('build/dev/EBOOT.PBP'))
    parser.add_argument('--out', type=Path, default=Path('build/evidence/sign-in'))
    args = parser.parse_args()
    check(args.eboot, args.out)
