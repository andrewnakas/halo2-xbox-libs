"""Looks into the code generator while the linker runs it (libraries with link-time code generation; probes: localtools/h2m/trace.py).
  lttrace.py MAIN order             the order in which the functions are compiled
  lttrace.py MAIN VA [-v]           register allocation of one function: priorities, ties, picks, scratch cursor
  lttrace.py MAIN VA split          the same with the reason of each pick (score terms, splits)
  lttrace.py MAIN VA frame          frame slots
MAIN is the `@ltcg` source; the names left open are those of its last link (./xl q MAIN first)."""
import json, os, re, subprocess, sys, tempfile, shutil
T0 = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, T0)
import image as xbe, cc, ltcg
sys.path.insert(0, os.path.join(cc.W, 'localtools'))
from h2m import force as F, trace as T, ltcg as L


def link(main, lines):
    """one traced link; (image base of the code generator, records)"""
    text = open(main, encoding='utf-8').read()
    files = [main] + [os.path.join(os.path.dirname(main), f) for f in ltcg.WITH.findall(text)]
    objs = []
    for f in files:
        t = open(f, encoding='utf-8').read()
        if not cc.FL.search(t[:3000]):
            t = '// @flags ' + ' '.join(cc.flags_of(text)) + '\n' + t
        o, m = ltcg.compiled(f, t, () if '/GL-' in cc.flags_of(t) else ('/GL',))
        if o is None:
            sys.exit(m)
        objs.append(o)
    sf = os.path.join(xbe.ROOT, 'build', 'obj_gl', 'state_' + re.sub(r'\W', '_', os.path.relpath(main, xbe.ROOT)) + '.json')
    funcs, datas, pins = json.load(open(sf))
    tmp = tempfile.mkdtemp(dir=os.path.join(xbe.ROOT, 'build'))
    try:
        st = os.path.join(tmp, 'stub.obj')
        open(st, 'wb').write(ltcg.stub_obj(funcs, datas, pins))
        cfg, out = os.path.join(tmp, 't.cfg'), os.path.join(tmp, 't.bin')
        open(cfg, 'w').write('\n'.join(lines) + '\n')
        env = dict(cc.env(), WINEPREFIX=os.path.join(cc.W, 'vs2003', 'wineprefix'), H2M_TRACE_CFG=T.zpath(cfg), H2M_TRACE_OUT=T.zpath(out))
        with open(os.path.join(tmp, 'log'), 'w+b') as log:
            subprocess.run(['wine', os.path.join(F.UBIN, 'link.exe'), '/nologo', '/LTCG', '/NODEFAULTLIB', '/ENTRY:xl_entry', '/SUBSYSTEM:CONSOLE',
                            '/FIXED:NO', '/OPT:NOREF,NOICF', '/FORCE:UNRESOLVED', '/OUT:' + cc.win(os.path.join(tmp, 'x.exe')), '/INCLUDE:_xl_pins',
                            *map(cc.win, objs), cc.win(st)], env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=600, cwd=tmp)
            log.seek(0)
            text_out = log.read().decode('latin1')
        if not os.path.exists(out):
            sys.exit('no trace: ' + text_out[-800:])
        return F.parse(out, F.spec_of(lines))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def order(main):
    base, recs = link(main, L.name_probes())
    out = []
    for r in recs:
        if r[0] == 'L' and r[1] == 1 and r[3][0]:
            n = T.cstr(r[3][0])
            if not out or out[-1] != n:
                out.append(n)
    return out


def main():
    a = sys.argv[1:]
    if a[1] == 'order':
        for k, n in enumerate(order(a[0])):
            print(k, n)
        return
    va = int(a[1], 16)
    want = f'{va:06x}'
    seq = order(a[0])
    k = next((k for k, n in enumerate(seq) if n.split('@')[0].endswith(want)), None)
    if k is None:
        sys.exit('no such function')

    def traced(src, cfg_lines, probes=(), keep_obj=None):
        gates = [f'G {rva:x} 0 {L.NAME_CHAIN} ={seq[j]}' for j in (k - 1, k) if j >= 0 for rva in L.GATES]
        if os.environ.get('LT_NOGATE'):
            gates = []
        return link(a[0], gates + list(cfg_lines) + [p.line() for p in probes])
    T.compile_traced = traced
    if 'split' in a:
        from h2m import trace_split as TS
        TS.compile_traced = traced
        TS.split_trace(a[0], seq[k], '-v' in a)
    elif 'frame' in a:
        T.frame_trace(a[0], seq[k])
    else:
        T.color_trace(a[0], seq[k], '-v' in a)


if __name__ == '__main__':
    main()
