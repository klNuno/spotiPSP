"""Runs an EBOOT in PPSSPPHeadless on Linux: scripted buttons, captures, sound off.

    python3 tools/psp.py run build/dev/EBOOT.PBP --seconds 6 \
        --press 2:down,3:cross --shot 2.5:/tmp/list.png --flag demo --app build/run

PPSSPP_HEADLESS names the emulator (tools/build_emulator.sh builds it). The memory stick is a folder of its own, so
runs with different --app can go in parallel. Emulated time, not real time:
this shows what the program does, never how fast an Allegrex does it.

Another console, its settings, and what happens to it while the program runs
(needs tools/ppsspp/consoles.patch, whose ConsoleSim.h and .cpp say more):

    --console 1000|2000|3000|go|street
    --set memory=24|52          24: a custom firmware that refuses the extra memory of a 2000 and later
    --set ef0=only|empty        a Go, the program in ef0:, without ms0: or beside an empty one
    --set firmware=660          661, 660, 620, 550
    --set clock=2004-01-01      as after a flat battery
    --set connections=none      saved in the console, in order: ok, wpa (with a real one's delays), fail, drop
                                connections=fail+fail+ok
    --set wifi=on|off           the WLAN switch
    --set wlan-power-save=0|1
    --set dead-sockets=error|silent     what a socket does once the Wi-Fi is gone
    --set headphones=in|out|remote
    --set battery=N             percent, on battery
    --set stick=in|out  stick-room=KB  stick-write-ms=N  stick-open-ms=N
          stick-besides=NAME+NAME       files that take no room and no time there
    --set confirm=circle|cross  language=N (0 Japanese, 1 English, 2 French)
    --events 2:headphones-out,4:remote-play,6:sleep,9:wifi-off
        headphones-in -out, remote-play -next -previous -volup -voldown -hold[=seconds], hold-on -off,
        wifi-off -on -lost -silent, sleep[=seconds asleep], battery=N, charger-in -out,
        stick-full, stick-room=KB, stick-out -in, stick-slow=MS, quit (HOME, then Yes)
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


def install(eboot, app, setup=None):
    """Copies the program to the memory stick folder `app`, or beside it for a Go. Returns its folder there."""
    game = storage(app, setup) / 'PSP/GAME/spotiPSP'
    game.mkdir(parents=True, exist_ok=True)
    shutil.copy2(eboot, game / 'EBOOT.PBP')
    source = Path(eboot).resolve().parent / 'assets'
    shutil.copytree(source if source.is_dir() else ROOT / 'assets', game / 'assets', dirs_exist_ok=True)
    return game


def storage(app, setup=None):
    """The folder behind the device that holds the program: ms0:, or ef0: when the settings ask for it."""
    return Path(f'{app}-ef0') if (setup or {}).get('ef0') else Path(app)


def simulate(app, console=None, setup=None, events=()):
    """The flags for another console. setup: a dictionary, keys as in the header. events: ['2:sleep'], or the path of
    a file: each line added to it happens at once."""
    setup, args = dict(setup or {}), []
    if setup.get('ef0'):
        if setup['ef0'] == 'only':
            setup['stick'] = 'out'
        setup['ef0'] = str(storage(app, setup).resolve())
    if console:
        args += ['--console', str(console)]
    if setup:
        args += ['--setup', ','.join(f'{k}={v}' for k, v in setup.items())]
    if events:
        args += ['--events', f'@{events}' if isinstance(events, Path) else ','.join(events)]
    return args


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


def run(eboot, app, seconds, press=(), shots=(), flags=(), files=(), timeout=110, realtime=False, network=False, extra=(), fat=False,
        console=None, setup=None, events=()):
    """app: folder used as the memory stick. fat: the 32 MB of a PSP-1000. console, setup, events: see simulate.
    Returns the program's folder."""
    game = install(eboot, app, setup)
    Path(app).mkdir(parents=True, exist_ok=True)
    config = Path(app) / 'network.ini'
    config.write_text(settings(network, fat))
    for name in flags:
        name, _, text = name.partition('=')
        (game / f'{name}.flag').write_text(text)
        if name == 'ui-demo':
            shutil.copytree(ROOT / 'build/demo', game / 'demo', dirs_exist_ok=True)
    for source in files:
        shutil.copy2(source, game / Path(source).name)
    args = [*arguments(app, seconds, timeout), f'--appendconfig={config}', *simulate(app, console, setup, events)]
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
    r.add_argument('--console', choices=['1000', '2000', '3000', 'go', 'street'])
    r.add_argument('--set', action='append', default=[], metavar='KEY=VALUE')
    r.add_argument('--events', default='', metavar='SECONDS:NAME[=VALUE],...')
    a = p.parse_args()
    game = run(a.eboot, a.app, a.seconds, [x for x in a.press.split(',') if x], a.shot, a.flag, a.file, a.timeout, a.realtime, a.network, a.extra, a.fat,
               a.console, dict(x.split('=', 1) for x in a.set), [x for x in a.events.split(',') if x])
    print(game)
    state = game / 'state.json'
    if state.exists():
        s = json.loads(state.read_text())
        print(json.dumps({k: s[k] for k in s if k.startswith(('draw', 'free', 'heap', 'frame', 'status', 'rows'))}))


if __name__ == '__main__':
    main()
