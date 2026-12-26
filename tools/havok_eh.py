"""Unwind blocks and other compiler-made parts of the game's Havok functions: compile upstream's /GL- sources and
follow each matched function's exception data to its unwind blocks. usage: havok_eh.py UPSTREAM_TREE"""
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
    lines = [f'#include "{p}"', '#pragma auto_inline(off)', '#pragma inline_depth(0)']
    open(w, 'w').write('\n'.join(lines) + '\n')
    try:
        build.run_tool('CL.Exe', ['/c', *build.source_flags(flags), '/I', os.path.join(TREE, 'include'), '/I', os.path.join(TREE, 'src'), w, '/Fo' + obj], TREE, os.environ['XDK_DIR'])
        data = open(obj, 'rb').read()
    except SystemExit as e:
        return f, None, str(e)[:300]
    finally:
        shutil.rmtree(d)
        if os.path.exists(obj):
            os.remove(obj)
    o = coff.Obj(data)
    out = []
    marks = {int(x, 16) for x in re.findall(r'@retail\s+0x([0-9a-fA-F]+)', t)}
    for y, s in o.functions():
        if s['name'] != '.text':
            continue
        n = s['size']
        best = None
        for v in [v for v in marks if v in xbe.ROWS and abs(xbe.ROWS[v]['n'] - n) < 1200 and xbe.ROWS[v]['n'] <= n]:
            R = Referee(o, '', lenient=True)
            R.local = {}
            r = R.function(y, s, v)
            if r is None:
                best = (v, set(R.credit))
                break
            if r[0] == 'targets' and best is None:
                best = (v, None, r[1])
        if best and best[1] is not None:
            out.append(best)
        elif best:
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
                fails.append((f, hex(b[0]), b[2][:200]))
                continue
            ok += 1
            for lo, hi in b[1]:
                for v in xbe.ORDER:
                    if lo <= v and v + xbe.ROWS[v]['n'] <= hi and xbe.ROWS[v]['status'] != 'matched':
                        credit[v] = f
print('functions verified', ok, 'with target trouble', bad, 'credited rows', len(credit), collections.Counter(xbe.ROWS[v]['owner'] for v in credit))
for x in fails[:15]:
    print(x)
json.dump({f'{v:x}': f for v, f in credit.items()}, open(os.path.join(xbe.ROOT, 'build', 'havok_credit.json'), 'w'))
