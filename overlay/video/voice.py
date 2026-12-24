# voice.py: the script -> one wav per line, timeline.json, subtitles.srt, voice.wav
# A line with own/<id>.wav (your recording) uses that instead of the synthetic voice.
import json, os, subprocess, sys, wave, numpy as np
from script import LINES, BUBBLES
H = os.path.dirname(os.path.abspath(__file__)); D = os.path.join(H, '..', 'bench-out', 'video'); D = os.path.abspath(D)
os.makedirs(D + '/wav', exist_ok=True); R = 44100
LEAD = {'in4': 1.35}  # seconds before the voice starts (others .15): here the dragoons set off first
SHOUT = {'in3b'}  # shouted syllable by syllable: shorter gaps, and the picture gets the time of each ('hits')
def hits(b):
    e = np.sqrt(np.convolve(np.frombuffer(b, '<i2').astype('f4') ** 2, np.ones(R // 50) / (R // 50), 'same')) > 350; k = np.nonzero(e)[0]
    return [round(.15 + float(a) / R, 2) for a in [k[0], *k[1:][np.diff(k) > R // 10]]]
json.dump([dict(id=l[1], say=l[3] or l[2].replace('*', '')) for l in LINES], open(D + '/lines.json', 'w', encoding='utf-8'), ensure_ascii=False)
subprocess.run(['pwsh', '-NoProfile', '-File', H + '/voice.ps1', '-Dir', D], check=True)
def pcm(i):
    own = f'{H}/own/{i}.wav'; p = own if os.path.exists(own) else f'{D}/wav/{i}.wav'
    f = "silenceremove=start_periods=1:start_threshold=-50dB,areverse,silenceremove=start_periods=1:start_threshold=-50dB,areverse"
    if i in SHOUT: f += ",silenceremove=stop_periods=-1:stop_duration=0.26:stop_threshold=-40dB"
    return subprocess.run(['ffmpeg', '-v', 'error', '-i', p, '-af', f, '-ar', str(R), '-ac', '1', '-f', 's16le', '-'], stdout=subprocess.PIPE, check=True).stdout
PAUSE = .3; KEEP = {'e3', 'in3b'}  # longest silence inside a line; the lines whose pauses stay
def tight(b):
    a = np.frombuffer(b, '<i2'); w = R // 50; e = np.sqrt(np.convolve(a.astype('f4') ** 2, np.ones(w) / w, 'same')) < 330; k = np.nonzero(e)[0]; h = int(PAUSE * R / 2); o = []; at = 0
    for q in (np.split(k, np.nonzero(np.diff(k) > 1)[0] + 1) if len(k) else []):
        if len(q) > 2 * h: o.append(a[at:q[0] + h]); at = q[-1] - h
    return np.concatenate(o + [a[at:]]).tobytes()
t = 0; T = []; out = bytearray()
for sec, i, sub, say, gap in LINES:
    lead = LEAD.get(i, .15); b = pcm(i); d0 = len(b) / 2 / R; b = b if i in KEEP else tight(b); d = len(b) / 2 / R; k = round((lead + d0) / (lead + d), 4)
    T.append(dict(id=i, sec=sec, sub=sub, t0=round(t, 3), say=round(t + lead, 3), end=round(t + lead + d, 3), t1=round(t + lead + d + gap, 3), k=k, bub=[list(q) for q in BUBBLES.get(i, [])], **({'hits': hits(b)} if i in SHOUT else {})))
    out += bytes(2 * int(lead * R)) + b + bytes(2 * int(gap * R)); t = len(out) / 2 / R
# a small pop for every balloon, made here (no recording)
x = np.arange(int(.075 * R)) / R; pop = np.sin(2 * np.pi * (420 * x + 5200 * x * x)) * np.exp(-x * 42) * np.minimum(1, x * 900) * 5200; a = np.frombuffer(bytes(out), '<i2').astype('f4').copy()
for l in T:
    for q in l['bub']: k = int((l['t0'] + q[0] / l['k']) * R); a[k:k + len(pop)] += pop[:max(0, len(a) - k)]
hit = np.sin(2 * np.pi * (150 * x + 900 * (x - x * x * 5))) * np.exp(-x * 34) * 9000
for l in T:
    for q in l.get('hits', []): k = int((l['t0'] + q) * R); a[k:k + len(hit)] += hit
out = np.clip(a, -32767, 32767).astype('<i2').tobytes()
with wave.open(D + '/voice.wav', 'wb') as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(R); w.writeframes(bytes(out))
json.dump(T, open(D + '/timeline.json', 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
ts = lambda x: (lambda m: '%02d:%02d:%02d,%03d' % (m // 3600000, m // 60000 % 60, m // 1000 % 60, m % 1000))(round(x * 1000))
open(D + '/subtitles.srt', 'w', encoding='utf-8').write(''.join(f"{n}\n{ts(l['say'])} --> {ts(l['end'])}\n{l['sub'].replace('*', '')}\n\n" for n, l in enumerate(T, 1)))
print('%d lines, %.1f s' % (len(T), t)); [print('%-7s %6.1f %5.1f' % (l['id'], l['t0'], l['t1'] - l['t0'])) for l in T]
