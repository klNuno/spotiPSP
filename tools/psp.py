"""Runs an EBOOT in PPSSPPHeadless on Linux: scripted buttons, captures, sound off.

    python3 tools/psp.py run build/dev/EBOOT.PBP --seconds 6 \
        --press 2:down,3:cross --shot 2.5:/tmp/list.png --flag demo --app build/run

PPSSPP_HEADLESS names the emulator (tools/build_emulator.sh builds it). The memory stick is a folder of its own, so
runs with different --app can go in parallel. Emulated time, not real time:
this shows what the program does, never how fast an Allegrex does it.
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUTTONS = {'select': 0x1, 'start': 0x8, 'up': 0x10, 'right': 0x20, 'down': 0x40, 'left': 0x80,
           'l': 0x100, 'r': 0x200, 'triangle': 0x1000, 'circle': 0x2000, 'cross': 0x4000, 'square': 0x8000}


def emulator():
    path = os.environ.get('PPSSPP_HEADLESS') or shutil.which('PPSSPPHeadless')
    if not path:
        sys.exit('Set PPSSPP_HEADLESS to a PPSSPPHeadless binary')
    return path


def install(eboot, app):
    """Copies the program to the memory stick folder `app`. Returns its folder there."""
    game = Path(app) / 'PSP/GAME/spotiPSP'
    game.mkdir(parents=True, exist_ok=True)
    shutil.copy2(eboot, game / 'EBOOT.PBP')
    source = Path(eboot).resolve().parent / 'assets'
    shutil.copytree(source if source.is_dir() else ROOT / 'assets', game / 'assets', dirs_exist_ok=True)
    return game


def arguments(app, seconds, timeout):
    args = [emulator(), '--memstick', str(Path(app).resolve()), '--graphics=software', '--timeout-emulated', str(seconds),
            '--timeout-wall', str(timeout)]
    # The emulator's free copies of the console's fonts.
    nand = Path(args[0]).resolve().parent / 'assets'
    if (nand / 'flash0').is_dir():
        args += ['--nand', str(nand)]
    return args


def settings(network=False, fat=False):
    """Wi-Fi off unless asked for: a saved account would reach Spotify's servers. fat: the 32 MB of a PSP-1000."""
    return (f'[General]\nIgnoreBadMemAccess = False\n[SystemParam]\nPSPModel = {0 if fat else 1}\nWlanPowerOn = {network}\n'
            f'[Network]\nEnableWlan = {network}\n')


def run(eboot, app, seconds, press=(), shots=(), flags=(), files=(), timeout=110, realtime=False, network=False, extra=(), fat=False):
    """app: folder used as the memory stick. fat: the 32 MB of a PSP-1000. Returns the program's folder."""
    game = install(eboot, app)
    config = Path(app) / 'network.ini'
    config.write_text(settings(network, fat))
    for name in flags:
        name, _, text = name.partition('=')
        (game / f'{name}.flag').write_text(text)
        if name == 'ui-demo':
            shutil.copytree(ROOT / 'build/demo', game / 'demo', dirs_exist_ok=True)
    for source in files:
        shutil.copy2(source, game / Path(source).name)
    args = [*arguments(app, seconds, timeout), f'--appendconfig={config}']
    if realtime:
        args.append('--realtime')
    if press:
        held = []
        for item in press:
            at, _, keys = item.partition(':')
            keys, _, length = keys.partition(':')
            held.append(f"{at}:{sum(BUTTONS[k] for k in keys.split('+'))}:{length or .1}")
        args += ['--press', ','.join(held)]
    if shots:
        for item in shots:
            Path(item.partition(':')[2]).parent.mkdir(parents=True, exist_ok=True)
        args += ['--screenshot-at', ','.join(shots)]
    done = subprocess.run([*args, *extra, str(game / 'EBOOT.PBP')], capture_output=True, text=True, timeout=timeout + 20)
    (game / 'emulator.log').write_text(done.stdout + done.stderr)
    return game


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest='action', required=True)
    r = sub.add_parser('run')
    r.add_argument('eboot')
    r.add_argument('--app', default=str(ROOT / 'build/run'))
    r.add_argument('--seconds', type=float, default=5)
    r.add_argument('--press', default='')
    r.add_argument('--shot', action='append', default=[])
    r.add_argument('--flag', action='append', default=[])
    r.add_argument('--file', action='append', default=[])
    r.add_argument('--timeout', type=int, default=110)
    r.add_argument('--realtime', action='store_true')
    r.add_argument('--network', action='store_true')
    r.add_argument('--fat', action='store_true', help='a PSP-1000 and its 32 MB')
    r.add_argument('--extra', action='append', default=[])
    a = p.parse_args()
    game = run(a.eboot, a.app, a.seconds, [x for x in a.press.split(',') if x], a.shot, a.flag, a.file, a.timeout, a.realtime, a.network, a.extra, a.fat)
    print(game)
    state = game / 'state.json'
    if state.exists():
        s = json.loads(state.read_text())
        print(json.dumps({k: s[k] for k in s if k.startswith(('draw', 'free', 'heap', 'frame', 'status', 'rows'))}))


if __name__ == '__main__':
    main()
