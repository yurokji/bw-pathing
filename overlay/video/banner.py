# The channel's banner (BSD쿤): on the left a game as one sees it, on the right the same place as the engine sees it, turned over in the middle,
# where the round logo sits. 256x144 dots, 10 times larger = 2560x1440
# python banner.py [folder] -> banner.png and banner-sheet.png (what a computer, a phone and a television show of it)
import math, os, sys
from PIL import Image, ImageDraw
from logo import bug, OUT
W, H, Z, FLOOR = 256, 144, 10, 12                         # places count from the middle; the ground begins 12 dots under it
SAFE = (1546, 423)                                        # 1235x338 of 2048x1152, the part every screen shows
SKY, WIRE, FAINT, KNOT, BOX = '#1b1042', '#6f55e8', '#2f2170', '#d9ceff', '#ff5c8a'
# mountains: corners, then triangles (three corners and a color); the farthest first
PEAKS = [
 ([(-134, 12), (-104, -13), (-78, 12), (-108, 12), (-98, 1)], [(0, 1, 3, '#3a2a86'), (1, 4, 3, '#33247a'), (1, 2, 4, '#2a1c66'), (4, 2, 3, '#2e2070')]),
 ([(-92, 12), (-66, -17), (-36, 12), (-68, 12), (-58, -1)], [(0, 1, 3, '#5a43c4'), (1, 4, 3, '#4c37ae'), (1, 2, 4, '#3b2a8c'), (4, 2, 3, '#443199')]),
 ([(-52, 12), (-38, 2), (-22, 12), (-40, 12)], [(0, 1, 3, '#7a5cff'), (1, 2, 3, '#6246dc')])]
GEM = ['..w#...', '.w###..', 'w#####.', '######d', '.####d.', '..##d..', '...d...']
TREE = ['...mmmm...', '.mlmmmmmm.', 'mllmmmmmmt', 'mlmmmmmmmt', 'mmmmmmmmtt', '.mmmmmttt.', '...tttt...', '....bb....', '....bb....', '....bb....']
SLIME = ['...ooooo...', '..olooooo..', '.oloooooood', '.ooeooeoood', 'oooeooeoood', 'oooooooooodd', 'ddddddddddd.']
INKS = {'w': '#fff6cf', '#': '#ffd23e', 'd': '#e39a1e', 'm': '#35e6bd', 'l': '#a5ffe9', 't': '#13a58a', 'b': '#7d4a86', 'o': '#ffb02e', 'e': '#15102a'}
THINGS = [(TREE, -84, FLOOR), (TREE, -112, FLOOR), (SLIME, -30, FLOOR), (GEM, -28, -6), (GEM, -40, -11), (GEM, -52, -6)]  # picture, left edge, foot
def rgb(c): return tuple(int(c[i:i + 2], 16) for i in (1, 3, 5))
def mix(a, b, k): return tuple(round(p + (q - p) * k) for p, q in zip(rgb(a), rgb(b)))
def banner():
    im = Image.new('RGB', (W, H), SKY); d = ImageDraw.Draw(im); X, Y = W // 2, H // 2
    P = lambda p, side: (X + p[0], Y + p[1]) if side < 0 else (X - 1 - p[0], Y + p[1])
    # the engine's view: a grid, wires, boxes
    for x in range(X, W, 8): d.line((x, 0, x, H), fill=mix(SKY, FAINT, .55))
    for y in range((Y + FLOOR) % 8, H, 8): d.line((X, y, W, y), fill=mix(SKY, FAINT, .55))
    for C, T in PEAKS:
        d.polygon([P(C[i], 1) for i in (0, 1, 2)], fill=SKY)
        for a, b, c, _ in T: d.line([P(C[i], 1) for i in (a, b, c, a)], fill=WIRE)
        for q in C: x, y = P(q, 1); d.rectangle((x - 1, y - 1, x, y), fill=KNOT)
    d.rectangle((X, Y + FLOOR, W, H), fill=SKY)
    for x in range(X, W, 8): d.line((x, Y + FLOOR, x, H), fill=FAINT)
    for y in range(Y + FLOOR, H, 8): d.line((X, y, W, y), fill=FAINT)
    d.line((X, Y + FLOOR, W, Y + FLOOR), fill='#35e6bd')
    # the player's view
    for C, T in PEAKS:
        for a, b, c, f in T: d.polygon([P(C[i], -1) for i in (a, b, c)], fill=f)
    
    for y in range(Y + FLOOR, H): d.line((0, y, X - 1, y), fill=mix('#13806f', SKY, max(0, (y - Y - FLOOR - 9) // 6 + 1) * .1))
    d.rectangle((0, Y + FLOOR, X - 1, Y + FLOOR + 1), fill='#35e6bd')
    for x in range(0, X, 4): d.point([(x, Y + FLOOR + 2), (x + 1, Y + FLOOR + 2)], fill='#35e6bd')
    for y in range(Y + FLOOR + 5, H, 5):
        for x in range((y * 7) % 13, X, 13): d.rectangle((x, y, x + 1, y), fill=mix('#0f6a5d', SKY, max(0, (y - Y - FLOOR - 9) // 6 + 1) * .1))
    for t, x0, foot in THINGS:
        w, h = max(map(len, t)), len(t); x1, y0 = P((x0 - 1, foot - h - 1), 1); d.rectangle((x1 - w - 1, y0, x1, y0 + h + 1), outline=BOX, fill=SKY if t is SLIME else None)
        for j, r in enumerate(t):
            for i, ch in enumerate(r):
                if ch in INKS:
                    d.point((X + x0 + i, Y + foot - h + j), fill=INKS[ch]); x, y = P((x0 + i, foot - h + j), 1)
                    if ch == 'e': d.point((x, y), fill='#ffffff')
    # the middle, where one turns into the other
    src = im.copy()
    for y in range(H):
        for k in range(1, 7):
            if (y * 5 + k * 3) % 7 >= k: im.putpixel((X - 1 + k, y), src.getpixel((X - 1, y)))
    return im
def sheet(b, logo):
    def ring(w): m = Image.new('L', (w * 4, w * 4)); ImageDraw.Draw(m).ellipse((0, 0, w * 4 - 1, w * 4 - 1), fill=255); return logo.resize((w, w), Image.LANCZOS), m.resize((w, w), Image.LANCZOS)
    S = Image.new('RGB', (1600, 1500), '#0f0f0f'); c = b.crop((0, 508, 2560, 931)).resize((1560, 258), Image.LANCZOS); S.paste(c, (20, 20)); l, m = ring(150); S.paste(l, (20, 296), m)
    p = b.crop(((2560 - SAFE[0]) // 2, 508, (2560 + SAFE[0]) // 2, 931)); w = 760; p = p.resize((w, w * 423 // 1546), Image.LANCZOS)
    for x in (20, 820): S.paste(p, (x, 480))
    l, m = ring(142); S.paste(l, (20 + w // 2 - 71, 480 + 104 - 71), m); S.paste(l, (820 + w // 2 - 71, 480 + 208 - 71), m); S.paste(b.resize((1280, 720), Image.LANCZOS), (160, 770)); return S
if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True); b = banner().resize((W * Z, H * Z), Image.NEAREST); b.save(OUT + '/banner.png', optimize=True); sheet(b, bug().done()).save(OUT + '/banner-sheet.png', optimize=True); print(b.size, os.path.getsize(OUT + '/banner.png'))
