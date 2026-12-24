# facts.py -> bench-out/video/facts.json: what the recorded runs say about the exit, the gait, the waiting and the coin tosses
# (coin tosses and the walkable ground come from ablate.py, everything else from shot.py's recordings)
import json, os, numpy as np
H = os.path.dirname(os.path.abspath(__file__)); B = os.path.abspath(H + '/../bench-out'); S = B + '/video/shot/%s.bin'; FPS = 23.81; BODY = 32; GATE = 1000
RUN = {n: np.fromfile(S % n, '<i2').reshape(-1, 96, 8).astype(int) for n in ('one', 'stuck', 'flow')}; F = {}
# the exit: the shortest line between the wall left of it and the wall right of it, on the engine's own 8-pixel ground
w = np.fromfile(B + '/ablate/walk.bin', 'u1').reshape(512, 512); Y, X = np.nonzero(w[252:274, 30:60] == 0); Y = (Y + 252) * 8; X = (X + 30) * 8
side = (X - 359) * .8 + (Y - 2095) * .6 > 0; best = None
for ax, ay in zip(X[~side], Y[~side]):
    for bx, by in zip(X[side], Y[side]):
        p = (ax + 8 if bx > ax else ax, ay + 8 if by > ay else ay); q = (bx if bx > ax else bx + 8, by if by > ay else by + 8); d = float(np.hypot(max(bx - ax - 8, 0), max(by - ay - 8, 0)))
        if best is None or d < best[0]: best = (d, [int(v) for v in p], [int(v) for v in q])
F['throat'] = dict(px=round(best[0], 2), dragoons=round(best[0] / BODY, 3), a=best[1], b=best[2])
F['walls'] = [[int(x), int(y)] for y in range(240, 285) for x in range(16, 72) if not w[y, x]]  # 8-pixel tiles nobody can walk on, around the exit
# the gait: how far one frame of the walk carries an unhindered dragoon, by the picture shown
u = RUN['flow']; d = np.hypot(np.diff(u[:, :, 0], axis=0), np.diff(u[:, :, 1], axis=0)); lead = int(np.argmin([np.nonzero(u[:, i, 0] > 820)[0][0] for i in range(96)])); f0 = int(np.nonzero(u[:, lead, 0] > 820)[0][0]); f = np.arange(f0, f0 + 400)
pic = ((u[f + 1, lead, 4] & 0x3fff) - 136) // 17; F['gait'] = [round(float(np.median(d[f, lead][pic == k])), 1) for k in range(8)]; v = float(d[f, lead].mean()); g = np.array(F['gait'])
F['speed'] = dict(px_frame=round(v, 2), px_s=round(v * FPS, 1), single_file=round(v * FPS / BODY, 2)); F['breath'] = [round(float(np.ptp(np.cumsum(np.roll(g, k) - g))), 1) for k in range(8)]
for n, u in RUN.items():
    d = np.hypot(np.diff(u[:, :, 0], axis=0), np.diff(u[:, :, 1], axis=0)); cross = sorted(int(np.nonzero(u[:, i, 0] > GATE)[0][0]) for i in range(96)); way = []; rows = []
    for i in range(96):
        a = int(np.nonzero(d[:, i] > 0)[0][0]); r = np.hypot(u[:, i, 0] - u[-1, i, 0], u[:, i, 1] - u[-1, i, 1]); b = int(np.nonzero(r > 200)[0][-1]); way.append((b - a, int((d[a:b, i] == 0).sum()))); still = d[:, i] == 0
        rows.append((b, ''.join('.' if k * 8 < a else '-' if k * 8 >= b else '#' if still[k * 8:k * 8 + 8].mean() > .5 else 'o' for k in range(len(d) // 8))))
    F[n] = dict(cross=cross, per_s=round(95 / (cross[-1] - cross[0]) * FPS, 2), out_s=round((cross[-1] - cross[0]) / FPS, 1), still=round(100 * sum(b for a, b in way) / sum(a for a, b in way)), still_s=round(np.mean([b for a, b in way]) / FPS, 1), rows=[r for _, r in sorted(rows)])
for n in ('one', 'stuck'):
    C = [[int(x) for x in l.split()[1:]] for l in open(B + '/ablate/%s.err' % n) if l.startswith('coin')]; C = [c for c in C if c[0] <= len(RUN[n])]; k = {}
    for c in C: k[c[1]] = k.get(c[1], 0) + 1
    F[n].update(coins=[[c[0], c[2], c[3], c[4]] for c in C], coin_max=max(k.values()), coin_units=len(k), heads=sum(c[2] for c in C))
json.dump(F, open(B + '/video/facts.json', 'w')); print({k: v for k, v in F.items() if k not in RUN}); [print(n, {k: v for k, v in F[n].items() if k not in ('cross', 'rows', 'coins')}, len(F[n].get('coins', []))) for n in RUN]
