# shorts.py stills [seconds ..] | shorts.py video   -> bench-out/video/shorts.mp4 (1080x1920, 60 frames a second)
# Needs the recordings in bench-out/explain (or, on a computer without them, the JSON files of the explaining page).
# The first part is the game itself and needs its own pictures (shot.py, bench-out/video/shot); without them it is left out.
import base64, functools, json, os, subprocess, sys, threading, time, numpy as np
from concurrent.futures import ProcessPoolExecutor
import render as V
FPS = 60; JOBS = min(6, os.cpu_count() or 4); D = V.D; R = 48000; SIZE = {'width': 1080, 'height': 1920}
def page(p):
    sv = V.Server(('127.0.0.1', 0), functools.partial(V.S, directory=V.O)); threading.Thread(target=sv.serve_forever, daemon=True).start()
    proxy = os.environ.get('HTTPS_PROXY'); o = dict(proxy=dict(server=proxy, bypass='127.0.0.1')) if proxy else {}
    try: b = p.chromium.launch(channel='msedge', **o)
    except Exception: b = p.chromium.launch(**({'executable_path': '/opt/pw-browsers/chromium'} if os.path.exists('/opt/pw-browsers/chromium') else {}), **o)
    g = b.new_page(viewport=SIZE); g.on('pageerror', lambda e: print('PAGE ERROR', e, flush=True))
    g.goto('http://127.0.0.1:%d/video/shorts.html' % sv.server_port); return b, g, g.evaluate('ready')
def stills(at):
    from playwright.sync_api import sync_playwright
    os.makedirs(D + '/stills', exist_ok=True)
    with sync_playwright() as p:
        b, g, n = page(p); print(n, json.dumps(g.evaluate('facts()'), ensure_ascii=False))
        for t in at or np.linspace(.2, n['end'] - .3, 16): open(D + '/stills/shorts-%05.1f.jpg' % float(t), 'wb').write(base64.b64decode(g.evaluate(V.SHOT % .9, float(t))))
        b.close()
def codec():  # the graphics card's encoder if there is one
    t = ['ffmpeg', '-v', 'error', '-f', 'lavfi', '-i', 'color=s=256x256:d=.1', '-c:v', 'h264_nvenc', '-f', 'null', '-']
    return ['-c:v', 'h264_nvenc', '-preset', 'p6', '-rc', 'vbr', '-cq', '18', '-b:v', '0'] if subprocess.run(t, stderr=subprocess.DEVNULL).returncode == 0 else ['-c:v', 'libx264', '-preset', 'medium', '-crf', '17']
def part(a):
    from playwright.sync_api import sync_playwright
    j, f0, f1, c = a; out = D + '/short%02d.mp4' % j
    e = subprocess.Popen(['ffmpeg', '-v', 'error', '-y', '-f', 'image2pipe', '-c:v', 'mjpeg', '-r', str(FPS), '-i', '-', '-vf', 'scale=in_range=full:out_range=tv:out_color_matrix=bt709,format=yuv420p,setparams=range=tv:colorspace=bt709:color_primaries=bt709:color_trc=bt709', *c, '-g', '120', '-color_range', 'tv', '-colorspace', 'bt709', '-color_primaries', 'bt709', '-color_trc', 'bt709', out], stdin=subprocess.PIPE)
    with sync_playwright() as p:
        b, g, n = page(p)
        for f in range(f0, f1): e.stdin.write(base64.b64decode(g.evaluate(V.SHOT % .95, f / FPS)))
        b.close()
    e.stdin.close(); assert e.wait() == 0; return out
# ---- the sound: made here, no recording. Every arrival is a note, so the three ways of finding a path can be heard filling up
def sound(C):
    n = int((C['end'] + .05) * R); mix = np.zeros((n, 2)); rnd = np.random.default_rng(36)
    def put(t, x, gain=1., pan=0.):
        k = int(t * R)
        if k >= n: return
        x = x[:n - k] * gain; mix[k:k + len(x), 0] += x * np.sqrt((1 - pan) / 2); mix[k:k + len(x), 1] += x * np.sqrt((1 + pan) / 2)
    T = lambda d: np.arange(int(d * R)) / R; hz = lambda m: 440 * 2 ** ((m - 69) / 12)
    def pluck(m, d=.42, h=.35): x = T(d); f = hz(m); return (np.sin(2 * np.pi * f * x) + h * np.sin(2 * np.pi * 4 * f * x) * np.exp(-x * 26)) * np.exp(-x * 10) * np.minimum(1, x * 700)
    def slide(a, b, d): x = T(d); f = a * (b / a) ** (x / d); return np.sin(2 * np.pi * np.cumsum(f) / R) * np.sin(np.pi * np.minimum(1, x / d)) ** .6
    def babble(m): x = T(.07); f = hz(m) * (1 + .05 * np.sin(2 * np.pi * 14 * x)); return np.tanh(3 * np.sin(2 * np.pi * f * x)) * (.6 + .4 * np.sin(2 * np.pi * 3 * f * x)) * np.sin(np.pi * x / .07) ** .5
    kick = lambda: np.sin(2 * np.pi * (46 * T(.22) + 5.2 * (1 - np.exp(-T(.22) * 34)))) * np.exp(-T(.22) * 15)
    hat = lambda: np.diff(rnd.standard_normal(int(.05 * R) + 1)) * np.exp(-T(.05) * 95)
    bass = lambda m, d: (lambda x, f: (np.sin(2 * np.pi * f * x) + .3 * np.sin(4 * np.pi * f * x)) * np.minimum(1, x * 200) * np.minimum(1, (d - x) * 60))(T(d), hz(m))
    # the beat: 120 to the minute under everything, a tiptoe line while one dragoon looks for its way
    beat = .5; roots = [45, 45, 41, 43]; t = 0.; i = 0
    while t < C['C']:
        A = C['A'][0] <= t < C['A'][1]; bar = i // 8 % 4; r = roots[bar]
        if i % 2 == 0: put(t, kick(), .30 if A else .42)
        if i % 2 or not A: put(t, hat(), .035)
        if A:
            if i % 8 in (0, 3, 4, 6): put(t, pluck([57, 60, 64, 63, 62, 60, 59, 56][(i * 5 + bar) % 8], .22, .2), .15, .2)
        elif i % 4 in (0, 3): put(t, bass(r - 12 + (12 if i % 8 == 7 else 0), .22), .20)
        t += beat / 2; i += 1
    PEN = [0, 2, 4, 7, 9]; note = lambda k, base: base + 12 * (k // 5) + PEN[k % 5]; PAN = dict(one=-.55, stuck=0., flow=.55); BASE = dict(one=57, stuck=60, flow=64); last = {}
    for t, kind, lane, k in C['cues']:
        if kind == 'turn': put(t, slide(560, 300, .16), .26, -.2); put(t + .15, slide(300, 430, .12), .2, -.2)
        elif kind == 'go': [put(t + .07 * j, pluck(m), .26) for j, m in enumerate((64, 69, 76))]
        elif kind == 'home': [put(t + .09 * j, pluck(m, .7), .32, .3) for j, m in enumerate((69, 73, 76, 81))]
        elif kind == 'arrive':
            if t - last.get(lane, -1) < .035: continue
            last[lane] = t; put(t, pluck(note(k * 14 // 96, BASE[lane]), .36), .17, PAN[lane])
        elif kind == 'again': put(t, pluck(45, .09, .8), .07)
        elif kind == 'click': [put(t + d, np.diff(rnd.standard_normal(int(.012 * R) + 1)) * np.exp(-T(.012) * 420), v) for d, v in ((0, .16), (.035, .10))]
        elif kind == 'say': [put(t + .075 * j, babble(m), .16, PAN[lane] * .6) for j, m in enumerate(rnd.permutation([64, 69, 72, 76])[:3] + (5 if lane == 'flow' else -3))]
        elif kind == 'slap': put(t, slide(180, 760, .11), .2); put(t + .1, pluck(81, .16), .13); put(t + .1, hat(), .10)
        elif kind == 'snore': put(t, slide(95, 62, .5) * (1 + .7 * np.sign(np.sin(2 * np.pi * 27 * T(.5)))), .13, .3); put(t + .58, slide(700, 980, .3), .03, .3)
        elif kind == 'all': [put(t + .08 * j, pluck(m, .9), .34, PAN[lane] * .5) for j, m in enumerate(dict(flow=(72, 76, 79, 84), stuck=(69, 72, 76), one=(64, 60, 57))[lane])]
        elif kind == 'result': [put(t + .22 * j, pluck(m, .8), .3) for j, m in enumerate((57, 60, 64))]; [put(t + 1.25, pluck(m, 1.6), .2) for m in (57, 64, 69, 73)]
    # the dragoons' own answers, on the computer that has them (see sfx.py)
    import sfx
    if os.path.exists(sfx.S % 'yes00'):
        go = [c[0] for c in C['cues'] if c[1] == 'go' and c[2] == 'all']; again = [c[0] for c in C['cues'] if c[1] == 'again'][:3]
        for q, t in list(zip(('yes04', 'yes00'), go)) + [('yes%02d' % (j + 1), t) for j, t in enumerate(again)]: put(t, sfx.clip(q)[:int(1.1 * R)], .06)
    fade = int(.5 * R); mix[-fade:] *= np.linspace(1, 0, fade)[:, None]; mix = np.tanh(mix * 1.15)
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'f32le', '-ar', str(R), '-ac', '2', '-i', '-', '-af', 'loudnorm=I=-15:TP=-1.5:LRA=11', '-ar', str(R), '-c:a', 'pcm_s16le', D + '/shorts.wav'], input=mix.astype('<f4').tobytes(), check=True)
def video():
    from playwright.sync_api import sync_playwright
    t = time.time(); c = codec()
    with sync_playwright() as p: b, g, n = page(p); C = g.evaluate('cues()'); b.close()
    print('game pictures' if n['game'] else 'NO GAME PICTURES in bench-out/video/shot: the first part is missing (run shot.py)', '%.1f s' % n['end'], c[1], flush=True)
    sound(C); m = JOBS * 3; e = int(n['end'] * FPS); cut = [e * i // m for i in range(m + 1)]
    with ProcessPoolExecutor(JOBS) as ex: P = list(ex.map(part, [(i, cut[i], cut[i + 1], c) for i in range(m)]))
    open(D + '/shorts.txt', 'w').write(''.join("file '%s'\n" % os.path.basename(q) for q in P))
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'concat', '-safe', '0', '-i', D + '/shorts.txt', '-i', D + '/shorts.wav', '-map', '0:v', '-map', '1:a', '-c:v', 'copy', '-c:a', 'aac', '-b:a', '192k', '-shortest', '-movflags', '+faststart', D + '/shorts.mp4'], check=True)
    for q in P + [D + '/shorts.txt']: os.remove(q)
    print('%d frames in %.0f s' % (e, time.time() - t))
if __name__ == '__main__': stills(sys.argv[2:]) if sys.argv[1] == 'stills' else video()
