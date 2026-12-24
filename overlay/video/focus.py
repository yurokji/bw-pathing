# focus.py [id ...]: is what a scene is about (its dragoon, who speaks, the aim point, the crowd) well inside the picture the whole time, and does the picture ever stand still for long
import sys, json, collections
from playwright.sync_api import sync_playwright
import render as R
T = json.load(open(R.D + '/timeline.json', encoding='utf-8')); bad = 0; still = (0, '', 0)
SMALL = '()=>{const c=window.small||=Object.assign(document.createElement("canvas"),{width:192,height:108}),x=c.getContext("2d",{willReadFrequently:true});x.imageSmoothingQuality="high";x.drawImage(document.getElementById("v"),0,0,192,108);const d=x.getImageData(0,0,192,88).data,o=[];for(let i=1;i<d.length;i+=4)o.push(d[i]);return o}'  # (without the subtitles and the bar)
with sync_playwright() as p:
    b, g, n = R.page(p)
    for l in T:
        if sys.argv[1:] and l['id'] not in sys.argv[1:]: continue
        P = collections.defaultdict(list); t = l['t0'] + .05; end = l['t1'] - .05; old = None; run = 0
        while t < end:
            r = g.evaluate('(t)=>{render(t);return focusOf()}', t)
            for q in r['f']: P[q[0], q[3], r['sided'], r['kind']].append((round(t - l['t0'], 1), *q[1:]))
            new = g.evaluate(SMALL); run = run + .4 if old and max(abs(x - y) for x, y in zip(old, new)) < 4 else 0; old = new
            if run > 2.2: still = max(still, (round(run, 1), l['id'], round(t - l['t0'], 1)))
            t += .4
        if still[0]: print('%-7s STILL for %.1f s until %.1f' % (l['id'], still[0], still[2])); still = (0, '', 0)
        for (k, _, sided, kind), v in P.items():
            x0, y0, w, h = v[0][3:]
            if kind == 'two': a = (x0 + .1 * w, y0 + .08 * h, x0 + .9 * w, y0 + .86 * h)
            else: a = (180, 130, 1230 if sided else 1740, 860)
            out = [q for q in v if not (a[0] <= q[1] <= a[2] and a[1] <= q[2] <= a[3])]; bad += len(out) > 0
            print('%-7s %-24s x %4d..%4d y %4d..%4d %s' % (l['id'], k, min(q[1] for q in v), max(q[1] for q in v), min(q[2] for q in v), max(q[2] for q in v), 'OUT %s' % [q[:3] for q in (out[0], out[-1])] if out else 'ok'))
    b.close()
print('outside:', bad)
