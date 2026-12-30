"""Draws the interface's fonts and icons into assets/ui, ready for the GE.

    uv run --with pillow --with numpy --with fonttools --with uharfbuzz --with resvg-py tools/ui/bake.py

The results are committed, with include/Sheet.h: a build needs neither Python
packages nor fonts.
"""
import io
import math
import struct
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
import resvg_py
import uharfbuzz as hb
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = Path(__file__).parent
OUT = HERE.parents[1] / 'assets/ui'
XMB = HERE.parents[1] / 'xmb'

# Latin, the punctuation titles use, and Romanian.
CODES = sorted({*range(0x20, 0x7f), *range(0xa0, 0x180), 0x218, 0x219, 0x21a, 0x21b, 0x192, 0x1e9e,
                0x2010, 0x2011, 0x2012, 0x2013, 0x2014, 0x2018, 0x2019, 0x201a, 0x201c, 0x201d, 0x201e, 0x2020,
                0x2022, 0x2026, 0x2030, 0x2032, 0x2039, 0x203a, 0x20ac, 0x2122, 0x2212, 0xfffd})
# Figtree has neither Greek nor Cyrillic: Manrope draws them.
MORE = sorted({*range(0x370, 0x400), *range(0x400, 0x460), 0x490, 0x491})
FONTS = [('title', 'Figtree-ExtraBold.ttf', 27), ('head', 'Figtree-Bold.ttf', 18),
         ('strong', 'Figtree-Bold.ttf', 14), ('body', 'Figtree-Medium.ttf', 14), ('small', 'Figtree-Medium.ttf', 12)]


def swizzle(data, stride):
    """The GE reads textures in blocks of 16 bytes by 8 lines."""
    a = np.frombuffer(data, np.uint8).reshape(-1, stride)
    assert stride % 16 == 0 and len(a) % 8 == 0
    return a.reshape(len(a) // 8, 8, stride // 16, 16).transpose(0, 2, 1, 3).tobytes()


def pack(images, width):
    """Shelf packing, tallest first, one empty pixel around each image."""
    x = y = shelf = 0
    places = {}
    for key in sorted(images, key=lambda k: (-images[k].height, -images[k].width, k)):
        w, h = images[key].size
        if x + w + 1 > width:
            x, y, shelf = 0, y + shelf, 0
        places[key] = (x, y)
        x, shelf = x + w + 1, max(shelf, h + 1)
    return places, (y + shelf + 7) // 8 * 8


def alpha_atlas(images, gamma=1.0):
    """Coverage in 4 bits per pixel. The GE wants powers of two, but never reads
    the rows below the last glyph: the file leaves them out."""
    best = None
    for width in (128, 256, 512):
        places, height = pack(images, width)
        if height <= 512 and (best is None or width * height < best[0]):
            best = (width * height, width, height, places)
    _, width, height, places = best
    atlas = Image.new('L', (width, height))
    for key, (x, y) in places.items():
        atlas.paste(images[key], (x, y))
    a = np.asarray(atlas, np.float32) / 255
    a = np.rint(a ** gamma * 15).astype(np.uint8)
    packed = (a[:, 0::2] | a[:, 1::2] << 4).tobytes()
    return atlas, places, width, height, swizzle(packed, width // 2)


def kerning(path, size, codes):
    face = hb.Face(hb.Blob.from_file_path(str(path)))
    font = hb.Font(face)
    scale = size * 64 / face.upem
    letters = [c for c in codes if chr(c).isalnum() or chr(c) in ".,'-\"/():;!?&\u2018\u2019\u201c\u201d\u2013\u2014"]
    letters = [c for c in letters if c < 0x180 or c >= 0x2000]
    # Accented letters kern like their base in this family: shape the base pairs once.
    result = {}

    def advance(text, features):
        buf = hb.Buffer()
        buf.add_str(text)
        buf.guess_segment_properties()
        hb.shape(font, buf, features)
        return sum(p.x_advance for p in buf.glyph_positions)
    for a in letters:
        for b in letters:
            if a > 0x7e and b > 0x7e:
                continue
            text = chr(a) + chr(b)
            k = (advance(text, {'kern': True, 'liga': False}) - advance(text, {'kern': False, 'liga': False})) * scale
            if abs(k) >= 12:
                result[a, b] = round(k)
    return result


def bake_font(name, file, size):
    path = HERE / file
    font = ImageFont.truetype(str(path), size, layout_engine=ImageFont.Layout.BASIC)
    cmap = TTFont(path).getBestCmap()
    codes = [c for c in CODES if c in cmap]
    ascent, descent = font.getmetrics()
    upem = TTFont(path)['head'].unitsPerEm
    os2 = TTFont(path)['OS/2']
    second = HERE / file.replace('Figtree', 'Manrope')
    other = TTFont(second)
    match = size * (os2.sCapHeight / upem) / (other['OS/2'].sCapHeight / other['head'].unitsPerEm)
    figtree, manrope = font, ImageFont.truetype(str(second), match, layout_engine=ImageFont.Layout.BASIC)
    codes = codes + [c for c in MORE if c in other.getBestCmap()]
    codes.sort()
    images, info = {}, {}
    for c in codes:
        font = figtree if c in cmap else manrope
        x0, y0, x1, y1 = font.getbbox(chr(c), anchor='ls')
        exact = font.getlength(chr(c))
        if x1 > x0 and y1 > y0:
            im = Image.new('L', (x1 - x0, y1 - y0))
            ImageDraw.Draw(im).text((-x0, -y0), chr(c), 255, font, anchor='ls')
            images[c] = im
        info[c] = (x0, y0, exact)
    metrics, more = TTFont(path)['hmtx'], other['hmtx']
    sheet, places, width, height, texels = alpha_atlas(images, gamma=.82)
    glyphs = b''
    for c in codes:
        x0, y0, _ = info[c]
        w, h = images[c].size if c in images else (0, 0)
        u, v = places.get(c, (0, 0))
        if c in cmap:
            advance = round(metrics[cmap[c]][0] * size * 64 / upem)
        else:
            advance = round(more[other.getBestCmap()[c]][0] * match * 64 / other['head'].unitsPerEm)
        if c in (0x20, 0xa0) and size < 16:     # whole pixels eat the thin spaces of small text
            advance += round(size * 64 * .06)
        glyphs += struct.pack('<HHHHbbBB', c, u, v, advance, x0, y0, w, h)
    pairs = kerning(path, size, [c for c in codes if c in cmap])
    kern = b''.join(struct.pack('<HHhH', a, b, k, 0) for (a, b), k in sorted(pairs.items()))
    cap, xheight = round(os2.sCapHeight * size / upem), round(os2.sxHeight * size / upem)
    print(f'{name}: {len(codes)} glyphs, {len(pairs)} pairs, {width}x{height}, cap {cap}, ascent {ascent}')
    tall = 1 << (height - 1).bit_length()
    header = struct.pack('<4sHHHHBBBB', b'FNT1', width, tall, len(codes), len(pairs), size, cap, xheight, descent)
    (OUT / f'{name}.fnt').write_bytes(header + glyphs + kern + bytes(-len(header + glyphs + kern) % 16) + texels)


def canvas(size, grid=16, scale=8):
    """A drawing on a grid of 16 units, whatever its size in pixels."""
    im = Image.new('L', (size * scale, size * scale))
    k = size * scale / grid
    return im, ImageDraw.Draw(im), lambda *v: [x * k for x in v], k


def shrink(im, size):
    return im.resize((size, size), Image.LANCZOS)


def drawing(name, width):
    """One of the drawings beside this file: mark.svg, console.svg."""
    svg = (HERE / f'{name}.svg').read_text()
    return Image.open(io.BytesIO(bytes(resvg_py.svg_to_bytes(svg_string=svg, width=width)))).convert('RGBA')


def mark(width=35, height=26, scale=8):
    """The logo for the small places: fewer parts, on a violet tile."""
    return drawing('mark', width * scale).resize((width, height), Image.LANCZOS)


def console(width):
    """The logo: a PSP that wears headphones, on nothing."""
    im = drawing('console', 1920)
    im = im.crop(im.getbbox())
    im = im.resize((width, round(im.height * width / im.width)), Image.LANCZOS)
    return im.filter(ImageFilter.UnsharpMask(.6, 50, 0))


def ground(width, height, stops, direction):
    """A slope of colours: (place, colour) along `direction`."""
    y, x = np.mgrid[0:height, 0:width]
    t = (x / width * direction[0] + y / height * direction[1]) / sum(direction)
    places, colours = [p for p, _ in stops], np.array([[int(c[i:i + 2], 16) for i in (0, 2, 4)] for _, c in stops], float)
    return np.stack([np.interp(t, places, colours[:, i]) for i in range(3)], -1)


def lay(pixels, width, cx, cy, shadow, noise=0.):
    """The console on a ground, over its shadow."""
    im = console(width)
    x, y = cx - im.width // 2, cy - im.height // 2
    alpha = Image.new('L', (pixels.shape[1], pixels.shape[0]))
    alpha.paste(im.getchannel('A'), (x, y + round(shadow)))
    dark = np.asarray(alpha.filter(ImageFilter.GaussianBlur(shadow)), float)[..., None] / 255 * .55
    pixels = pixels * (1 - dark) + np.array((14, 4, 60)) * dark
    pixels += np.random.default_rng(1).uniform(-noise, noise, (*pixels.shape[:2], 1))      # no bands in the dark
    out = Image.fromarray(pixels.clip(0, 255).round().astype(np.uint8)).convert('RGBA')
    out.alpha_composite(im, (x, y))
    return out.convert('RGB')


def logo(width=124, colours=256):
    """Both sizes in the program: a palette, then 128 by 104 texels of 8 bits.
    The console fills the first 72 rows, the mark starts at row 73."""
    im = Image.new('RGBA', (128, 104))
    small = console(width)
    im.paste(small, ((128 - small.width) // 2, (72 - small.height) // 2))
    im.paste(mark(), (0, 73))
    a = np.asarray(im, float).reshape(-1, 4)
    seen = a[:, 3] >= 8
    points = np.concatenate([a[seen, :3] * a[seen, 3:] / 255, a[seen, 3:]], 1)
    centres = points[np.random.default_rng(1).choice(len(points), colours - 1, replace=False)]
    for _ in range(40):
        near = ((points[:, None] - centres) ** 2).sum(-1).argmin(1)
        for k in np.unique(near):
            centres[k] = points[near == k].mean(0)
    index = np.zeros(len(a), np.uint8)
    index[seen] = 1 + ((points[:, None] - centres) ** 2).sum(-1).argmin(1)
    palette = np.zeros((colours, 4))
    palette[1:, :3], palette[1:, 3] = centres[:, :3] * 255 / centres[:, 3:], centres[:, 3]
    palette = palette.round().clip(0, 255).astype(np.uint8)
    (OUT / 'logo.t8').write_bytes(palette.tobytes() + swizzle(index.tobytes(), 128))


def icons():
    """Every icon, on a grid of 16 units, stroke 1.5, then the round shapes."""
    def line(d, p, pts, w=1.5, ink=255):
        d.line([tuple(p(*xy)) for xy in pts], ink, round(p(w)[0]), joint='curve')
        r = p(w / 2)[0]
        for x, y in (p(*xy) for xy in pts):
            d.ellipse((x - r, y - r, x + r, y + r), ink)

    def ring(d, p, cx, cy, r, w=1.5, ink=255, hole=0):
        d.ellipse(p(cx - r - w / 2, cy - r - w / 2, cx + r + w / 2, cy + r + w / 2), ink)
        d.ellipse(p(cx - r + w / 2, cy - r + w / 2, cx + r - w / 2, cy + r - w / 2), hole)

    def poly(d, p, pts, ink=255):
        d.polygon([tuple(p(*xy)) for xy in pts], ink)

    house = [(8, 1.4), (14.2, 5), (14.2, 14.4), (1.8, 14.4), (1.8, 5)]

    def home(d, p, k):
        line(d, p, [(6.1, 14), (2.2, 14), (2.2, 5.3), (8, 2), (13.8, 5.3), (13.8, 14), (9.9, 14), (9.9, 9.8), (6.1, 9.8), (6.1, 14)], 1.4)

    def home_on(d, p, k):
        poly(d, p, house)
        d.rectangle(p(6.2, 9.6, 9.8, 15), 0)

    def search(d, p, k):
        ring(d, p, 7, 7, 5)
        line(d, p, [(10.8, 10.8), (14.2, 14.2)])

    def library(d, p, k):
        for x in (2.4, 6.4):
            line(d, p, [(x, 2), (x, 14)], 1.6)
        poly(d, p, [(9.6, 1.2), (14.8, 4.2), (14.8, 14.8), (9.6, 14.8)])
        poly(d, p, [(11.2, 4), (13.2, 5.15), (13.2, 13.2), (11.2, 13.2)], 0)

    def queue(d, p, k):
        d.rounded_rectangle(p(1, 1.4, 15, 6.4), 2.5 * k, outline=255, width=round(1.5 * k))
        for y in (9.8, 13.9):
            line(d, p, [(1.7, y), (14.3, y)])

    def settings(d, p, k):
        for i in range(8):
            a = i * math.pi / 4
            line(d, p, [(8 + 4.6 * math.cos(a), 8 + 4.6 * math.sin(a)), (8 + 6.1 * math.cos(a), 8 + 6.1 * math.sin(a))], 2.5)
        d.ellipse(p(2.7, 2.7, 13.3, 13.3), 255)
        d.ellipse(p(4.1, 4.1, 11.9, 11.9), 0)
        ring(d, p, 8, 8, 2.1, 1.4)

    def play(d, p, k):
        poly(d, p, [(3.4, 2), (13.6, 8), (3.4, 14)])
        line(d, p, [(3.4, 2), (13.6, 8), (3.4, 14), (3.4, 2)], .8)

    def pause(d, p, k):
        d.rounded_rectangle(p(2.8, 2, 6.6, 14), .7 * k, 255)
        d.rounded_rectangle(p(9.4, 2, 13.2, 14), .7 * k, 255)

    def following(d, p, k):
        poly(d, p, [(2.8, 2.2), (11.8, 7.8), (11.8, 8.2), (2.8, 13.8)])
        line(d, p, [(2.8, 2.4), (11.8, 8), (2.8, 13.6), (2.8, 2.4)], .7)
        d.rounded_rectangle(p(11.6, 1.9, 13.5, 14.1), .6 * k, 255)

    def shuffle(d, p, k):
        line(d, p, [(1.4, 4), (3.4, 4), (4.9, 4.8), (10.2, 11.2), (11.6, 12), (14, 12)], 1.4)
        line(d, p, [(1.4, 12), (3.4, 12), (4.9, 11.2), (6, 9.9)], 1.4)
        line(d, p, [(8.9, 6.4), (10.2, 4.8), (11.6, 4), (14, 4)], 1.4)
        for y in (4, 12):
            line(d, p, [(12, y - 2.4), (14.4, y), (12, y + 2.4)], 1.4)

    def repeat(d, p, k):
        d.rounded_rectangle(p(1, 3, 15, 12.6), 3.4 * k, outline=255, width=round(1.4 * k))
        d.rectangle(p(5.2, 10.6, 10, 14), 0)
        line(d, p, [(8.9, 9.2), (6.2, 11.9), (8.9, 14.6)], 1.4)

    def repeat_one(d, p, k):
        repeat(d, p, k)
        d.ellipse(p(8.4, -1.2, 17.6, 8), 0)
        d.ellipse(p(9.4, -.2, 16.6, 7), 255)
        line(d, p, [(12.1, 2.5), (13.2, 1.8), (13.2, 5.2)], 1.2, 0)

    def heart(d, p, k):
        poly(d, p, [(8 + 6.6 * (math.sin(t) ** 3), 7.4 - .41 * (13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)))
                    for t in np.linspace(0, 2 * math.pi, 120)])

    def heart_line(d, p, k):
        heart(d, p, k)
        d.polygon([tuple(p(8 + 5 * (math.sin(t) ** 3), 7.5 - .31 * (13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t))))
                   for t in np.linspace(0, 2 * math.pi, 120)], 0)

    def note(d, p, k):
        line(d, p, [(5.6, 12), (5.6, 2.6), (13.4, 1.5), (13.4, 10.6)], 1.4)
        for x, y in ((3.8, 12.2), (11.6, 10.9)):
            ring(d, p, x, y, 1.9, 1.4)

    def person(d, p, k):
        ring(d, p, 8, 4.8, 3, 1.5)
        d.arc(p(1.9, 9.2, 14.1, 21.4), 180, 360, 255, round(1.5 * k))
        line(d, p, [(2.6, 14.4), (13.4, 14.4)], 1.4)

    def disc(d, p, k):
        ring(d, p, 8, 8, 6.4, 1.4)
        ring(d, p, 8, 8, 1.8, 1.4)

    def device(d, p, k):
        d.rounded_rectangle(p(.8, 2.4, 10.6, 10.4), 1.4 * k, outline=255, width=round(1.4 * k))
        line(d, p, [(3, 13.4), (6.6, 13.4)], 1.4)
        d.rounded_rectangle(p(7.6, 4.2, 15.6, 15), 1.6 * k, 0)
        d.rounded_rectangle(p(8.6, 5.2, 15, 14.4), 1.3 * k, 255)
        d.ellipse(p(10.1, 9, 13.5, 12.4), 0)
        d.ellipse(p(11.1, 6.4, 12.5, 7.8), 0)

    def pin(d, p, k):
        poly(d, p, [(9.4, 1.2), (14.8, 6.6), (13.6, 7.4), (12.8, 7.2), (10, 10), (9.8, 12.6), (8.8, 13.4), (2.6, 7.2), (3.4, 6.2), (6, 6), (8.8, 3.2), (8.6, 2.4)])
        line(d, p, [(5.6, 10.4), (2, 14)], 1.4)

    def order(d, p, k):
        for y in (3.4, 8, 12.6):
            line(d, p, [(5.6, y), (14.4, y)], 1.4)
            d.ellipse(p(1.2, y - .95, 3.1, y + .95), 255)

    def expand(d, p, k):
        line(d, p, [(9.8, 1.9), (14.1, 1.9), (14.1, 6.2)], 1.4)
        line(d, p, [(14.1, 1.9), (9.6, 6.4)], 1.4)
        line(d, p, [(6.2, 14.1), (1.9, 14.1), (1.9, 9.8)], 1.4)
        line(d, p, [(1.9, 14.1), (6.4, 9.6)], 1.4)

    def back(d, p, k):
        line(d, p, [(10.6, 2.4), (5, 8), (10.6, 13.6)], 1.7)

    def down(d, p, k):
        line(d, p, [(2.4, 5.4), (8, 11), (13.6, 5.4)], 1.7)

    def check(d, p, k):
        line(d, p, [(2.6, 8.6), (6.2, 12.2), (13.6, 4.2)], 1.8)

    def add(d, p, k):
        ring(d, p, 8, 8, 6.4, 1.4)
        line(d, p, [(8, 4.9), (8, 11.1)], 1.4)
        line(d, p, [(4.9, 8), (11.1, 8)], 1.4)

    def minus(d, p, k):
        ring(d, p, 8, 8, 6.4, 1.4)
        line(d, p, [(4.9, 8), (11.1, 8)], 1.4)

    def mic(d, p, k):
        ring(d, p, 10.7, 5.3, 3.5, 1.5)
        line(d, p, [(7.6, 6.2), (2.4, 13), (3.4, 13.8), (9.9, 8.5)], 1.4)

    # The console's buttons: a disc with the shape cut out of it.
    def button(shape):
        def draw(d, p, k):
            d.ellipse(p(1, 1, 15, 15), 255)
            shape(d, p)
        return draw

    def cross(d, p):
        line(d, p, [(5.3, 5.3), (10.7, 10.7)], 1.5, 0)
        line(d, p, [(10.7, 5.3), (5.3, 10.7)], 1.5, 0)

    def circle(d, p):
        ring(d, p, 8, 8, 3.2, 1.5, 0, 255)

    def square(d, p):
        line(d, p, [(5.2, 5.2), (10.8, 5.2), (10.8, 10.8), (5.2, 10.8), (5.2, 5.2)], 1.5, 0)

    def triangle(d, p):
        line(d, p, [(8, 4.2), (11.7, 10.3), (4.3, 10.3), (8, 4.2)], 1.4, 0)

    def key(letter):
        def draw(d, p, k):
            d.rounded_rectangle(p(1, 2.8, 15, 13.2), 3 * k, 255)
            f = ImageFont.truetype(str(HERE / 'Figtree-Bold.ttf'), round(9.6 * k))
            d.text(p(8, 8), letter, 0, f, anchor='mm')
        return draw

    def one(draw, size=16):
        im, d, p, k = canvas(size)
        draw(d, p, k)
        return shrink(im, size)

    def flip(im):
        return im.transpose(Image.FLIP_LEFT_RIGHT)

    images = dict(Home=one(home), HomeOn=one(home_on), Search=one(search), Library=one(library), Queue=one(queue), Settings=one(settings),
                  Cross=one(button(cross)), Circle=one(button(circle)), Square=one(button(square)), Triangle=one(button(triangle)),
                  KeyL=one(key('L')), KeyR=one(key('R')), Play=one(play), Pause=one(pause), Next=one(following), Previous=flip(one(following)),
                  Shuffle=one(shuffle), Repeat=one(repeat), RepeatOne=one(repeat_one), Heart=one(heart), Note=one(note), Person=one(person),
                  Disc=one(disc), Device=one(device), Pin=one(pin, 12), Order=one(order), Expand=one(expand), Back=one(back), Down=one(down),
                  Up=one(down).transpose(Image.FLIP_TOP_BOTTOM), Check=one(check), Add=one(add), Minus=one(minus), Mic=one(mic),
                  PlayBig=one(play, 22), PauseBig=one(pause, 22), NextBig=one(following, 24), PreviousBig=flip(one(following, 24)),
                  ShuffleBig=one(shuffle, 20), RepeatBig=one(repeat, 20), RepeatOneBig=one(repeat_one, 20),
                  HeartLine=one(heart_line), HeartSmall=one(heart, 12), Liked=one(heart, 22), Unliked=one(heart_line, 22), HeartBig=one(heart, 40), NoteBig=one(note, 40))
    names = list(images)
    for r in RADII:
        im, d, p, k = canvas(2 * r)
        d.ellipse((0, 0, *(v - 1 for v in im.size)), 255)
        images[r] = shrink(im, 2 * r)
    # Filled rectangles share the icons' texture, so they need no state change.
    images['white'] = Image.new('L', (6, 6), 255)
    places, height = pack({str(k): v for k, v in images.items()}, 256)
    assert height <= 256
    sheet = Image.new('L', (256, height))
    for name, im in images.items():
        sheet.paste(im, places[str(name)])
    sheet.save('/tmp/icons.png')
    a = np.rint((np.asarray(sheet, np.float32) / 255) ** .85 * 15).astype(np.uint8)
    (OUT / 'icons.t4').write_bytes(swizzle((a[:, 0::2] | a[:, 1::2] << 4).tobytes(), 128))

    def cell(name):
        return '{%d,%d,%d,%d}' % (*places[str(name)], *images[name].size)
    u, v = places['white']
    lines = ['#pragma once', '#include <cstdint>', '// Written by tools/ui/bake.py with assets/ui/icons.t4. Do not edit.', 'namespace Draw {',
             'enum Icon { ' + ', '.join(names) + ' };', 'struct Cell { uint8_t u,v,w,h; };',
             'constexpr Cell iconCells[]={' + ','.join(cell(n) for n in names) + '};',
             '// Full discs: circles, and the corners of rounded rectangles.', 'struct DiscCell { int radius; Cell cell; };',
             'constexpr DiscCell discCells[]={' + ','.join('{%d,%s}' % (r, cell(r)) for r in RADII) + '};',
             f'constexpr int SheetHeight={1 << (height - 1).bit_length()},WhiteU={u + 1},WhiteV={v + 1};', '}']
    (HERE.parents[1] / 'include/Sheet.h').write_text('\n'.join(lines) + '\n')


def menu():
    """What the PSP's own menu shows: the icon, and the picture behind it."""
    XMB.mkdir(parents=True, exist_ok=True)
    violet = ground(144, 80, [(0, '9a5cff'), (.5, '5a28e0'), (1, '261090')], (.45, 1))
    lay(violet, 132, 72, 40, 2.5).save(XMB / 'ICON0.PNG', optimize=True)
    # White text goes over its left half: it stays dark there.
    dark = ground(480, 272, [(0, '0c0628'), (.45, '26107a'), (.8, '5426d8'), (1, '8a4dff')], (1, .35))
    lay(dark, 212, 362, 146, 9, .5).save(XMB / 'PIC1.PNG', optimize=True)


RADII = (2, 3, 4, 6, 8, 10, 12, 14, 16, 18, 22)

if __name__ == '__main__':
    OUT.mkdir(parents=True, exist_ok=True)
    with ProcessPoolExecutor() as pool:
        jobs = [pool.submit(bake_font, *f) for f in FONTS] + [pool.submit(icons), pool.submit(logo), pool.submit(menu)]
        for job in jobs:
            job.result()
    for f in sorted(OUT.iterdir()):
        print(f.name, f.stat().st_size)
