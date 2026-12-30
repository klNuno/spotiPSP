"""Films the program and takes the pictures of the README, on the invented library.

    python3 tools/demo.py build/demo        (once)
    PPSSPP_HEADLESS=... uv run --with pillow python tools/tour.py        (needs a dev build)

One run is filmed into docs/demo.webp; the others, side by side, give docs/*.png.
"""
import shutil
from concurrent.futures import ThreadPoolExecutor

from PIL import Image

import psp

OUT = psp.ROOT / 'docs'
WORK = psp.ROOT / 'build/tour'
FPS = 20
# Seconds to wait, then the button.
TOUR = [(1.6, 'right'), (.5, 'down'), (.5, 'down'), (.6, 'up'), (.4, 'up'), (.7, 'cross'),
        (1.5, 'down'), (.35, 'down'), (.35, 'down'), (.35, 'down'),
        (.8, 'square'), (.8, 'down'), (.45, 'down'), (.8, 'cross'), (1.4, 'triangle'), (1.2, 'circle'),
        (.6, 'left'), (.8, 'down'), (.35, 'down'), (.6, 'cross'), (1.0, 'down'), (.3, 'down'), (.3, 'down'),
        (.9, 'select'), (1.9, 'down'), (7.0, 'circle'), (1.0, 'circle'),
        (.6, 'left'), (.6, 'down'), (.3, 'down'), (.6, 'cross'), (.7, 'down'), (.7, 'cross'), (1.2, 'left'),
        *[(.25, 'up')] * 4, (.6, 'cross')]
END = 2.2
PICTURES = {   # scene, buttons, when
    'home': ('play', [], 2.6),
    'playlist': ('play', [(1.5, 'right'), (.4, 'cross'), (1, 'down'), (.3, 'down')], 1.4),
    'sort': ('play', [(1.5, 'right'), (.4, 'cross'), (1, 'square'), (.5, 'down')], .8),
    'menu': ('play', [(1.5, 'right'), (.4, 'cross'), (1, 'left'), (.4, 'down'), (.3, 'down')], .8),
    'player': ('play', [(1.5, 'select')], 1.6),
    'lyrics': ('play', [(1.5, 'select'), (.8, 'down')], 1.6),
    'library': ('play,library', [(1.5, 'down'), (.3, 'down')], 1.2),
    'equalizer': ('play', [(1.5, 'left'), *[(.2, 'down')] * 4, (.3, 'cross'), (.5, 'down'), (.2, 'down'), (.3, 'cross'), *[(.4, 'square')] * 5], 1),
    'song': ('play', [(1.5, 'right'), (.4, 'cross'), (1, 'down'), (.3, 'down'), (.4, 'triangle')], .8),
    'search': ('play,search', [], 2.4),
    'light': ('play,day', [(1.5, 'right'), (.4, 'cross'), (1, 'down'), (.3, 'down')], 1.4),
}


def shoot(name, scene, buttons, end, times=None):
    at, press = 0, []
    for wait, button in buttons:
        at += wait
        press.append(f'{at:.2f}:{button}')
    last = at + end
    times = times(last) if times else [last]
    files = [WORK / name / f'{i:04}.png' for i in range(len(times))]
    psp.run(psp.ROOT / 'build/dev/EBOOT.PBP', WORK / f'stick-{name}', last + 1, press, [f'{t:.3f}:{f}' for t, f in zip(times, files)], [f'ui-demo={scene}'])
    assert all(f.exists() for f in files), f'{name}: a picture is missing'
    return files


def screen(path):
    """The emulator gives the whole buffer, 512 pixels wide."""
    return Image.open(path).convert('RGB').crop((0, 0, 480, 272))


def film():
    frames, times = [], []
    for f in shoot('film', 'play', TOUR, END, lambda last: [1 + i / FPS for i in range(int((last - 1) * FPS))]):
        shot = screen(f)
        if frames and shot == frames[-1]:
            times[-1] += 1000 // FPS
        else:
            frames.append(shot)
            times.append(1000 // FPS)
    # A lower quality leaves the shadow of one page on the next.
    large = [f.resize((960, 544), Image.Resampling.NEAREST) for f in frames]
    large[0].save(OUT / 'demo.webp', save_all=True, append_images=large[1:], duration=times, loop=0, quality=88, method=3, kmin=15, kmax=30)
    print(f"demo.webp {len(frames)} pictures, {(OUT / 'demo.webp').stat().st_size >> 10} KB")


def picture(name):
    scene, buttons, end = PICTURES[name]
    screen(shoot(name, scene, buttons, end)[0]).save(OUT / f'{name}.png', optimize=True)


def main():
    shutil.rmtree(WORK, ignore_errors=True)
    OUT.mkdir(exist_ok=True)
    with ThreadPoolExecutor(4) as pool:
        jobs = [pool.submit(film), *(pool.submit(picture, name) for name in PICTURES)]
        for job in jobs:
            job.result()


if __name__ == '__main__':
    main()
