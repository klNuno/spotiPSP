"""Provide a real Connect peer whose audio is discarded instead of played."""
import json
import os
import secrets
import subprocess
from contextlib import contextmanager
from pathlib import Path

from pspctl import APP, wait_for

@contextmanager
def verification_peer(executable):
    # librespot derives its device ID from this name. Isolate server-side
    # queue history from earlier verification runs.
    name = 'spotiPSP verification ' + secrets.token_hex(4)
    cache = Path(__file__).resolve().parents[1] / '.auth/connect-peer'
    cache.mkdir(parents=True, exist_ok=True)
    stored = json.loads((APP / 'authBlob.json').read_text())
    destination = cache / 'credentials.json'
    destination.write_text(json.dumps({'username': stored['username'],
                                      'auth_type': stored['authType'],
                                      'auth_data': stored['authData']}))
    if os.name != 'nt':
        destination.chmod(0o600)
    env = dict(os.environ)
    env.pop('LIBRESPOT_ACCESS_TOKEN', None)
    flags = subprocess.CREATE_NO_WINDOW | subprocess.BELOW_NORMAL_PRIORITY_CLASS if os.name == 'nt' else 0
    with (cache / 'peer.log').open('wb') as log:
        process = subprocess.Popen([str(executable), '--cache', str(cache), '--tmp', str(cache),
                                    '--disable-audio-cache', '--disable-discovery', '--backend', 'pipe',
                                    '--name', name, '--initial-volume', '0', '--bitrate', '96',
                                    '--autoplay', 'off'], env=env, stdout=subprocess.DEVNULL,
                                   stderr=log, creationflags=flags)
        try:
            def peer_id(current):
                if process.poll() is not None:
                    raise RuntimeError('Connect peer exited; inspect .auth/connect-peer/peer.log')
                for item in current['connect']['devices'].split(', '):
                    ident, _, description = item.partition('=')
                    if description.startswith(name + '/'):
                        return ident
                return None

            current = wait_for(peer_id, 60)
            yield peer_id(current)
        finally:
            process.terminate()
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
