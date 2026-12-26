"""Draws the interface's fonts, icons and disc into assets/ui, ready for the GE.

    uv run --with pillow --with numpy --with fonttools --with uharfbuzz tools/ui/bake.py

The results are committed: a build needs neither Python packages nor fonts.
"""
import math
import struct
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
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
# Saira has neither Greek nor Cyrillic.
MORE = sorted({*range(0x370, 0x400), *range(0x400, 0x460), 0x490, 0x491})
FONTS = [('title', 'SairaSemiCondensed-SemiBold.ttf', 28), ('head', 'SairaSemiCondensed-Medium.ttf', 19),
         ('body', 'SairaSemiCondensed-SemiBold.ttf', 15), ('small', 'SairaSemiCondensed-Medium.ttf', 13)]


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
    second = HERE / file.replace('Saira', 'SofiaSans')
    other = TTFont(second)
    match = size * (os2.sCapHeight / upem) / (other['OS/2'].sCapHeight / other['head'].unitsPerEm)
    saira, sofia = font, ImageFont.truetype(str(second), match, layout_engine=ImageFont.Layout.BASIC)
    codes = codes + [c for c in MORE if c in other.getBestCmap()]
    codes.sort()
    images, info = {}, {}
    for c in codes:
        font = saira if c in cmap else sofia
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
        glyphs += struct.pack('<HHHHbbBB', c, u, v, advance, x0, y0, w, h)
    pairs = kerning(path, size, [c for c in codes if c in cmap])
    kern = b''.join(struct.pack('<HHhH', a, b, k, 0) for (a, b), k in sorted(pairs.items()))
    cap, xheight = round(os2.sCapHeight * size / upem), round(os2.sxHeight * size / upem)
    print(f'{name}: {len(codes)} glyphs, {len(pairs)} pairs, {width}x{height}, cap {cap}, ascent {ascent}')
    tall = 1 << (height - 1).bit_length()
    header = struct.pack('<4sHHHHBBBB', b'FNT1', width, tall, len(codes), len(pairs), size, cap, xheight, descent)
    (OUT / f'{name}.fnt').write_bytes(header + glyphs + kern + bytes(-len(header + glyphs + kern) % 16) + texels)


def canvas(size, scale=8):
    im = Image.new('L', (size * scale, size * scale))
    return im, ImageDraw.Draw(im), scale


def icon(size, draw):
    im, d, s = canvas(size)
    draw(d, lambda *v: [x * s for x in v], s)
    return im.resize((size, size), Image.LANCZOS)


def icons():
    """16 px icons on a 16-unit grid, stroke 1.6."""
    def line(d, p, pts, w=1.6):
        q = [tuple(p(*xy)) for xy in pts]
        d.line(q, 255, round(p(w)[0]), joint='curve')
        r = p(w / 2)[0]
        for x, y in q:
            d.ellipse((x - r, y - r, x + r, y + r), 255)

    def ring(d, p, cx, cy, r, w=1.6):
        d.ellipse(p(cx - r - w / 2, cy - r - w / 2, cx + r + w / 2, cy + r + w / 2), 255)
        d.ellipse(p(cx - r + w / 2, cy - r + w / 2, cx + r - w / 2, cy + r - w / 2), 0)

    def library(d, p, s):
        line(d, p, [(2.4, 2.6), (2.4, 13.4)])
        line(d, p, [(6.2, 2.6), (6.2, 13.4)])
        line(d, p, [(9.8, 3.2), (13.4, 13.2)])

    def search(d, p, s):
        ring(d, p, 6.8, 6.8, 4.3)
        line(d, p, [(10.2, 10.2), (13.8, 13.8)])

    def queue(d, p, s):
        line(d, p, [(2, 3.6), (13.8, 3.6)])
        line(d, p, [(2, 8), (7.6, 8)])
        line(d, p, [(2, 12.4), (7.6, 12.4)])
        d.polygon([tuple(p(10.2, 7)), tuple(p(14.6, 10.2)), tuple(p(10.2, 13.4))], 255)

    def settings(d, p, s):
        for y, x in ((3.8, 10.6), (8, 5.2), (12.2, 9)):
            line(d, p, [(1.8, y), (14.2, y)])
            d.ellipse(p(x - 2.3, y - 2.3, x + 2.3, y + 2.3), 255)
            d.ellipse(p(x - .9, y - .9, x + .9, y + .9), 0)

    def cross(d, p, s):
        line(d, p, [(3.6, 3.6), (12.4, 12.4)], 1.7)
        line(d, p, [(12.4, 3.6), (3.6, 12.4)], 1.7)

    def circle(d, p, s):
        ring(d, p, 8, 8, 5, 1.7)

    def square(d, p, s):
        line(d, p, [(3.6, 3.6), (12.4, 3.6), (12.4, 12.4), (3.6, 12.4), (3.6, 3.6)], 1.7)

    def triangle(d, p, s):
        line(d, p, [(8, 2.9), (13.6, 12.4), (2.4, 12.4), (8, 2.9)], 1.7)

    def key(letter):
        def draw(d, p, s):
            d.rounded_rectangle(p(1, 3, 15, 13.4), 3 * s, outline=255, width=round(1.4 * s))
            f = ImageFont.truetype(str(HERE / 'SairaSemiCondensed-SemiBold.ttf'), round(9.4 * s))
            d.text(p(8, 8.1), letter, 255, f, anchor='mm')
        return draw

    def play(d, p, s):
        d.polygon([tuple(p(4, 2.4)), tuple(p(13.6, 8)), tuple(p(4, 13.6))], 255)

    def pause(d, p, s):
        d.rounded_rectangle(p(3.6, 2.6, 6.8, 13.4), .7 * s, 255)
        d.rounded_rectangle(p(9.2, 2.6, 12.4, 13.4), .7 * s, 255)

    def shuffle(d, p, s):
        line(d, p, [(1.6, 4.4), (4.6, 4.4), (9.4, 11.6), (13.2, 11.6)], 1.5)
        line(d, p, [(1.6, 11.6), (4.6, 11.6), (5.9, 9.7)], 1.5)
        line(d, p, [(8.2, 6.2), (9.4, 4.4), (13.2, 4.4)], 1.5)
        for y in (4.4, 11.6):
            line(d, p, [(11.6, y - 2), (13.8, y), (11.6, y + 2)], 1.5)

    def repeat(d, p, s):
        line(d, p, [(2.4, 7.6), (2.4, 4.6), (13, 4.6)], 1.5)
        line(d, p, [(13.6, 8.4), (13.6, 11.4), (3, 11.4)], 1.5)
        line(d, p, [(11.2, 2.4), (13.4, 4.6), (11.2, 6.8)], 1.5)
        line(d, p, [(4.8, 9.2), (2.6, 11.4), (4.8, 13.6)], 1.5)

    def heart(d, p, s):
        d.polygon([tuple(p(8 + 6.2 * (math.sin(t) ** 3), 7.4 - .385 * (13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t))))
                   for t in np.linspace(0, 2 * math.pi, 120)], 255)

    def note(d, p, s):
        d.ellipse(p(2.2, 10, 7, 14), 255)
        line(d, p, [(6.2, 11.6), (6.2, 2.8), (12.6, 2)], 1.6)
        d.ellipse(p(8.6, 9, 13.4, 13), 255)
        line(d, p, [(12.6, 10.8), (12.6, 2)], 1.6)

    def person(d, p, s):
        d.ellipse(p(5, 1.8, 11, 7.8), 255)
        d.pieslice(p(2, 9.2, 14, 21), 180, 360, 255)

    def disc(d, p, s):
        ring(d, p, 8, 8, 5.8, 1.5)
        d.ellipse(p(6.4, 6.4, 9.6, 9.6), 255)

    def folder(d, p, s):
        d.rounded_rectangle(p(1.6, 4.4, 14.4, 13), 1.4 * s, 255)
        d.rounded_rectangle(p(1.6, 2.8, 7.4, 7), 1.2 * s, 255)

    def device(d, p, s):
        d.rounded_rectangle(p(1, 4.4, 15, 11.8), 3 * s, outline=255, width=round(1.4 * s))
        d.rectangle(p(4.6, 6.4, 11.4, 9.8), 255)

    def check(d, p, s):
        line(d, p, [(3, 8.6), (6.6, 12), (13.2, 4.4)], 1.9)

    names = [library, search, queue, settings, cross, circle, square, triangle, key('L'), key('R'), play, pause,
             shuffle, repeat, heart, note, person, disc, folder, device, check]
    cell = Image.new('L', (256, 32))
    for i, f in enumerate(names):
        cell.paste(icon(16, f), (i % 16 * 16, i // 16 * 16))
    # Discs of 16, 12, 8 and 4 px: the round corners. Then a plain white cell:
    # filled rectangles share the icons' texture, so they need no state change.
    for i, d in enumerate((16, 12, 8, 4)):
        im, dr, k = canvas(16)
        dr.ellipse((0, 0, d * k - 1, d * k - 1), 255)
        cell.paste(im.resize((16, 16), Image.LANCZOS), (80 + i * 16, 16))
    cell.paste(255, (240, 16, 256, 32))
    cell.save('/tmp/icons.png')
    a = np.rint((np.asarray(cell, np.float32) / 255) ** .85 * 15).astype(np.uint8)
    (OUT / 'icons.t4').write_bytes(swizzle((a[:, 0::2] | a[:, 1::2] << 4).tobytes(), 128))


# The disc: a cover printed on a UMD-like disc in a clear shell. Geometry in
# texels of a 256 px texture; the program draws every layer over the same square.
RADIUS, HUB, HOLE = 108.0, 21.0, 8.0
S = 3


def grid():
    n = 256 * S
    y, x = np.mgrid[0:n, 0:n].astype(np.float32)
    return (x + .5) / S - 128, (y + .5) / S - 128


def cover(d):
    """Antialiased coverage of a signed distance in texels."""
    return np.clip(.5 - d * S, 0, 1)


def down(rgb, a):
    """Averages the supersampled image, colours weighted by their alpha."""
    n = 256
    rgb = np.broadcast_to(np.asarray(rgb, np.float32), a.shape + (3,)) if np.ndim(rgb) < 3 else rgb
    pa = a.reshape(n, S, n, S).mean((1, 3))
    prgb = (rgb * a[..., None]).reshape(n, S, n, S, 3).mean((1, 3)) / np.maximum(pa, 1e-6)[..., None]
    return prgb, pa


def over(base, rgb, a):
    b_rgb, b_a = base
    rgb = np.asarray(rgb, np.float32)
    out_a = a + b_a * (1 - a)
    out = (rgb * a[..., None] + b_rgb * (b_a * (1 - a))[..., None]) / np.maximum(out_a, 1e-6)[..., None]
    return out, out_a


def save(name, layer):
    """256 colours with their alpha: 64 KB instead of 256 KB."""
    rgb, a = down(*layer)
    rng = np.random.default_rng(1)
    px = np.concatenate([np.clip(rgb, 0, 1), np.clip(a, 0, 1)[..., None]], 2) * 255
    im = np.clip(px + rng.uniform(-.5, .5, px.shape), 0, 255).round().astype(np.uint8)
    im[im[..., 3] == 0] = 0
    flat = im.reshape(-1, 4).astype(np.float32)
    flat[:, :3] *= flat[:, 3:] / 255                    # what the eye sees is premultiplied
    seen = np.unique(flat[flat[:, 3] > 0], axis=0)
    centres = seen[rng.choice(len(seen), 255, replace=len(seen) < 255)]
    sample = seen[rng.choice(len(seen), min(len(seen), 12000), replace=False)]
    for _ in range(18):
        near = ((sample[:, None] - centres[None]) ** 2).sum(2).argmin(1)
        for k in range(255):
            hit = sample[near == k]
            if len(hit):
                centres[k] = hit.mean(0)
    centres = np.concatenate([np.zeros((1, 4), np.float32), centres])
    index = np.concatenate([((part[:, None] - centres[None]) ** 2).sum(2).argmin(1) for part in np.array_split(flat, 64)])
    colours = centres.copy()
    colours[:, :3] = np.clip(colours[:, :3] * 255 / np.maximum(colours[:, 3:], 1), 0, 255)
    table = colours.round().astype(np.uint8)
    (OUT / f'{name}.t8').write_bytes(table.tobytes() + swizzle(index.astype(np.uint8).tobytes(), 256))
    Image.fromarray(table[index].reshape(256, 256, 4)).save(f'/tmp/{name}.png')


def layers():
    """Shell, gloss and blank label, before they are reduced to 256 px."""
    x, y = grid()
    r = np.hypot(x, y)
    angle = np.arctan2(y, x)
    light = np.clip(.5 + .5 * np.cos(angle + math.radians(125)), 0, 1)      # from the upper left

    # Shell: a circle that ends in a flat foot, as on a UMD.
    foot = np.maximum(np.abs(x) - 84 - (y - 20) * -.10, np.abs(y - 62) - 58)
    corner = np.hypot(np.maximum(np.abs(x) - 72, 0), np.maximum(y - 104, 0)) - 14
    foot = np.where((np.abs(x) > 72) & (y > 104), corner, foot)
    foot = np.where(y < 20, 1e3, foot)
    d = np.minimum(r - 117.5, foot)
    inside = cover(d)
    face = inside * (.13 + .10 * light)
    layer = (np.broadcast_to(np.float32([.86, .89, .96]), r.shape + (3,)), face)
    rim = cover(np.abs(d + 1.1) - .9)
    layer = over(layer, np.broadcast_to(np.float32([1, 1, 1]), r.shape + (3,)), rim * (.22 + .5 * light))
    well = cover(np.abs(r - 111.5) - 1.1)
    layer = over(layer, np.broadcast_to(np.float32([0, 0, 0]), r.shape + (3,)), well * .30)
    for sx in (-1, 1):                                                       # two moulded notches
        q = np.maximum(np.abs(x - sx * 82) - 5, np.abs(y - 98) - 5)
        layer = over(layer, np.broadcast_to(np.float32([0, 0, 0]), r.shape + (3,)), cover(np.abs(q) - .8) * .35 * (d < -3))
    shell = layer

    # Gloss: what stays still while the label turns. Sheen, rim, hub and hole.
    ring = cover(r - RADIUS)
    fan = np.clip(np.cos(2 * (angle + math.radians(62))), 0, 1) ** 10
    sheen = ring * fan * np.clip((r - HUB) / 60, 0, 1) * .20
    layer = (np.broadcast_to(np.float32([1, 1, 1]), r.shape + (3,)), sheen)
    layer = over(layer, np.broadcast_to(np.float32([0, 0, 0]), r.shape + (3,)), ring * np.clip((r - 98) / 10, 0, 1) ** 2 * .30)
    layer = over(layer, np.broadcast_to(np.float32([1, 1, 1]), r.shape + (3,)), cover(np.abs(r - RADIUS + 1) - .7) * (.15 + .55 * light))
    shadow = np.exp(-np.maximum(r - HUB, 0) / 4) * (r > HUB) * .45
    layer = over(layer, np.broadcast_to(np.float32([0, 0, 0]), r.shape + (3,)), shadow)
    steel = .56 + .30 * np.cos(2 * (angle + math.radians(125))) + .10 * np.cos(6 * angle + 1)
    steel = np.clip(steel - .10 * (np.abs(r - 15) < 1.2), .12, .97)[..., None] * np.float32([.97, .98, 1.0])
    layer = over(layer, steel, cover(r - HUB))
    layer = over(layer, np.broadcast_to(np.float32([.05, .05, .06]), r.shape + (3,)), cover(r - HOLE))
    layer = over(layer, np.broadcast_to(np.float32([1, 1, 1]), r.shape + (3,)), cover(np.abs(r - HOLE) - .6) * .5)
    gloss = layer

    # Blank label: bare metal with the colours a data side throws.
    hue = (angle / math.pi * 2 + r / 80) % 1
    tint = np.stack([.5 + .5 * np.cos(2 * math.pi * (hue + k)) for k in (0, .33, .67)], 2)
    band = np.clip(np.cos(2 * (angle + math.radians(62))), 0, 1)[..., None] ** 3
    metal = (.40 + .10 * light + .03 * np.sin(r * 1.1))[..., None] * np.float32([.94, .96, 1.0])
    return shell, gloss, (np.clip(metal + band * (tint - .35) * .28, 0, 1), cover(r - RADIUS))


def disc():
    for name, layer in zip(('shell', 'gloss', 'blank'), layers()):
        save(name, layer)


def menu():
    """What the PSP's own menu shows: the icon, and the picture behind it."""
    shell, gloss, blank = layers()
    x, y = grid()

    def picture(width, height, cx, cy, size, label, wash):
        rgb, a = over(over(shell, *label), *gloss)
        art = Image.fromarray((np.concatenate([rgb * a[..., None], a[..., None]], 2) * 255).clip(0, 255).round().astype(np.uint8), 'RGBa').convert('RGBA')
        art = art.resize((size, size), Image.LANCZOS)
        v, u = np.mgrid[0:height, 0:width].astype(np.float32)
        u, v = u / width, v / height
        base = (wash[0] * (1 - u)[..., None] + wash[1] * u[..., None]) * (1.15 - .75 * v)[..., None] + 14
        base += np.random.default_rng(1).uniform(-.5, .5, base.shape[:2] + (1,))
        out = Image.fromarray(base.clip(0, 255).round().astype(np.uint8)).convert('RGBA')
        whole = Image.new('RGBA', out.size)
        whole.paste(art, (cx - size // 2, cy - size // 2))
        return Image.alpha_composite(out, whole).convert('RGB')

    violet, plum = np.float32([58, 46, 92]), np.float32([96, 48, 78])
    XMB.mkdir(parents=True, exist_ok=True)
    picture(480, 272, 486, 138, 279, blank, (violet * .8, plum * .8)).save(XMB / 'PIC1.PNG', optimize=True)
    # Small, the disc needs a printed label: a sun over water.
    label = np.empty(x.shape + (3,), np.float32)
    t = ((y + 108) / 216)[..., None]
    label[:] = np.float32([.98, .86, .66]) * (1 - t) + np.float32([.93, .60, .48]) * t
    label = np.where((np.hypot(x - 34, y + 48) < 38)[..., None], np.float32([1, .96, .84]), label)
    for level, colour in ((18, [.42, .70, .66]), (46, [.20, .52, .54]), (76, [.10, .34, .42])):
        crest = level + 9 * np.sin(x / 23 + level) + 5 * np.sin(x / 11 + level * 2)
        label = np.where((y > crest)[..., None], np.float32(colour), label)
    picture(144, 80, 78, 44, 104, (label, blank[1]), (violet * 1.5, plum * 1.5)).save(XMB / 'ICON0.PNG', optimize=True)


if __name__ == '__main__':
    OUT.mkdir(parents=True, exist_ok=True)
    with ProcessPoolExecutor() as pool:
        jobs = [pool.submit(bake_font, *f) for f in FONTS] + [pool.submit(icons), pool.submit(disc), pool.submit(menu)]
        for job in jobs:
            job.result()
    for f in sorted(OUT.iterdir()):
        print(f.name, f.stat().st_size)
