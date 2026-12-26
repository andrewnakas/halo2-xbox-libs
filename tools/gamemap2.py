"""Second half of gamemap.py: compares the linked game with retail and writes config/game_names.csv (name,address,votes)."""
import collections, json, os, re, struct, sys, bisect
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import image as xbe, ltcg, listing
from referee import base_name
TREE, OUT = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
img = ltcg.Image(os.path.join(OUT, 'map.exe'), os.path.join(OUT, 'map.map'))
stubs = set(sum(json.load(open(os.path.join(OUT, 'stubs.json'))), []))
rep = json.load(open(os.path.join(TREE, 'build', 'report.json')))
byname = collections.defaultdict(list)
for n, a in img.sym.items():
    b = base_name(n) or n
    byname[b].append(a)
    m = re.match(r'\?\?([01])(\w+)@@', n)
    if m:
        byname[('~' if m[1] == '1' else '') + m[2]].append(a)
R = ltcg.LtcgReferee(img, '', stubs)
votes = collections.defaultdict(collections.Counter)
used = near = 0
for k, r in rep.items():
    va, n = int(k, 16), r['size']
    if va not in xbe.RAW or r['status'] != 'matched' or not r['name']:
        continue
    theirs = xbe.rd(va, n)
    for a in byname.get(r['name'].split('::')[-1], []):
        ours = img.rd(a, n)
        if len(ours) < n:
            continue
        rel = R.relocs(a, n, va)
        mask = {q for o, *_ in rel for q in range(o, o + 4)}
        bad = sum(1 for q in range(n) if q not in mask and ours[q] != theirs[q])
        if bad > n * 0.02:
            continue
        used += 1
        for o, kind, x, t in rel:
            if a <= x < a + n:
                continue
            s, d = R.where(x)
            if s in stubs and abs(d) < 0x8000:
                votes[s][(t - d) & 0xffffffff] += 1
        break
print('functions compared', used, 'names found', len(votes), 'of', len(stubs))
with open(os.path.join(xbe.ROOT, 'config', 'game_names.csv'), 'w') as f:
    f.write('# names that the game\'s sources use for library functions and data, with the retail address each stands for (tools/gamemap2.py)\n')
    for s in sorted(votes, key=lambda s: votes[s].most_common(1)[0][0]):
        v, c = votes[s].most_common(1)[0]
        f.write(f'{s},{v:06x},{c}/{sum(votes[s].values())}\n')
print('missing', sorted(stubs - set(votes))[:40])
