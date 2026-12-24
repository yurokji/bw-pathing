# look.py out.png cols id@sec ...   a contact sheet of single moments ("id@sec?" also prints the dragoons on the screen: number, x, y, stuck)
import sys, base64, io, json
from PIL import Image
from playwright.sync_api import sync_playwright
import render as R
out, cols, q = sys.argv[1], int(sys.argv[2]), sys.argv[3:]; T = {l['id']: l for l in json.load(open(R.D + '/timeline.json', encoding='utf-8'))}; w = 1920 // cols; h = w * 9 // 16
S = Image.new('RGB', (cols * w, (len(q) + cols - 1) // cols * h))
with sync_playwright() as p:
    b, g, n = R.page(p)
    for i, a in enumerate(q):
        k, s = a.rstrip('?').split('@'); l = T[k]; t = l['t0'] + min(float(s), l['t1'] - l['t0'] - .02)
        S.paste(Image.open(io.BytesIO(base64.b64decode(g.evaluate(R.SHOT % .9, t)))).resize((w, h), 1), (i % cols * w, i // cols * h))
        if a.endswith('?'): print(a, g.evaluate('JSON.stringify(seen)'))
    b.close()
S.save(R.D + '/' + out)
