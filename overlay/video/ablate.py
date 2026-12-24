# ablate.py [run] -> bench-out/video/rules.json: what every rule of Flow is worth, measured by switching it off
# 'run' measures first; it needs bench-out/ablate/fb.exe: flowbench built from a copy of the sources with ablate.patch applied
# (AB_* switches rules off, AB_COIN prints the coin tosses of the original engine, AB_WALK writes the walkable ground).
import csv, glob, json, os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
H = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(H + '/../..'); A = ROOT + '/overlay/bench-out/ablate'
V = dict(base={}, notoll=dict(AB_NOTOLL=1), noavoid=dict(AB_NOAVOID=1), look1=dict(AB_LOOK=1), noyield=dict(AB_NOYIELD=1), noslot=dict(AB_NOSLOT=1), **{'hor%d' % h: dict(AB_HOR=h) for h in (1, 2, 5, 20, 40)})
JOBS = [(k, i, 'eight96', 'allfull', 1) for k in V for i in range(4)] + [(k, i, 'cross,turn4', 'allyfull', 3) for k in ('base', 'noyield') for i in range(4)]
def go(j):
    k, i, scen, tag, seeds = j; maps = sorted(m for m in os.listdir(ROOT + '/bwapi-run/maps') if m.lower().endswith(('.scm', '.scx')) and ',' not in m)[i::4]; f = '%s/%s-%s-%d' % (A, k, tag, i)
    with open(f + '.err', 'w') as z: subprocess.run([A + '/fb.exe', 'bwapi-run', 'bwapi-run/maps', '--maps', ','.join(maps), '--scen', scen, '--seeds', str(seeds), '--modes', '1', '--csv', f + '.csv'], cwd=ROOT, env=dict(os.environ, **{a: str(b) for a, b in V[k].items()}), stdout=subprocess.DEVNULL, stderr=z, check=True)
if sys.argv[1:] == ['run']:
    with ThreadPoolExecutor(5) as p: list(p.map(go, JOBS))
def rows(k, tag): return {(q['map'], q['scenario'], q['seed']): q for f in glob.glob('%s/%s-%s-[0-3].csv' % (A, k, tag)) for q in csv.DictReader(open(f))}
arrived = lambda q: q['arrived'] == q['units']
def late(k):  # mean over the maps of (last arrival without the rule / with it) - 1, in percent; every row arrived
    a, b = rows('base', 'allfull'), rows(k, 'allfull'); assert a.keys() == b.keys() and all(map(arrived, [*a.values(), *b.values()])), k
    r = [float(b[x]['makespan']) / float(a[x]['makespan']) for x in a]; return round(100 * (sum(r) / len(r) - 1), 1)
y, n = rows('base', 'allyfull'), rows('noyield', 'allyfull'); assert y.keys() == n.keys()
F = dict(maps=len(rows('base', 'allfull')), rules=[['벽 옆 통행료', late('notoll')], ['10프레임 앞 충돌 예측', late('noavoid')], ['24칸 앞 겨누기', late('look1')], ['양보', late('noyield')]], slot=late('noslot'),
         hor=[[h, late('hor%d' % h) if h != 10 else 0] for h in (1, 2, 5, 10, 20, 40)], meet=len(y), stuck=[sum(not arrived(q) for q in y.values()), sum(not arrived(q) for q in n.values())])
json.dump(F, open(ROOT + '/overlay/bench-out/video/rules.json', 'w', encoding='utf-8'), ensure_ascii=False); print(F)
