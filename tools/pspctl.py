"""Control a SPOTIPSP_DEVKIT build through its private emulator memory stick."""
import argparse
import json
import os
import time
from pathlib import Path

ROOT = Path(os.environ.get('PPSSPP_ROOT', Path(__file__).resolve().parents[1] / 'build/ppsspp'))
APP = Path(os.environ.get('PSP_APP', ROOT / 'memstick/PSP/GAME/spotiPSP'))

def state():
    for _ in range(20):
        try:
            return json.loads((APP / 'state.json').read_text())
        except (FileNotFoundError, PermissionError, json.JSONDecodeError):
            time.sleep(.05)
    raise RuntimeError('No fresh app state; run a development build first')

def command(action, value='', index=0, timeout=20):
    ident = time.time_ns() % 1000000000
    temp = APP / 'command.tmp'
    temp.write_text(json.dumps(dict(id=ident, action=action, value=value, index=index)))
    temp.replace(APP / 'command.json')
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        result = state()
        if result.get('ack') == ident:
            return result
        time.sleep(.02)
    raise TimeoutError(f'Command {action} was not acknowledged')

def wait_for(predicate, timeout=60):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        value = state()
        if predicate(value):
            return value
        time.sleep(.05)
    raise TimeoutError('Application condition not reached')

def screenshot(path):
    from emulator import capture_framebuffer
    capture_framebuffer(path)

def main():
    p = argparse.ArgumentParser()
    p.add_argument('action')
    p.add_argument('value', nargs='?', default='')
    p.add_argument('--index', type=int, default=0)
    a = p.parse_args()
    if a.action == 'state':
        print(json.dumps(state(), ensure_ascii=False, indent=2))
    elif a.action == 'shot':
        screenshot(a.value)
        print(a.value)
    elif a.action == 'wait':
        s = wait_for(lambda s: s['status'] == 3 and not s['busy'])
        print(json.dumps({k: s[k] for k in ['status', 'token', 'rows', 'free']}))
    else:
        s = command(a.action, a.value, a.index)
        print(json.dumps({k: s[k] for k in ['ack', 'status', 'page', 'busy']}))

if __name__ == '__main__':
    main()
