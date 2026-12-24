# The score of every direction one dragoon looked at, worked out again from what the engine had in front of it
# (FLOW_DBG_NB=1 prints that) and compared with what the engine chose. Writes score.json for scenes.js.
import sys, re, json, math, os
H = os.path.dirname(os.path.abspath(__file__)); D = H + '/../bench-out'
C = [1, .923879504, .923879504, .707106769, .707106769, .382683426, .382683426, 0, 0, -.382683396, -.382683396, -.707106769, -.707106769]
S = [0, .382683456, -.382683456, .707106769, -.707106769, .923879504, -.923879504, 1, -1, .923879564, -.923879564, .707106769, -.707106769]
def touch(m, n, vx, vy, hz=10.):
    ox, oy = n['x'] - m['x'], n['y'] - m['y']; a, b = m['box'], n['box']; t0, t1 = 0., hz
    for o, lo, hi, rv in ((ox, -(a[0] + b[2]), a[2] + b[0], vx - n['v'][0]), (oy, -(a[1] + b[3]), a[3] + b[1], vy - n['v'][1])):
        if abs(rv) < 1e-4:
            if not lo < o < hi: return hz + 1
            continue
        p, q = sorted(((o - hi) / rv, (o - lo) / rv)); t0, t1 = max(t0, p), min(t1, q)
        if not t0 < t1: return hz + 1
    return hz + 1 if t0 <= 0 and t1 < 1 else t0
def fan(m, N):
    out = []
    for i in range(13 if m['esc'] else 9):
        dx, dy = m['pref'][0] * C[i] - m['pref'][1] * S[i], m['pref'][0] * S[i] + m['pref'][1] * C[i]; pen = 0.
        for n in N:
            t = touch(m, n, dx * m['speed'], dy * m['speed'])
            if i == 0 and t > m['reach']: t = 11.
            if t <= 10: pen = max(pen, (1 - t / 10) ** 2 * 2 * n['weight'])
        side = (S[i] > 0) - (S[i] < 0); turn = .15 * (1 - dx * m['head'][0] - dy * m['head'][1]); keep = .08 if side and side == m['side'] else 0
        out.append((dx, dy, C[i], pen, turn, C[i] - pen - turn + keep, i))
        if i == 0 and pen == 0: return [out[0][:5] + (1., 0)]
    return out
def val(s): v = [float(x) for x in s.split(',')]; return v if len(v) > 1 else v[0]
R, m, N, bad, tot, dodge = {}, None, [], 0, 0, 0
for l in open(sys.argv[1]):
    kv = {k: val(v) for k, v in re.findall(r'(\w+)=(-?[\d.][^\s(]*)', l)}
    if l.startswith('me '): m, N = kv, []
    elif l.startswith('  in '): N.append(kv)
    elif l.startswith('u=') and m and kv.get('f') == m['f'] and 'sc' in kv:
        f = fan(m, N) if not m['off'] else None
        if f:  # directions blocked by terrain are not in the list the engine scored: the best of ours has to be its choice or a blocked one
            tot += 1; wait = -.9 if m['esc'] else -.4; ok = kv['w'] == 1 or any(abs(q[0] - kv['ch'][0]) < .006 and abs(q[1] - kv['ch'][1]) < .006 and abs(q[5] - kv['sc']) < .006 for q in f); bad += not ok; dodge += len(f) > 1
            pick = next((q[6] for q in f if kv['w'] == 0 and abs(q[0] - kv['ch'][0]) < .006 and abs(q[1] - kv['ch'][1]) < .006), -1)
            top = kv['sc']; R[int(m['f'])] = dict(p=[m['x'], m['y']], aim=kv['aim'], pick=pick, wait=wait, nb=len(N), fan=[[round(x, 3) for x in q[:6]] + [int(q[5] > top + .006)] for q in f])
        m = None
print('frames %d, with a dodge to weigh %d, engine choice not reproduced: %d' % (tot, dodge, bad))
json.dump(R, open(D + '/video/score.json', 'w'))
