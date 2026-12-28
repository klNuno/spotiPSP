"""Make the invented library of the demo mode: songs, playlists and covers.
Nothing here exists on Spotify. Run with: uv run --with numpy --with pillow tools/demo.py build/demo"""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

S = 900
rng = np.random.default_rng(4)


def rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def ramp(*stops):
    """A vertical gradient through the colours."""
    c = np.array([rgb(s) for s in stops], float)
    x = np.linspace(0, len(c) - 1, S)
    row = np.stack([np.interp(x, range(len(c)), c[:, k]) for k in range(3)], 1)
    return Image.fromarray(np.repeat(row[:, None], S, 1).astype('u1'))


def ridge(d, base, height, colour, seed):
    r = np.random.default_rng(seed)
    x = np.arange(0, S + 1, 4)
    y = sum(height / k * np.sin(x / S * np.pi * 2 * k * f + p) for k, f, p in zip((1, 2, 4, 9), r.uniform(.6, 1.3, 4), r.uniform(0, 6, 4)))
    d.polygon([(0, S), *zip(x.tolist(), (base + y).tolist()), (S, S)], rgb(colour))


def grain(im, amount=9):
    a = np.asarray(im, float) + rng.normal(0, amount, (S, S, 1))
    return Image.fromarray(a.clip(0, 255).astype('u1'))


def tide():
    im = ramp('f3d9b1', 'f0b58a', 'e58a6b')
    d = ImageDraw.Draw(im)
    d.ellipse((430, 130, 770, 470), rgb('fff1cf'))
    for i, c in enumerate(('6fb7ad', '3d9a9d', '1f7a88', '145a70', '0c3b55')):
        ridge(d, 430 + i * 95, 46 - i * 4, c, i + 3)
    return im


def orbit():
    im = ramp('0b0d26', '1d1b48', '5a3a7e', 'c0708f')
    d = ImageDraw.Draw(im)
    for x, y, r in zip(rng.uniform(0, S, 160), rng.uniform(0, 560, 160), rng.uniform(.8, 3, 160)):
        d.ellipse((x - r, y - r, x + r, y + r), (235, 228, 255))
    moon = Image.new('L', (S, S))
    m = ImageDraw.Draw(moon)
    m.ellipse((300, 150, 720, 570), 255)
    m.ellipse((390, 110, 830, 550), 0)
    im.paste(ramp('ffe0ea', 'e7a4c4', 'a86aa8'), (0, 0), moon.filter(ImageFilter.GaussianBlur(2)))
    for i, c in enumerate(('3a2a5e', '251d47', '120f2b')):
        ridge(d, 660 + i * 80, 50, c, i + 20)
    return im


def harbour():
    im = ramp('c9b6d9', '9a86bd', '5f5a93', '39406f')
    d = ImageDraw.Draw(im)
    for i in range(12):
        x = 70 + i * 74
        h = 330 - i * 14
        d.rectangle((x, 640 - h, x + 18, 700 + i * 6), rgb('1c1f3e'))
        d.rectangle((x + 5, 720 + i * 6, x + 13, 720 + i * 6 + h // 2), rgb('4b4c80'))
    d.polygon([(40, 470), (S, 560), (S, 590), (40, 500)], rgb('15172f'))
    return im.filter(ImageFilter.GaussianBlur(1.5))


def tigers():
    im = Image.new('RGB', (S, S), rgb('ece0c6'))
    d = ImageDraw.Draw(im)
    d.ellipse((170, 170, 730, 730), rgb('d4552f'))
    for i in range(15):
        y = 150 + i * 42
        w = 40 + 210 * abs(np.sin(i * 1.7))
        for side in (0, 1):
            x0 = 90 if side else S - 90
            x1 = x0 + (w if side else -w)
            d.polygon([(x0, y), (x0, y + 30), (x1, y + 26 + 14 * np.sin(i))], rgb('1d1a18'))
    return im


def room():
    im = ramp('0a1a33', '15345c', '4d7ba3')
    d = ImageDraw.Draw(im)
    d.rectangle((0, 690, S, S), rgb('dfe9f3'))
    for i in range(26):
        x, h = rng.uniform(-20, S), rng.uniform(180, 420)
        for k in range(4):
            w = h * .30 * (1 - k * .2)
            top = 700 - h * (.35 + k * .22)
            d.polygon([(x, top), (x - w, top + h * .36), (x + w, top + h * .36)], rgb('0d2a3d' if i % 3 else '1b4258'))
    d.rectangle((360, 560, 560, 720), rgb('2a1d1c'))
    d.polygon([(330, 570), (460, 470), (590, 570)], rgb('eef4fa'))
    d.rectangle((425, 605, 500, 670), rgb('ffcf6b'))
    return im


def bridges():
    im = ramp('f6d5cd', 'eab4b0', 'd88f9a')
    d = ImageDraw.Draw(im)
    for level, (y, c, w) in enumerate(((330, 'b46a80', 120), (500, '8c4a68', 165), (690, '4d2745', 230))):
        d.rectangle((0, y, S, S), rgb(c))
        for x in range(-60 * level, S + w, w):
            d.pieslice((x, y + 40, x + w * .74, y + 40 + w), 180, 360, rgb('f0c3bd' if level == 0 else 'c98592' if level == 1 else '9c5672'))
            d.rectangle((x, y + 40 + w / 2 - 1, x + w * .74, S), rgb('f0c3bd' if level == 0 else 'c98592' if level == 1 else '9c5672'))
    return im


def afterimage():
    a = np.zeros((S, S, 3))
    yy, xx = np.mgrid[:S, :S]
    for _ in range(46):
        x, y, r = rng.uniform(0, S), rng.uniform(100, S), rng.uniform(45, 105)
        c = np.array(rgb(rng.choice(['ff7aa8', 'ffb45e', '9f7bff', 'ff5a5a', '57b6ff'])))
        a += (np.clip(r - np.hypot(xx - x, yy - y), 0, 8) / 8)[..., None] * c * rng.uniform(.25, .6)
    return Image.fromarray((a + np.array(rgb('1a1024'))).clip(0, 255).astype('u1')).filter(ImageFilter.GaussianBlur(5))


def ring():
    im = Image.new('RGB', (S, S), rgb('f3f1ec'))
    d = ImageDraw.Draw(im)
    for i in range(70):
        a = 200 + rng.normal(0, 9)
        d.arc((S / 2 - a - 90, S / 2 - a - 90, S / 2 + a + 90, S / 2 + a + 90), rng.uniform(-40, 30), rng.uniform(260, 330), rgb('16130f' if i % 6 else 'c8202b'), 3)
    d.ellipse((520, 520, 640, 640), rgb('c8202b'))
    return im


def fern():
    im = ramp('0b2a1c', '0f3d27', '07190f')
    d = ImageDraw.Draw(im)
    for k in range(7):
        x0, y0, lean = 120 + k * 115, 940, rng.uniform(-.5, .5)
        for i in range(34):
            t = i / 34
            x, y = x0 + lean * t * 420, y0 - t * 860
            w = 125 * (1 - t) ** .8 + 8
            green = rgb(('3f9a55', '6cc06a', '2c7a45')[k % 3])
            for s in (-1, 1):
                d.polygon([(x, y), (x + s * w, y - w * .55), (x + s * w * .5, y + 9)], green)
    return im


COVERS = [tide, harbour, orbit, tigers, room, bridges, afterimage, ring, fern]
SONGS = [
    ('Salt lines', 'Marrow Coast', 'Low tide', 0, 238), ('Glass harbour', 'Ivo Lind', 'Glass harbour', 1, 258),
    ('Slow orbit', 'Penumbra', 'Perihelion', 2, 307), ('Paper tigers', 'The Annex', 'Paper tigers', 3, 236),
    ('Northern room', 'Hale', 'Winter keys', 4, 269), ('Eleven bridges', 'Sable Row', 'Eleven bridges', 5, 371),
    ('Afterimage', 'Coral Field', 'Night bus home', 6, 287), ('Red circle', 'Osei & Vann', 'One line', 7, 194),
    ('Undergrowth', 'Fern Atlas', 'Undergrowth', 8, 331), ('Море зовёт', 'Белый шум', 'Море', 0, 224),
    ('夜の港', '遠い灯', '港', 1, 283), ('느린 궤도', '하늘정원', '궤도', 2, 245),
    ('A very long title that never fits on one line of a small screen', 'The Annex, Hale, Ivo Lind, Penumbra', 'Split series', 3, 412),
    ('Low tide', 'Marrow Coast', 'Low tide', 0, 201), ('Harbour lights', 'Ivo Lind', 'Glass harbour', 1, 222),
    ('Perihelion', 'Penumbra', 'Perihelion', 2, 446), ('Winter keys', 'Hale', 'Winter keys', 4, 178),
    ('Night bus home', 'Coral Field', 'Night bus home', 6, 254), ('One line', 'Osei & Vann', 'One line', 7, 163),
    ('Canopy', 'Fern Atlas', 'Undergrowth', 8, 299)]
PLAYLISTS = [('Liked Songs', '', None, 0, 20), ('Evening drive', 'Daily', 0, 0, 12), ('Harbour', 'Daily', 1, 9, 14), ('Deep focus', 'Work', 2, 2, 18),
             ('Linocut', 'Work', 3, 3, 9), ('Snowed in', '', 4, 4, 16), ('Sunday morning', '', 5, 5, 11), ('City after dark', 'Trips / 2026', 6, 6, 15),
             ('Ink', '', 7, 7, 8), ('Green rooms', 'Trips', 8, 8, 13), ('Untitled', '', None, 1, 5), ('Rain', '', 6, 10, 10)]

# Of the first songs, sung to nobody: a line every four seconds or so, a passage
# without words, a line that takes three rows. The second one has no times.
SUNG = ['Salt lines on the kitchen floor', 'The tide came in and asked for more', 'I left my shoes beside the door', '',
        'And every wave is writing your name a little further from the shore than the one that wrote it before', 'Oh, the water knows',
        'Salt lines, salt lines', 'Drawing where we used to be', 'Salt lines, salt lines', 'Drawing all of it but me', '',
        'The lighthouse keeps a slower time', 'It counts to nine and starts again', 'I counted with it, line by line', 'And lost the number after ten', 'Oh, the water knows',
        'Salt lines, salt lines', 'Drawing where we used to be', 'Salt lines, salt lines', 'Drawing all of it but me', '', 'Leave the light on', 'Leave the light on for the sea', ''] * 2


def lyrics(lines, timed):
    at = 9000
    rows = []
    for text in lines:
        rows.append(dict(startTimeMs=str(at if timed else 0), words=text or ('\u266a' if timed else ''), syllables=[], endTimeMs='0'))
        at += 6000 if not text else 2600 + 36 * len(text)
    return json.dumps(dict(lyrics=dict(syncType='LINE_SYNCED' if timed else 'UNSYNCED', lines=rows, provider='demo', providerDisplayName='Nobody', language='en')))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('out', type=Path)
    out = p.parse_args().out
    out.mkdir(parents=True, exist_ok=True)
    for i, make in enumerate(COVERS):
        grain(make().convert('RGB')).resize((300, 300), Image.LANCZOS).save(out / f'{i}.jpg', quality=88)
    (out / 'lyrics-d000.json').write_text(lyrics(SUNG, True))
    (out / 'lyrics-d001.json').write_text(lyrics(SUNG, False))
    songs = [dict(name=n, sub=a, album=b, cover=f'demo:{c}.jpg', ms=s * 1000) for n, a, b, c, s in SONGS]
    lists = [dict(name=n, sub=f, cover='' if c is None else f'demo:{c}.jpg', **{'from': a, 'size': k}) for n, f, c, a, k in PLAYLISTS]
    (out / 'demo.json').write_text(json.dumps(dict(songs=songs, playlists=lists, playing=0, found=[1, 14, 10])))


if __name__ == '__main__':
    main()
