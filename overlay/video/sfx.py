# sfx.py: the dragoons' answers (after voice.py) -> bench-out/video/mix.wav, which render.py puts under the picture
# Needs the game's own recordings in bench-out/video/dragoon-sfx/dragoon (pdr*.wav); they stay out of the repository.
# The times come from the picture itself: every frame of the scenes below is drawn and asked what it shows, so a sound starts
# with the very frame on which the number of new orders goes up, the first dragoon moves, or the count reaches 25.
import json, os, random, subprocess, sys, numpy as np
from concurrent.futures import ProcessPoolExecutor
import render as V
R = 48000; S = V.D + '/dragoon-sfx/dragoon/pdr%s.wav'; FPS = V.FPS
SCENES = ['in2', 'in4', 'c1', 'c5', 'r1']; FIRST = dict(in2=4, c5=5)  # only the first few new orders of a scene are answered, each more quietly; nothing sounds at the end
def load(p, f): return np.frombuffer(subprocess.run(['ffmpeg', '-v', 'error', '-i', p, '-af', f, '-ar', str(R), '-ac', '1', '-f', 'f32le', '-'], stdout=subprocess.PIPE, check=True).stdout, '<f4').copy()
def rms(a): e = np.abs(a); a = a[e > .02 * e.max()]; return float(np.sqrt((a * a).mean()))
db = lambda x: 10 ** (x / 20)
def clip(n, a=0, b=9):  # from its first audible sample, at one loudness for all
    x = load(S % n, 'highpass=f=130')[int(a * R):int(b * R)]; k = np.nonzero(np.abs(x) > .04)[0][0]; x = x[k:]; return x / rms(x)
def seen(i):
    from playwright.sync_api import sync_playwright
    l = next(q for q in json.load(open(V.D + '/timeline.json', encoding='utf-8')) if q['id'] == i); out = []
    with sync_playwright() as p:
        b, g, n = V.page(p)
        for f in range(int(np.ceil(l['t0'] * FPS)), int(l['t1'] * FPS)): out.append((f / FPS, dict(g.evaluate('(t)=>{render(t);return shownOf()}', f / FPS))))
        b.close()
    return i, out
def events():
    u = np.fromfile(V.D + '/shot/flow.bin', '<i2').reshape(-1, 96, 8); move = int(np.nonzero((u[1:, :, :2] != u[:-1, :, :2]).any(axis=(1, 2)))[0][0]) + 1; E = []
    with ProcessPoolExecutor(5) as ex: W = dict(ex.map(seen, SCENES))
    for i, w in W.items():
        for (_, a), (t, b) in zip(w, w[1:]):
            if b.get('again', 0) > a.get('again', 0): E.append((t, i, 'again'))
            if i in ('in4', 'r1') and a['flow'] < move <= b['flow']: E.append((t, i, 'go'))
            if a.get('count', 0) < 25 <= b.get('count', 0): E.append((t, i, 'stop'))
    return sorted(E)
def mix(E):
    v = load(V.D + '/voice.wav', 'highpass=f=70,loudnorm=I=-15:TP=-1.5:LRA=9'); a = v.copy() * 0; loud = rms(v); rnd = random.Random(7); YES = ['yes%02d' % k for k in range(7)]; C = {n: clip(n) for n in YES + ['pss00', 'pss01']}; C['alarm'] = clip('pss02', 0, .42); last = None
    # where the narrator speaks (a little before and after too), and how far the answers step back there
    w = R // 20; e = np.sqrt(np.convolve(v * v, np.ones(w) / w, 'same')) > loud * db(-22); k = np.nonzero(e)[0]; on = np.zeros(len(v), 'f4')
    for s in np.split(k, np.nonzero(np.diff(k) > R * .28)[0] + 1): on[max(0, s[0] - R // 12):s[-1] + R // 12] = 1
    on = np.convolve(on, np.hanning(R // 8) / np.hanning(R // 8).sum(), 'same')
    A = [t for t, _, q in E if q == 'again']; log = []; nth = {}
    for t, i, q in E:
        if q == 'again':
            nth[i] = nth.get(i, 0) + 1
            if nth[i] > FIRST.get(i, 0): continue
        if q == 'again':  # a new order cuts the answer to the one before, as when the button is hammered
            n = rnd.choice([x for x in YES + (['pss00', 'pss01'] if i == 'c5' else []) if x != last]); last = n; nx = min((b for b in A if b > t + 1e-6), default=9e9); x = C[n][:int((1.1 if nth[i] == FIRST[i] else min(1.1, nx - t + .03)) * R)].copy(); g = -11 - 1.5 * nth[i]
        else: n = dict(go='yes04' if i == 'in4' else 'yes00', stop='alarm')[q]; x = C[n].copy(); g = -10 if q == 'go' else -15
        m = min(len(x), int(.03 * R)); x[-m:] *= np.linspace(1, 0, m); k = int(round(t * R)); x = x[:len(a) - k]; a[k:k + len(x)] += x * loud * db(g); log.append((round(t, 3), i, q, n))
    a *= db(-6) ** on; o = np.clip(v + a, -1, 1).astype('<f4')
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'f32le', '-ar', str(R), '-ac', '1', '-i', '-', '-af', 'alimiter=limit=0.84:attack=3:release=60:level=false', '-c:a', 'pcm_s16le', V.D + '/mix.wav'], input=o.tobytes(), check=True)
    (a / 1).astype('<f4').tofile(V.D + '/sfx.f32'); json.dump(log, open(V.D + '/sfx.json', 'w')); return log, v, a, on
if __name__ == '__main__':
    P = V.D + '/sfx-times.json'
    if sys.argv[1:] != ['mix']: json.dump(events(), open(P, 'w'))
    log, v, a, on = mix([tuple(q) for q in json.load(open(P))]); q = lambda x: 20 * np.log10(rms(x) + 1e-9)
    n = {}; [n.__setitem__((i, k), n.get((i, k), 0) + 1) for _, i, k, _ in log]; print(n); h = np.abs(a) > 1e-4
    print('voice %.1f dB, answers under the voice %.1f dB, in the pauses %.1f dB' % (q(v), q(a[h & (on > .9)]), q(a[h & (on < .1)]))); print([x for x in log if x[2] != 'again'])
