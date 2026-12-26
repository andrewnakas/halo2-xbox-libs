"""Unwind blocks and other compiler-made parts of the game's Havok functions: compile upstream's /GL- sources and
follow each matched function's exception data to its unwind blocks. usage: havok_eh.py UPSTREAM_TREE [FILE...]"""
import json, os, re, sys, collections
from concurrent.futures import ThreadPoolExecutor
TREE = os.path.abspath(sys.argv[1])
os.environ['H2M_ROOT'] = TREE
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import image as xbe, coff, cc
from referee import Referee
sys.path.insert(0, os.path.join(os.path.dirname(xbe.ROOT), 'localtools'))
os.environ.setdefault('XDK_DIR', os.path.join(cc.W, 'h2m_out/lab/s11/standin_live'))
os.environ['WINEPREFIX'] = cc.ENV['WINEPREFIX']; os.environ['WINEDEBUG'] = '-all'
import objcmp
build = objcmp.build
config = json.load(open(os.path.join(TREE, 'config', 'files.json')))
files = []
for f in sorted(os.listdir(os.path.join(TREE, 'src'))):
    if f.endswith('.cpp'):
        t = open(os.path.join(TREE, 'src', f), encoding='utf-8', errors='replace').read()
        if '/GL-' in build.file_flags(t, f, config):
            files.append((f, t))
ONLY = {os.path.basename(a) for a in sys.argv[2:]}
if ONLY:
    files = [x for x in files if x[0] in ONLY]
print(len(files), 'files')
rows = [v for v in xbe.ORDER if xbe.ROWS[v]['status'] == 'matched' and xbe.ROWS[v]['owner'] == 'third:havok']
bysize = collections.defaultdict(list)
for v in rows:
    bysize[xbe.ROWS[v]['n']].append(v)
credit = {}


def one(ft):
    f, t = ft
    obj = os.path.join(xbe.ROOT, 'build', 'hv_' + f + '.obj')
    import shutil, tempfile
    d = tempfile.mkdtemp(dir=os.path.join(xbe.ROOT, 'build'))
    p = os.path.join(TREE, 'src', f)
    flags = build.file_flags(t, f, config)
    w = os.path.join(d, 'w.cpp')
    lines = ['#include "' + cc.win(p) + '"', '#pragma auto_inline(off)', '#pragma inline_depth(0)']
    # destructors that the compiler writes only where something calls them
    cs = sorted(set(re.findall(r'@retail\s+0x[0-9a-fA-F]+\s+destructor\s+(\w+)', t)))
    plain = list(lines)
    if cs:  # a copy brings the vtable, and with it the destructor
        lines[1:1] = ['#include <new>'] + [f'void xl_use_{k}(void *p, {c} const *q) {{ ::new (p) {c}(*q); }}' for k, c in enumerate(cs)]
    open(w, 'w').write('\n'.join(lines) + '\n')
    try:
        fl = [x for x in flags if x not in ('/GL', '/GL-')]
        if not any(x in ('/Gr', '/Gz', '/Gd') for x in fl):
            fl.insert(0, '/Gr')
        msg = cc.compile_file(w, obj, ['/I' + cc.win(os.path.join(TREE, 'include')), '/I' + cc.win(os.path.join(TREE, 'src')), '/I' + cc.win(os.path.join(os.environ['XDK_DIR'], 'include'))],
                              '// @flags ' + ' '.join(fl))
        if not os.path.exists(obj) and cs:
            open(w, 'w').write('\n'.join(plain) + '\n')
            msg = cc.compile_file(w, obj, ['/I' + cc.win(os.path.join(TREE, 'include')), '/I' + cc.win(os.path.join(TREE, 'src')), '/I' + cc.win(os.path.join(os.environ['XDK_DIR'], 'include'))],
                                  '// @flags ' + ' '.join(fl))
        if not os.path.exists(obj):
            return f, None, msg[:300]
        data = open(obj, 'rb').read()
    finally:
        shutil.rmtree(d)
        if os.path.exists(obj):
            os.remove(obj)
    o = coff.Obj(data)
    out = []
    marks = {int(x, 16) for x in re.findall(r'@retail\s+0x([0-9a-fA-F]+)', t)}
    fs = [(y, s) for y, s in o.functions() if s['name'] == '.text']
    for v in sorted(marks):
        if v not in xbe.ROWS:
            continue
        best = None
        for y, s in fs:
            if not xbe.ROWS[v]['n'] <= s['size'] < xbe.ROWS[v]['n'] + 1200:
                continue
            R = Referee(o, '', lenient=True)
            R.local = {}
            r = R.function(y, s, v)
            if r is None:
                best = (v, set(R.credit))
                break
            if r[0] == 'targets' and best is None:
                best = (v, None, r[1])
        if best:
            out.append(best)
    return f, out, ''


ok = bad = 0
fails = []
with ThreadPoolExecutor(5) as ex:
    for f, out, msg in ex.map(one, files):
        if out is None:
            print(f, 'FAILED', msg)
            continue
        for b in out:
            if b[1] is None:
                bad += 1
                fails.append((f, hex(b[0]), b[2][:400]))
                continue
            ok += 1
            for lo, hi in b[1]:
                for v in xbe.ORDER:
                    if lo <= v and v + xbe.ROWS[v]['n'] <= hi and xbe.ROWS[v]['status'] != 'matched':
                        credit[v] = f
print('functions verified', ok, 'with target trouble', bad, 'credited rows', len(credit), collections.Counter(xbe.ROWS[v]['owner'] for v in credit))
for x in fails:
    print(x[0], x[1], x[2][:300])
if ONLY:
    print('credited:', ' '.join(f'{v:x}' for v in sorted(credit)))
import csv as _csv
ST = os.path.join(xbe.ROOT, 'config', 'status.csv')
rows = {r[0]: r for r in _csv.reader(open(ST))}
for v, f in credit.items():
    k = f'{v:08x}'
    if k not in rows or rows[k][1] != 'matched':
        rows[k] = [k, 'matched', '0', 'upstream:' + f]
with open(ST, 'w') as g:
    for k in sorted(rows):
        g.write(','.join(rows[k]) + '\n')
if not ONLY:
  json.dump({f'{v:x}': f for v, f in credit.items()}, open(os.path.join(xbe.ROOT, 'build', 'havok_credit.json'), 'w'))
