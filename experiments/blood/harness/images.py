"""images.py <dir>: the synthetic covers, written with a width and height header."""
import random, struct, sys
r = random.Random(1)
kinds = {
    "gradient": lambda x, y, n: (x * 255 // (n - 1), y * 255 // (n - 1), (x + y) * 255 // (2 * n - 2), 255),
    "noise": lambda x, y, n: tuple(r.randrange(256) for _ in range(4)),
    "black": lambda x, y, n: (0, 0, 0, 255),
    "white": lambda x, y, n: (255, 255, 255, 255),
    "stripes": lambda x, y, n: (255, 40, 0, 255) if x // 7 % 2 else (0, 90, 255, 0),
}
for name, f in kinds.items():
    for w, h in ((300, 300), (64, 64), (61, 47)):
        with open(f"{sys.argv[1]}/{name}-{w}x{h}.rgba", "wb") as o:
            o.write(struct.pack("<ii", w, h))
            o.write(b"".join(bytes(f(x, y, w)) for y in range(h) for x in range(w)))
