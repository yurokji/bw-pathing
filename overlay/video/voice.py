# voice.py: the script -> one wav per line, timeline.json, subtitles.srt, voice.wav
# A line with own/<id>.wav (your recording) uses that instead of the synthetic voice.
import json, os, subprocess, sys, wave, struct
from script import LINES
H = os.path.dirname(os.path.abspath(__file__)); D = os.path.join(H, '..', 'bench-out', 'video'); D = os.path.abspath(D)
os.makedirs(D + '/wav', exist_ok=True); LEAD = .15; R = 44100
json.dump([dict(id=l[1], say=l[3] or l[2].replace('*', '')) for l in LINES], open(D + '/lines.json', 'w', encoding='utf-8'), ensure_ascii=False)
subprocess.run(['pwsh', '-NoProfile', '-File', H + '/voice.ps1', '-Dir', D], check=True)
def pcm(i):
    own = f'{H}/own/{i}.wav'; p = own if os.path.exists(own) else f'{D}/wav/{i}.wav'
    f = "silenceremove=start_periods=1:start_threshold=-50dB,areverse,silenceremove=start_periods=1:start_threshold=-50dB,areverse"
    return subprocess.run(['ffmpeg', '-v', 'error', '-i', p, '-af', f, '-ar', str(R), '-ac', '1', '-f', 's16le', '-'], stdout=subprocess.PIPE, check=True).stdout
t = 0; T = []; out = bytearray()
for sec, i, sub, say, gap in LINES:
    b = pcm(i); d = len(b) / 2 / R
    T.append(dict(id=i, sec=sec, sub=sub, t0=round(t, 3), say=round(t + LEAD, 3), end=round(t + LEAD + d, 3), t1=round(t + LEAD + d + gap, 3)))
    out += bytes(2 * int(LEAD * R)) + b + bytes(2 * int(gap * R)); t = len(out) / 2 / R
with wave.open(D + '/voice.wav', 'wb') as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(R); w.writeframes(bytes(out))
json.dump(T, open(D + '/timeline.json', 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
ts = lambda x: (lambda m: '%02d:%02d:%02d,%03d' % (m // 3600000, m // 60000 % 60, m // 1000 % 60, m % 1000))(round(x * 1000))
open(D + '/subtitles.srt', 'w', encoding='utf-8').write(''.join(f"{n}\n{ts(l['say'])} --> {ts(l['end'])}\n{l['sub'].replace('*', '')}\n\n" for n, l in enumerate(T, 1)))
print('%d lines, %.1f s' % (len(T), t)); [print('%-7s %6.1f %5.1f' % (l['id'], l['t0'], l['t1'] - l['t0'])) for l in T]
