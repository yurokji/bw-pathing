# The game's own pictures (flowshot) -> what the page loads: ground.jpg, sprites-<color>.png, sprites.json, <run>.bin
import json, os, numpy as np
from PIL import Image
W = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'bench-out', 'video', 'shot'); RUNS = ('one', 'stuck', 'flow')
def picture(p):
    b = open(p, 'rb').read(); w, h = np.frombuffer(b, '<i4', 2); pal = np.frombuffer(b, 'u1', 1024, 8).reshape(256, 4)[:, :3]; dark = np.frombuffer(b, 'u1', 256, 1032); return np.frombuffer(b, 'u1', w * h, 1288).reshape(h, w), pal, dark
def atlas(p):
    b = open(p, 'rb').read(); o = 0; G = []
    def i16():
        nonlocal o; v = int(np.frombuffer(b, '<i2', 1, o)[0]); o += 2; return v
    for _ in range(2):
        n = i16(); F = []
        for _ in range(n): w = i16(); h = i16(); F.append(np.frombuffer(b, 'u1', w * h, o).reshape(h, w)); o += w * h
        G.append(F)
    return G, np.frombuffer(b, 'u1', 128, o).reshape(16, 8)
units = lambda r: np.fromfile(W + '/%s/units.bin' % r, '<i2').reshape(-1, 96, 8)[1:]  # (the first row is the moment before frame 0)
if __name__ == '__main__':
    ground, pal, dark = picture(W + '/flow/ground.bin'); (body, shade), colors = atlas(W + '/flow/atlas.bin'); print('body', len(body), 'shadow', len(shade), 'colors', [tuple(int(x) for x in pal[c[3]]) for c in colors[:8]])
    # composed exactly by the engine's rules vs. drawn by the engine, at frame 500 of each run
    for r in RUNS:
        chk = picture(W + '/%s/check.bin' % r)[0]; g = picture(W + '/%s/ground.bin' % r)[0].copy(); u = units(r)[500]
        for k in sorted(range(96), key=lambda i: u[i][1]):
            for F, (x, y, f), sh in ((shade, u[k][5:8], 1), (body, u[k][2:5], 0)):
                if f < 0: continue
                a = F[f & 0x3fff]; a = a[:, ::-1] if f & 0x4000 else a; d = g[y:y + a.shape[0], x:x + a.shape[1]]; m = a > 0
                if sh: d[m] = dark[d[m]]
                else: d[m] = np.where((a >= 8) & (a < 16), colors[0][np.clip(a.astype(int) - 8, 0, 7)], a)[m]
        bad = chk != g; ys, xs = np.nonzero(bad); print(r, 'frames', len(units(r)), 'pixels that differ', int(bad.sum()), 'of unit pixels', int((chk != picture(W + '/%s/ground.bin' % r)[0]).sum()), (xs.min(), xs.max(), ys.min(), ys.max()) if len(xs) else '')
    Image.fromarray(pal[ground]).save(W + '/ground.jpg', quality=93, subsampling=0)
    lum = pal.astype(float).sum(1); use = np.unique(ground, return_counts=True); print('shadow keeps', round(float((lum[dark[use[0]]] * use[1]).sum() / (lum[use[0]] * use[1]).sum()), 3))
    used = [sorted({int(f) & 0x3fff for r in RUNS for f in np.unique(units(r)[:, :, c]) if f >= 0}) for c in (4, 7)]; cell = 64; cols = 32; M = [{}, {}]; n = len(used[0]) + len(used[1]); H = (n + cols - 1) // cols * cell
    for ci in range(8):
        S = np.zeros((H, cols * cell, 4), 'u1'); k = 0
        for q, F in ((0, body), (1, shade)):
            for f in used[q]:
                a = F[f]; h, w = a.shape; assert w <= cell and h <= cell; X, Y = k % cols * cell, k // cols * cell; M[q][f] = [X, Y, w, h]; k += 1
                S[Y:Y + h, X:X + w, 3] = np.where(a > 0, 255, 0)
                if q == 0: S[Y:Y + h, X:X + w, :3] = pal[np.where((a >= 8) & (a < 16), colors[ci][np.clip(a.astype(int) - 8, 0, 7)], a)]
        Image.fromarray(S).save(W + '/sprites-%d.png' % ci)
    json.dump(M, open(W + '/sprites.json', 'w'))
    for r in RUNS: units(r).tofile(W + '/%s.bin' % r)
