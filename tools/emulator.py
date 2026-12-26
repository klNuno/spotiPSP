"""Keep one PPSSPPHeadless running, without window or sound, for the live checks.

    python3 tools/emulator.py run build/dev/EBOOT.PBP
    python3 tools/emulator.py shot|press|status|stop

PPSSPP_HEADLESS names the emulator (tools/build_emulator.sh builds it),
PPSSPP_ROOT the folder that holds its memory stick (default build/ppsspp).
For a scripted run without account or network, use tools/psp.py.
"""
import argparse
import json
import os
import signal
import subprocess
import time
from pathlib import Path

import psp

ROOT = Path(os.environ.get('PPSSPP_ROOT', psp.ROOT / 'build/ppsspp'))
STATE = ROOT / 'harness.json'
APP = ROOT / 'memstick/PSP/GAME/spotiPSP'


def launch(eboot):
    if STATE.exists():
        raise RuntimeError('Harness state exists; stop the previous instance first')
    for name in 'state.json', 'state.tmp', 'command.json', 'command.tmp', 'screen.ppm':
        (APP / name).unlink(missing_ok=True)
    game = psp.install(eboot, ROOT / 'memstick')
    config = ROOT / 'network.ini'
    config.write_text('[SystemParam]\nWlanPowerOn = True\n[Network]\nEnableWlan = True\nInfrastructureAutoDNS = False\nPrimaryDNSServer = 1.1.1.1\n')
    with open(ROOT / 'emulator.log', 'wb') as log:
        child = subprocess.Popen([*psp.arguments(ROOT / 'memstick', 86400, 86400), '--realtime', f'--appendconfig={config}', str(game / 'EBOOT.PBP')],
                                 stdin=subprocess.DEVNULL, stdout=log, stderr=log, start_new_session=True)
    STATE.write_text(json.dumps(dict(pid=child.pid, app=str(game))))
    time.sleep(1)
    if child.poll() is not None:
        STATE.unlink()
        raise RuntimeError(f'PPSSPP did not boot; read {ROOT / "emulator.log"}')


def stop():
    if not STATE.exists():
        return
    pid = json.loads(STATE.read_text())['pid']
    try:
        # Only the process this harness launched, and only if it still is PPSSPP.
        if b'PPSSPPHeadless' in Path(f'/proc/{pid}/cmdline').read_bytes():
            os.kill(pid, signal.SIGTERM)
    except (FileNotFoundError, ProcessLookupError):
        pass
    STATE.unlink()


def capture_framebuffer(path):
    from PIL import Image
    from pspctl import command
    command('shot')
    Image.open(APP / 'screen.ppm').save(path)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('action', choices=['run', 'stop', 'shot', 'status', 'press'])
    p.add_argument('value', nargs='?')
    a = p.parse_args()
    if a.action == 'run':
        launch(Path(a.value).resolve())
    elif a.action == 'stop':
        stop()
    elif a.action == 'shot':
        capture_framebuffer(a.value)
        print(a.value)
    elif a.action == 'press':
        from pspctl import command
        print(command('button', index=psp.BUTTONS[a.value])['ack'])
    else:
        print(STATE.read_text() if STATE.exists() else 'stopped')


if __name__ == '__main__':
    main()
