# The channel's picture (BSD쿤) as pixel art: 40x40 dots, 20 times larger = 800x800 for YouTube
# python logo.py [folder] -> logo-a.png, logo-b.png, logo-c.png and logo-sheet.png (how each looks in the round frame, large and small)
import math, os, sys
from PIL import Image, ImageDraw
H = os.path.dirname(os.path.abspath(__file__)); OUT = sys.argv[1] if len(sys.argv) > 1 else H + '/logo'
N, Z = 40, 20
INK, CREAM, SHADE, WHITE, RED, PINK, MINT, TEAL, YELLOW, GOLD, VIOLET, NIGHT = '#15102a', '#fff0c4', '#e2b877', '#ffffff', '#ff3b5c', '#ff8fb0', '#35e6bd', '#13a58a', '#ffd23e', '#ffb300', '#6b35ff', '#0f1a2b'
KEY = {'#': INK, 'w': WHITE, 'r': RED, 'p': PINK, 'm': MINT, 't': TEAL, 'y': YELLOW, 'c': CREAM, 's': SHADE, 'g': GOLD, 'v': VIOLET}
class Art:
    def __init__(s, bg): s.bg = bg; s.im = Image.new('RGBA', (N, N)); s.d = ImageDraw.Draw(s.im)
    def poly(s, p, c): s.d.polygon(p, fill=c)
    def oval(s, x0, y0, x1, y1, c): s.d.ellipse((x0, y0, x1, y1), fill=c)
    def line(s, p, c, w=1): s.d.line(p, fill=c, width=w)
    def dots(s, x, y, rows, flip=False):
        for j, r in enumerate(rows.strip('\n').split('\n')):
            for i, ch in enumerate(reversed(r) if flip else r):
                if ch in KEY: s.im.putpixel((x + i, y + j), Image.new('RGB', (1, 1), KEY[ch]).getpixel((0, 0)) + (255,))
    def edge(s, c=INK):                                   # one dot of ink around every color drawn so far
        a = s.im.load(); o = Image.new('RGBA', (N, N)); p = o.load(); k = Image.new('RGB', (1, 1), c).getpixel((0, 0)) + (255,)
        for y in range(N):
            for x in range(N):
                if not a[x, y][3] and any(0 <= x + i < N and 0 <= y + j < N and a[x + i, y + j][3] and a[x + i, y + j] != k for i, j in ((1, 0), (-1, 0), (0, 1), (0, -1))): p[x, y] = k
        o.alpha_composite(s.im); s.im = o; s.d = ImageDraw.Draw(s.im)
    def done(s): b = s.bg() if callable(s.bg) else Image.new('RGBA', (N, N), s.bg); b.alpha_composite(s.im); return b.convert('RGB').resize((N * Z, N * Z), Image.NEAREST)
def rays(a, b, cx=20, cy=20, n=16):
    im = Image.new('RGBA', (N, N), a)
    for y in range(N):
        for x in range(N):
            if int((math.atan2(y - cy, x - cx) / math.pi + 1) * n / 2 + .25) % 2: im.putpixel((x, y), Image.new('RGBA', (1, 1), b).getpixel((0, 0)))
    return im
def swirl(s, cx, cy, r, gap=3.6, turn=0, c=INK, bg=WHITE):  # a dizzy eye: a spiral on a white disc
    for y in range(N):
        for x in range(N):
            u, v = x - cx, y - cy; q = math.hypot(u, v)
            if q > r + .3: continue
            on = ((q / gap - (math.atan2(v, u) + turn) / 2 / math.pi) % 1) < .47
            s.im.putpixel((x, y), Image.new('RGBA', (1, 1), c if on or q > r - 1.25 else bg).getpixel((0, 0)))
FONT = {'B': ('##.', '#.#', '##.', '#.#', '##.'), 'S': ('.##', '#..', '.#.', '..#', '##.'), 'D': ('##.', '#.#', '#.#', '#.#', '##.')}
def word(s, x, y, t, c):
    for k, ch in enumerate(t):
        for j, r in enumerate(FONT[ch]):
            for i, q in enumerate(r):
                if q == '#': s.d.point((x + k * 4 + i, y + j), fill=c)
def legs(s, L, c, w=2):
    for p in L: s.line(p, c, w)
def dryer():                                              # A: the hair dryer of the first logo, alive: teeth and a tongue in the nozzle, a mad eye for a fan, four legs
    s = Art(lambda: rays(YELLOW, '#ffc21f', 25, 15))
    legs(s, [((23, 29), (14, 26), (9, 32)), ((23, 30), (18, 31), (16, 36)), ((25, 30), (29, 31), (29, 35)), ((25, 29), (32, 25), (34, 30))], TEAL); s.edge()
    s.poly([(20, 21), (28, 21), (27, 30), (21, 30)], MINT); s.poly([(26, 21), (28, 21), (27, 30), (25, 30)], TEAL); s.edge()
    s.poly([(25, 6), (10, 9), (10, 20), (25, 23)], MINT); s.oval(17, 6, 34, 23, MINT); s.poly([(10, 18), (17, 20), (25, 23), (19, 23), (10, 20)], TEAL); s.edge()
    s.poly([(7, 7), (11, 7), (11, 22), (7, 22)], CREAM); s.poly([(10, 7), (11, 7), (11, 22), (10, 22)], SHADE); s.oval(3, 7, 10, 22, CREAM); s.edge(); s.oval(4, 9, 9, 20, INK)
    s.dots(5, 10, ".ww.\nwwww\nw.w."); s.poly([(7, 15), (3, 15), (1, 18), (1, 22), (3, 22), (4, 18), (7, 18)], RED); s.edge()
    swirl(s, 26, 14.5, 7, 3.5); s.d.rectangle((22, 24, 23, 25), fill=RED); s.d.rectangle((22, 27, 23, 28), fill=YELLOW); return s
def bug():                                                # B: the dragoon of the videos as an otaku: swirl glasses, a BSD headband, too much grin
    s = Art(lambda: rays(VIOLET, '#7a48ff', 20, 20))
    legs(s, [((9, 20), (4, 15), (2, 21)), ((30, 20), (35, 15), (37, 21)), ((12, 28), (6, 27), (6, 33)), ((27, 28), (33, 27), (33, 33))], TEAL, 2); s.edge()
    s.oval(7, 3, 32, 35, MINT); s.oval(12, 5, 18, 7, '#a5ffe9'); s.edge(); s.poly([(33, 10), (36, 7), (35, 10), (36, 13), (33, 12)], WHITE); s.edge()
    s.poly([(8, 8), (31, 8), (32, 14), (7, 14)], WHITE); s.edge(); word(s, 14, 9, 'BSD', RED)
    s.d.rectangle((7, 16, 32, 24), fill=MINT); s.d.line((6, 16, 6, 24), fill=INK); s.d.line((33, 16, 33, 24), fill=INK); s.d.line((7, 15, 32, 15), fill=INK)
    swirl(s, 13, 21, 6, 3.4); swirl(s, 26, 21, 6, 3.4, turn=math.pi); s.d.rectangle((19, 20, 20, 21), fill=INK)
    s.poly([(11, 27), (28, 27), (25, 32), (14, 32)], INK); s.d.rectangle((12, 28, 27, 28), fill=WHITE); s.d.point([(15, 28), (18, 28), (21, 28), (24, 28)], fill='#c9c4dc')
    s.poly([(18, 30), (24, 30), (24, 35), (22, 37), (20, 37), (18, 35)], RED); s.d.line((21, 31, 21, 34), fill='#c81e44'); s.edge(); return s
def kun():                                                # C: kun himself in the wind of the dryer
    s = Art(lambda: rays('#ff5fa2', '#ff7db4', -4, 14, 26)); hair, lit = '#2b1c4d', '#5a3fa0'
    s.oval(6, 11, 27, 36, '#ffd9b0'); s.edge()
    for q in ([(8, 9), (22, 5), (36, 6), (26, 10)], [(12, 8), (24, 9), (39, 14), (25, 16)], [(16, 12), (26, 14), (37, 22), (27, 22)], [(24, 18), (28, 20), (33, 28), (27, 27)]): s.poly(q, hair)
    s.poly([(5, 20), (5, 12), (10, 6), (20, 5), (27, 8), (28, 20), (26, 16), (22, 14), (19, 17), (16, 14), (12, 17), (9, 14), (6, 18)], hair); s.d.line((0, 5, 39, 5), fill=(0, 0, 0, 0)); s.edge()
    s.line([(12, 8), (20, 6), (30, 6)], lit); s.line([(18, 11), (27, 12), (34, 14)], lit); s.line([(26, 17), (32, 20)], lit)
    swirl(s, 11, 22, 6, 3.4); swirl(s, 23, 22, 6, 3.4, turn=math.pi); s.d.rectangle((16, 21, 17, 22), fill=INK)
    s.poly([(9, 29), (24, 29), (21, 34), (12, 34)], INK); s.d.rectangle((10, 30, 23, 30), fill=WHITE); s.d.rectangle((13, 33, 19, 33), fill=RED)
    for y, a, b in ((4, 2, 7), (10, 0, 4)): s.d.line((a + 2, y + 4, b, y + 4), fill=WHITE)
    return s
def sheet(A):                                             # as YouTube shows it: cut round, on its dark page, 400, 98 and 48 dots wide
    S = Image.new('RGB', (len(A) * 440 + 20, 580), '#0f0f0f')
    for j, im in enumerate(A):
        x = 30 + j * 440
        for w, px, py in ((400, 0, 20), (98, 90, 450), (48, 240, 475)):
            m = Image.new('L', (w * 4, w * 4)); ImageDraw.Draw(m).ellipse((0, 0, w * 4 - 1, w * 4 - 1), fill=255); S.paste(im.resize((w, w), Image.LANCZOS), (x + px, py), m.resize((w, w), Image.LANCZOS))
    return S
if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True); A = [f().done() for f in (dryer, bug, kun)]
    for k, im in zip('abc', A): im.save(OUT + '/logo-%s.png' % k, optimize=True)
    sheet(A).save(OUT + '/logo-sheet.png', optimize=True)
