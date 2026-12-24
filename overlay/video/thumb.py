# Thumbnails: the game's own dragoons (positions of the recorded Flow run) turned into water. python thumb.py [a b c]
# The water is a height field: where it is high enough there is water, its slope bends the picture behind it and catches the light.
import sys, os, numpy as np
from PIL import Image, ImageFilter
import shot
W, H = 1920, 1080; D = os.path.abspath(shot.W + '/..'); yy, xx = np.mgrid[0:H, 0:W].astype('f4')
(BODY, _), COL = shot.atlas(shot.W + '/flow/atlas.bin'); GROUND, PAL, _ = shot.picture(shot.W + '/flow/ground.bin'); FLOW, ONE = shot.units('flow'), shot.units('stuck')
def blur(a, s):
    p = int(3 * s) + 1; b = np.pad(a, p, mode='edge'); fy = np.fft.fftfreq(b.shape[0])[:, None]; fx = np.fft.rfftfreq(b.shape[1])[None]
    return np.fft.irfft2(np.fft.rfft2(b) * np.exp(-2 * (np.pi * s) ** 2 * (fy ** 2 + fx ** 2)), b.shape)[p:-p, p:-p].astype('f4')
def step(a, lo, hi): t = np.clip((a - lo) / (hi - lo), 0, 1); return t * t * (3 - 2 * t)
def epx(a):  # doubles pixel art without steps
    P = np.pad(a, ((1, 1), (1, 1), (0, 0)), mode='edge').astype(int); k = P[..., 0] | P[..., 1] << 8 | P[..., 2] << 16 | P[..., 3] << 24
    A, L, R, B, C = k[:-2, 1:-1], k[1:-1, :-2], k[1:-1, 2:], k[2:, 1:-1], k[1:-1, 1:-1]; o = np.repeat(np.repeat(C, 2, 0), 2, 1)
    for (y, x), c, v in (((0, 0), (L == A) & (L != B) & (A != R), A), ((0, 1), (A == R) & (A != L) & (R != B), R), ((1, 0), (B == L) & (B != R) & (L != A), L), ((1, 1), (R == B) & (R != A) & (B != L), B)): o[y::2, x::2][c] = v[c]
    return np.stack([o & 255, o >> 8 & 255, o >> 16 & 255, o >> 24 & 255], -1).astype('u1')
CACHE, BIG = {}, {}
def dragoon(f, ci, size):  # size: height in px of a 64 px cell
    f = int(f)
    if (f, ci) not in CACHE:
        a = BODY[f & 0x3fff]; r = np.zeros(a.shape + (4,), 'u1'); r[..., 3] = (a > 0) * 255; r[..., :3] = PAL[np.where((a >= 8) & (a < 16), COL[ci][np.clip(a.astype(int) - 8, 0, 7)], a)] * (a > 0)[..., None]
        r = r[:, ::-1] if f & 0x4000 else r; c = np.zeros((64, 64, 4), 'u1'); h, w = a.shape; c[(64 - h) // 2:(64 - h) // 2 + h, (64 - w) // 2:(64 - w) // 2 + w] = r; BIG[f, ci] = Image.fromarray(np.dstack([np.clip((c[..., :3] / 255) ** .68 * 300, 0, 255), c[..., 3]]).astype('u1')); e = epx(epx(epx(c))).astype('f4'); e[..., :3] = np.clip((e[..., :3] / 255) ** .72 * 290, 0, 255); CACHE[f, ci] = Image.fromarray(e.astype('u1'))
    if size > 700: return BIG[f, ci].resize((int(size), int(size)), Image.NEAREST)
    return CACHE[f, ci].resize((int(size), int(size)), Image.LANCZOS)
def over(img, layer, x=0, y=0, o=1):
    l = np.asarray(layer).astype('f4'); h, w = l.shape[:2]; x, y = int(x), int(y); x0, y0, x1, y1 = max(0, x), max(0, y), min(W, x + w), min(H, y + h)
    if x1 <= x0 or y1 <= y0: return
    l = l[y0 - y:y1 - y, x0 - x:x1 - x]; a = l[..., 3:] / 255 * o; img[y0:y1, x0:x1] = img[y0:y1, x0:x1] * (1 - a) + l[..., :3] * a
def ground(cx, cy, w, gain=1.5):
    h = w * H / W; g = Image.fromarray(PAL[GROUND]).crop((int(cx - w / 2), int(cy - h / 2), int(cx + w / 2), int(cy + h / 2))).resize((W, H), Image.LANCZOS); a = np.asarray(g).astype('f4') / 255; m = a.mean(-1, keepdims=True); return np.clip(np.clip(m + (a - m) * 1.25, 0, 1) ** .8 * gain * 200, 0, 255)
def blob(F, x, y, r, k=1.):
    R = int(r * 2.6) + 2; x0, x1, y0, y1 = max(0, int(x - R)), min(W, int(x + R)), max(0, int(y - R)), min(H, int(y + R))
    if x1 > x0 and y1 > y0: F[y0:y1, x0:x1] += k * np.exp(-((xx[y0:y1, x0:x1] - x) ** 2 + (yy[y0:y1, x0:x1] - y) ** 2) / (r * r))
RIP = sum(np.sin(xx * np.cos(a) / l + yy * np.sin(a) / l + p) for a, l, p in ((.4, 19, 0), (1.3, 27, 2), (2.2, 15, 4), (2.9, 34, 1), (.9, 11, 5))) / 5
def water(img, F, t=.5, depth=1., tint=(28, 200, 235), deep=(4, 70, 150), bend=70, ripple=.05, k=1.):
    a = step(F, t - .05, t + .05); T = np.clip(F - t, 0, None); h = np.sqrt(T / (T + .5)) + ripple * RIP * step(F, t, t + .5); h = blur(h, 2.2); gy, gx = np.gradient(h); nx, ny = -gx * 26, -gy * 26; n = np.sqrt(nx * nx + ny * ny + 1)
    X = np.clip(xx + nx * bend * .5, 0, W - 1).astype(int); Y = np.clip(yy + ny * bend * .5, 0, H - 1).astype(int); back = img[Y, X]
    m = np.clip(.38 + .34 * T, .38, .82)[..., None] * depth; c = back * (1 - m) * 1.1 + (np.array(tint, 'f4') * (1 - step(T, .2, 2.2))[..., None] + np.array(deep, 'f4') * step(T, .2, 2.2)[..., None] * 1.15) * m
    L = np.array((-.5, -.68, .54)); d = (nx * L[0] + ny * L[1] + L[2]) / n; spec = np.clip(d, 0, 1) ** 26; c = c * (.78 + .42 * np.clip(d, 0, 1))[..., None] + spec[..., None] * 255 * .95
    c += (np.clip(RIP * 1.3 - .35, 0, 1) ** 2 * 190 * step(F, t + .1, t + .6))[..., None] * np.array((.7, 1, 1))
    rim = np.exp(-((F - t - .10) / .05) ** 2); c += rim[..., None] * np.array((120, 190, 200)); edge = np.exp(-((F - t + .02) / .035) ** 2); sh = step(blur(a, 9), .05, .9) * (1 - a) * .45
    img *= (1 - sh)[..., None]; o = np.clip(c, 0, 255) * (1 - .5 * edge[..., None]) + np.array((0, 30, 70)) * .5 * edge[..., None]; img[:] = img * (1 - a[..., None] * k) + o * a[..., None] * k; return a
def splash(F, x, y, n, R, r, rng, dirs=(0, 2 * np.pi)):
    for _ in range(n): a = rng.uniform(*dirs); d = R * rng.uniform(.3, 1) ** .7; blob(F, x + np.cos(a) * d, y + np.sin(a) * d, r * rng.uniform(.35, 1), 1.5)
def html(body, css=''):
    from playwright.sync_api import sync_playwright; import io
    out = []
    with sync_playwright() as p:
        b = p.chromium.launch(channel='msedge'); g = b.new_page(viewport=dict(width=W, height=H))
        for q in body: g.set_content('<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Black+Han+Sans&family=Bagel+Fat+One&family=Do+Hyeon&family=Jua&display=block"><style>*{margin:0}body{width:1920px;height:1080px;overflow:hidden;position:relative;font-family:"Black Han Sans"}div{position:absolute;white-space:nowrap;line-height:1}math{font-family:"Cambria Math"}' + css + '</style>' + q, wait_until='networkidle'); g.evaluate('document.fonts.ready'); out.append(Image.open(io.BytesIO(g.screenshot(omit_background=True))).convert('RGBA'))
        b.close()
    return out
u = '<mi mathvariant="bold">u</mi>'; dt = f'<mfrac><mrow><mo>∂</mo>{u}</mrow><mrow><mo>∂</mo><mi>t</mi></mrow></mfrac>'; NAB = '<mo>∇</mo>'
NS = f'<math display="block"><mi>ρ</mi><mo stretchy="true">(</mo>{dt}<mo>+</mo>{u}<mo>·</mo>{NAB}{u}<mo stretchy="true">)</mo><mo>=</mo><mo>−</mo>{NAB}<mi>p</mi><mo>+</mo><mi>μ</mi><msup>{NAB}<mn>2</mn></msup>{u}<mo>+</mo><mi mathvariant="bold">f</mi></math>'
DIV = f'<math display="block">{NAB}<mo>·</mo>{u}<mo>=</mo><mn>0</mn></math>'; RE = '<math display="block"><mi>Re</mi><mo>=</mo><mfrac><mrow><mi>ρ</mi><mi>v</mi><mi>L</mi></mrow><mi>μ</mi></mfrac></math>'
eq = lambda m, x, y, z, r=0, o=.6: f'<div style="left:{x}px;top:{y}px;font-size:{z}px;transform:rotate({r}deg);color:rgba(255,255,255,{o});text-shadow:0 2px 14px rgba(0,20,50,.55)">{m}</div>'
word = lambda s, x, y, z, c='#fff', e='#071018', w=.15, r=0: f'<div style="left:{x}px;top:{y}px;font-size:{z}px;color:{c};transform:rotate({r}deg);-webkit-text-stroke:{z * w}px {e};paint-order:stroke fill;filter:{f'drop-shadow(0 {z * .035}px 0 {e})' if w else 'none'}">{s}</div>'
def liquid_word(img, mask, drips, rng):  # letters made of water, on a white and a dark edge so that they read when small
    m = np.asarray(mask)[..., 3].astype('f4') / 255; F = blur(m, 2)
    ys = np.nonzero(m.any(1))[0]; xs = np.nonzero(m.any(0))[0]; bot = ys.max()
    for x in drips:  # (where: 0..1 along the word, where a drop does not change the letter)
        x = xs.min() + x * (xs.max() - xs.min()); c = np.nonzero(m[:, int(x)] > .5)[0]
        if not len(c): continue
        y = c.max(); L = rng.uniform(25, 95)
        for q in np.linspace(-14, L, 16): blob(F, x, y + q, 11 - 4 * max(q, 0) / L, .8)
        blob(F, x, y + L + 4, 14, 1.3)
        if rng.random() < .5: blob(F, x + 2, y + L + 48, 10, 1.6)
    a = step(F, .46, .56); g = blur(a, 11); img[:] = img * (1 - step(g, .02, .10)[..., None]) + np.array((5, 18, 34)) * step(g, .02, .10)[..., None]; g = blur(a, 5); img[:] = img * (1 - step(g, .05, .16)[..., None]) + 255 * step(g, .05, .16)[..., None]
    base = np.zeros_like(img) + np.array((120, 225, 255)); f = step(yy, ys.min(), bot + 60)[..., None]; base = base * (1 - f) + np.array((10, 120, 235)) * f; water(base, F * 1.6, .6, depth=.35, tint=(70, 225, 255), deep=(0, 95, 220), ripple=.03, bend=20); img[:] = img * (1 - a[..., None]) + base * a[..., None]
def wade(img, s, x, y, size, keep=.62, o=.62):  # a dragoon standing in water: the lower part shows through it
    n = np.asarray(s).astype('f4').copy(); h = n.shape[0]; w = step(np.arange(h), h * keep - h * .06, h * keep + h * .06)[:, None]; n[..., 3] *= (1 - o * w); n[..., :3] = n[..., :3] * (1 - .45 * w[..., None]) + np.array((30, 170, 220)) * .45 * w[..., None]; over(img, n, x - size / 2, y - size / 2)
def ring(img, x, y, r, o=.7):
    d = np.sqrt(((xx - x) / 1.0) ** 2 + ((yy - y) / .55) ** 2); a = np.exp(-((d - r) / (r * .06 + 1.5)) ** 2) * o; img[:] = img * (1 - a[..., None]) + np.array((225, 250, 255)) * a[..., None]
def finish(img, name, sat=1.12):
    img = np.clip(img, 0, 255); m = img.mean(-1, keepdims=True); img = np.clip(m + (img - m) * sat, 0, 255); v = 1 - .28 * step(np.hypot((xx - W / 2) / W, (yy - H / 2) / H), .42, .75); im = Image.fromarray((img * v[..., None]).astype('u1')); im.save(D + '/%s.png' % name); im.resize((1280, 720), Image.LANCZOS).save(D + '/%s.jpg' % name, quality=93); return im
def a_river(L):
    rng = np.random.default_rng(4); f, cx, cy, w = 640, 640, 2150, 900; k = W / w; img = ground(cx, cy, w, 1.25); P = lambda p: ((p[0] - cx) * k + W / 2, (p[1] - cy) * k + H / 2); F = np.zeros((H, W), 'f4')
    over(img, L[0])
    for i in range(96):
        for j in range(0, 130, 5):
            x, y = P(FLOW[f + j - 40, i]); blob(F, x, y, 54, .16)
        x, y = P(FLOW[f, i]); blob(F, x, y, 62, .7)
        if rng.random() < .55: splash(F, x, y, 3, 190, 15, rng)
    water(img, np.minimum(F, 3.2), .5, ripple=.09)
    for i in np.argsort(FLOW[f, :, 1]):
        x, y = P(FLOW[f, i]); z = 64 * k * 1.12
        if -z < x < W + z and -z < y < H + z: ring(img, x, y + z * .16, z * .42, .5); wade(img, dragoon(FLOW[f, i, 4], 2, z), x, y, z)
    liquid_word(img, L[2], (.25, .47, .74, .93), rng); over(img, L[1]); return finish(img, 'thumb-a')
def b_genius(L):
    rng = np.random.default_rng(7); img = ground(700, 2500, 900, .62); img = img * .55 + np.array((6, 34, 52)) * .75; over(img, L[0]); F = np.zeros((H, W), 'f4')
    g = np.exp(-(((xx - 1390) / 560) ** 2 + ((yy - 470) / 430) ** 2))[..., None]; img += g * np.array((20, 120, 140))
    for x in range(-40, W + 60, 24): blob(F, x, 1010 + 26 * np.sin(x / 130) - 60 * np.exp(-((x - 1390) / 330) ** 2), 90, .55); blob(F, x, 1090, 90, .8)
    for x in (1130, 1230, 1540, 1650): splash(F, x, 900, 9, 230, 22, rng, (np.pi * 1.1, np.pi * 1.9))
    big = dragoon(208, 2, 1010); over(img, big, 1390 - 505, 455 - 505); over(img, L[3]); water(img, np.minimum(F, 2.6), .5, ripple=.07)
    for x, y, z in ((90, 960, 200), (300, 1000, 230), (540, 965, 210), (770, 1005, 240), (1010, 985, 200), (1800, 975, 220)): ring(img, x, y + z * .14, z * .45, .55); wade(img, dragoon(rng.integers(0, 60), 2, z), x, y, z)
    liquid_word(img, L[2], (.04, .2, .55, .72, .93), rng); over(img, L[1]); return finish(img, 'thumb-b')
def c_beaker(L):
    rng = np.random.default_rng(11); img = ground(2050, 2050, 1500, 1.05); img = np.stack([blur(img[..., c], 5) for c in range(3)], -1) * .5 + np.array((8, 40, 58)) * .5; over(img, L[0]); x0, x1, y0, y1 = 1120, 1740, 190, 1010
    img += np.exp(-(((xx - 1430) / 480) ** 2 + ((yy - 560) / 460) ** 2))[..., None] * np.array((20, 95, 115)); ins = step(np.minimum(np.minimum(xx - x0, x1 - xx), y1 - yy), 0, 6); surf = y0 + 95 + 16 * np.sin(xx / 60) + 9 * np.sin(xx / 23 + 1)
    F = 2.2 * ins * step(yy - surf, -10, 10) * (.45 + .55 * step(np.minimum(np.minimum(xx - x0, x1 - xx), y1 - yy), 0, 90))
    G = []
    for r, yb in enumerate(range(y1 - 95, y0 + 90, -112)):
        for q in range(5): G.append((x0 + 78 + q * 116 + (r % 2) * 26 - 14 + rng.uniform(-14, 14), yb + rng.uniform(-14, 14), rng.uniform(-38, 38), rng.integers(0, 60)))
    for x, y, a, f in sorted(G, key=lambda q: q[1]): s = dragoon(f, 2, 224).rotate(a, Image.BICUBIC); over(img, s, x - 112, y - 112)
    water(img, F, .5, depth=.42, ripple=.10, bend=26)
    S = np.zeros((H, W), 'f4')  # over the rim, down the side, onto the table
    for q in np.linspace(0, 1, 60): blob(S, x1 - 70 + 150 * q ** .7, y0 + 70 - 95 * np.sin(q * np.pi) * .8 + 40 * q, 34, .5)
    for q in np.linspace(0, 1, 70): blob(S, x1 + 72 + 9 * np.sin(q * 9), y0 + 110 + 800 * q, 31 - 6 * np.sin(q * 3), .5)
    for q in np.linspace(-1, 1, 70): blob(S, x1 + 40 + 175 * q, 1030 + 10 * np.cos(q * 5), 46, .42)
    splash(S, 1430, y0 + 60, 26, 300, 24, rng, (np.pi * 1.12, np.pi * 1.88)); water(img, np.minimum(S, 2.4), .5, ripple=.05)
    for x, y, a, z in ((1250, 95, -24, 215), (1640, 120, 28, 230), (1835, 560, 100, 170), (1800, 985, 8, 190)): over(img, dragoon(208 if y < 200 else 20, 2, z).rotate(-a, Image.BICUBIC), x - z / 2, y - z / 2)
    d = np.minimum(np.minimum(xx - x0 + 16, x1 + 16 - xx), y1 + 16 - yy); wall = np.exp(-((d - 8) / 7) ** 2) * (yy > y0 - 30) * (d > -14); img[:] = img * (1 - .8 * wall[..., None]) + np.array((225, 250, 255)) * .8 * wall[..., None]
    for x, w, o in ((x0 + 52, 17, .5), (x0 + 92, 6, .35), (x1 - 40, 9, .3)): h = np.exp(-((xx - x) / w) ** 2) * step(yy, y0 + 10, y0 + 120) * (1 - step(yy, y1 - 220, y1 - 40)) * o; img[:] = img * (1 - h[..., None]) + 255 * h[..., None]
    over(img, L[3]); liquid_word(img, L[2], (.25, .47, .74, .93), rng); over(img, L[1]); return finish(img, 'thumb-c')
if __name__ == '__main__':
    glasses = '<svg style="position:absolute;left:0;top:0" width="1920" height="1080"><g fill="rgba(190,240,255,.28)" stroke="#0b0f16" stroke-width="22"><circle cx="1288" cy="392" r="88"/><circle cx="1492" cy="392" r="88"/><path d="M1374 380q18-22 32 0" fill="none"/></g><g stroke="#fff" stroke-width="13" stroke-linecap="round" opacity=".85"><path d="M1240 380l46-46M1444 380l46-46"/></g><g transform="translate(1390 150) rotate(-7)"><path d="M-92 18v52q92 46 184 0v-52z" fill="#141b28" stroke="#05080d" stroke-width="8"/><path d="M0-62L200 8 0 78-200 8z" fill="#222c40" stroke="#05080d" stroke-width="10" stroke-linejoin="round"/><path d="M0 8L150 36v86" fill="none" stroke="#ffe14d" stroke-width="11"/><circle cx="150" cy="134" r="19" fill="#ffe14d"/></g></svg>'
    ticks = ''.join(f'<div style="left:{1640 - w}px;top:{y}px;width:{w}px;height:9px;background:#eafcff;opacity:.95"></div>' + (f'<div style="left:{1530 - w}px;top:{y - 24}px;font-size:58px;color:#fff;-webkit-text-stroke:9px #06222e;paint-order:stroke fill">{n}</div>' if n else '') for y, w, n in ((880, 90, '24기'), (790, 50, ''), (700, 90, '48기'), (610, 50, ''), (520, 90, '72기'), (430, 50, ''), (340, 90, '96기')))
    LAY = {'a': [eq(NS, 330, 60, 150, 5, .6) + eq(DIV, 60, 850, 150, -6, .62), word('드라군은', 1075, 330, 235, '#ffe14d', r=-3), word('액체다', 930, 560, 335, w=0, r=-3).replace('font-size', 'letter-spacing:14px;font-size')],
           'b': [eq(NS, 40, 50, 118, -3, .6) + eq(DIV, 60, 560, 110, 5, .32) + eq(RE, 1640, 640, 110, 7, .5) + eq(NS, 900, 760, 90, 3, .22), word('드라군', 60, 300, 225, '#ffe14d', r=-3), word('IQ 300', 50, 500, 390, w=0, r=-3), glasses],
           'c': [eq(NS, 30, 760, 128, -4, .6) + eq(DIV, 90, 60, 130, 4, .45), word('드라군은', 70, 210, 262, '#ffe14d', r=-3), word('액체다', 50, 480, 360, w=0, r=-3).replace('font-size', 'letter-spacing:14px;font-size'), ticks]}
    fn = dict(a=a_river, b=b_genius, c=c_beaker); go = sys.argv[1:] or list('abc'); flat = html([q for k in go for q in LAY[k]]); 
    for k in go: n = len(LAY[k]); fn[k](flat[:n]); flat = flat[n:]
    c = Image.new('RGB', (1680, 1000), (24, 24, 24))
    for i, k in enumerate('abc'):
        try: q = Image.open(D + '/thumb-%s.png' % k)
        except OSError: continue
        c.paste(q.resize((830, 467), Image.LANCZOS), (i % 2 * 840, i // 2 * 480)); c.paste(q.resize((246, 138), Image.LANCZOS), (850 + i * 272, 500))
    c.save(D + '/thumbs.png')
