# render.py stills [id..] | render.py video [part..]   (after voice.py; with part numbers only those are drawn again)
import base64, functools, http.server, json, os, subprocess, sys, threading, time
from concurrent.futures import ProcessPoolExecutor
H = os.path.dirname(os.path.abspath(__file__)); O = os.path.dirname(H); D = O + '/bench-out/video'; FPS = 30; JOBS = 5
class Server(http.server.ThreadingHTTPServer): request_queue_size = 64  # (with 5, the page's files asked for at once were refused now and then)
class S(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *a): pass
def page(p):
    sv = Server(('127.0.0.1', 0), functools.partial(S, directory=O)); threading.Thread(target=sv.serve_forever, daemon=True).start()
    b = p.chromium.launch(channel='msedge'); g = b.new_page(viewport={'width': 1920, 'height': 1080}); g.on('pageerror', lambda e: print('PAGE ERROR', e, flush=True))
    g.goto('http://127.0.0.1:%d/video/video.html' % sv.server_port); return b, g, g.evaluate('ready')
SHOT = '(t)=>{render(t);return document.getElementById("v").toDataURL("image/jpeg",%s).slice(23)}'
def stills(ids):
    from playwright.sync_api import sync_playwright
    T = json.load(open(D + '/timeline.json', encoding='utf-8')); os.makedirs(D + '/stills', exist_ok=True)
    with sync_playwright() as p:
        b, g, n = page(p)
        for l in T:
            if ids and l['id'] not in ids: continue
            for k, at in (('', .72),):
                open(D + '/stills/%s%s.jpg' % (l['id'], k), 'wb').write(base64.b64decode(g.evaluate(SHOT % .85, l['t0'] + (l['t1'] - l['t0']) * at)))
        g.evaluate('thumb()'); open(D + '/thumbnail.jpg', 'wb').write(base64.b64decode(g.evaluate('document.getElementById("v").toDataURL("image/jpeg",.92).slice(23)')))
        b.close()
def part(a):
    from playwright.sync_api import sync_playwright
    j, f0, f1 = a; out = D + '/part%02d.mp4' % j
    e = subprocess.Popen(['ffmpeg', '-v', 'error', '-y', '-f', 'image2pipe', '-c:v', 'mjpeg', '-r', str(FPS), '-i', '-', '-vf', 'scale=in_range=full:out_range=tv:out_color_matrix=bt709,format=yuv420p,setparams=range=tv:colorspace=bt709:color_primaries=bt709:color_trc=bt709', '-c:v', 'h264_nvenc', '-preset', 'p6', '-rc', 'vbr', '-cq', '19', '-b:v', '0', '-g', '60', '-color_range', 'tv', '-colorspace', 'bt709', '-color_primaries', 'bt709', '-color_trc', 'bt709', out], stdin=subprocess.PIPE)
    with sync_playwright() as p:
        b, g, n = page(p)
        for f in range(f0, f1): e.stdin.write(base64.b64decode(g.evaluate(SHOT % .94, f / FPS)))
        b.close()
    e.stdin.close(); assert e.wait() == 0; return out
if __name__ == '__main__':
    if sys.argv[1] == 'stills': stills(sys.argv[2:])
    else:
        t = time.time(); end = json.load(open(D + '/timeline.json', encoding='utf-8'))[-1]['t1']; n = int(end * FPS); m = 15; cut = [n * i // m for i in range(m + 1)]
        with ProcessPoolExecutor(JOBS) as ex: list(ex.map(part, [(i, cut[i], cut[i + 1]) for i in range(m) if len(sys.argv) < 3 or str(i) in sys.argv[2:]]))
        P = [D + '/part%02d.mp4' % i for i in range(m)]
        open(D + '/parts.txt', 'w').write(''.join("file '%s'\n" % os.path.basename(q) for q in P))
        subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'concat', '-safe', '0', '-i', D + '/parts.txt', '-i', D + '/voice.wav', '-map', '0:v', '-map', '1:a', '-c:v', 'copy', '-af', 'highpass=f=70,loudnorm=I=-15:TP=-1.5:LRA=9,aresample=48000', '-c:a', 'aac', '-b:a', '192k', '-shortest', '-movflags', '+faststart', D + '/dragoon.mp4'], check=True)
        for q in P: os.remove(q)
        print('%d frames in %.0f s' % (n, time.time() - t))
