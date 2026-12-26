"""config/functions.csv: the function table of the libraries, refined from upstream's rows.
Upstream's finder starts a row only where something calls or refers to it, so a row may hold several functions,
and the inner blocks of a function with __try may stand in rows of their own. This splits and joins them."""
import bisect, csv, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
os.environ['XL_RAWROWS'] = '1'
import image as xbe
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from capstone.x86 import X86_OP_IMM, X86_OP_MEM
MD = Cs(CS_ARCH_X86, CS_MODE_32); MD.detail = True
T = [v for v in xbe.ORDER if xbe.ROWS[v]['status'] != 'matched']
TS = set(T)
S = xbe.ORDER


def walk(a, e):
    """instructions of a..e, leaving out jump tables; returns (instructions, table ranges)"""
    out, tab, p = [], set(), a
    while p < e:
        if p in tab:
            p += 4
            continue
        i = next(MD.disasm(xbe.rd(p, 16), p, 1), None)
        if i is None:
            return out, tab, False
        for op in i.operands:
            if op.type == X86_OP_MEM and op.mem.scale == 4 and op.mem.base == 0 and i.mnemonic == 'jmp':
                t = op.mem.disp & 0xffffffff
                if a < t < e + 2048:
                    while True:
                        x = xbe.u32(t)
                        if x is None or not a <= x < e + 4096 or t in tab:
                            break
                        tab.add(t)
                        t += 4
        out.append(i)
        p += i.size
    return out, tab, True


def owner_end(v):
    k = bisect.bisect_right(S, v)
    return S[k] if k < len(S) else v + xbe.ROWS[v]['n']


out = []
done = -1
for v in T:
    if v < done:
        continue
    r = xbe.ROWS[v]
    e = v + r['n']
    if r['owner'] != 'eh':
        for _ in range(60):
            L, tab, ok = walk(v, e)
            if not L or not ok:
                break
            last = L[-1]
            want = e
            if last.mnemonic not in ('ret', 'jmp', 'int3', 'retf') and not tab:
                n = owner_end(v) if owner_end(v) > e else None
                k = bisect.bisect_left(S, e)
                if k < len(S) and S[k] in TS and S[k] - e < 16 and xbe.ROWS[S[k]]['owner'] == r['owner']:
                    want = S[k] + xbe.ROWS[S[k]]['n']
            for i in L:
                if i.mnemonic[0] == 'j' and i.operands[0].type == X86_OP_IMM:
                    t = i.operands[0].imm
                    if e <= t < e + 600 and t not in xbe.ROWS:
                        k = bisect.bisect_right(S, t) - 1
                        w = S[k]
                        if w in TS and t < w + xbe.ROWS[w]['n']:
                            want = max(want, w + xbe.ROWS[w]['n'])
                        elif w in TS and t < w + xbe.ROWS[w]['n'] + 64:  # bytes no row covers
                            q = t
                            while True:
                                j = next(MD.disasm(xbe.rd(q, 16), q, 1), None)
                                q += j.size if j else 1
                                if j is None or j.mnemonic in ('ret', 'jmp') or q in xbe.ROWS:
                                    break
                            want = max(want, q)
            if want == e:
                break
            e = want
    L, tab, ok = walk(v, e)
    parts = [v]
    if ok and r['owner'] not in ('eh',) and L:
        br = [(i.address, i.operands[0].imm) for i in L if (i.mnemonic[0] == 'j' or i.mnemonic.startswith('loop')) and i.operands[0].type == X86_OP_IMM and v <= i.operands[0].imm < e]
        jt = [i.address for i in L if i.mnemonic == 'jmp' and i.operands[0].type == X86_OP_MEM and i.operands[0].mem.scale == 4]
        tt = [(j, xbe.u32(t)) for t in tab for j in jt] + [(min(tab), xbe.u32(t)) for t in tab] if tab else []
        for k in range(1, len(L)):
            p = L[k].address
            if L[k - 1].mnemonic not in ('ret', 'jmp') or L[k].mnemonic in ('int3', 'nop'):
                continue
            if L[k].mnemonic in ('mov', 'lea') and len(set(L[k].op_str.replace('[', '').replace(']', '').split(', '))) == 1:
                continue  # padding
            if any((a < p <= t) or (t < p <= a) for a, t in br + tt):
                continue
            if tab and p > min(tab) and not any(t < p for t in tab):
                continue
            parts.append(p)
        # an inner block (filter, handler) uses the frame of the function around it: keep it with the function
        keep = [v]
        for p in parts[1:]:
            j = next(i for i in L if i.address == p)
            seg = [i for i in L if p <= i.address][:6]
            fr = False
            for i in seg:
                if i.op_str.startswith('ebp') and i.mnemonic in ('push', 'mov', 'lea') and '[ebp' not in i.op_str:
                    break
                if '[ebp' in i.op_str:
                    fr = True
                    break
            if fr or (tab and p in tab):
                continue
            keep.append(p)
        parts = keep
    for k, p in enumerate(parts):
        q = parts[k + 1] if k + 1 < len(parts) else e
        while q - p > 1 and k + 1 < len(parts) and xbe.rd(q - 1, 1) in (b'\xcc', b'\x90'):
            q -= 1
        out.append((p, q - p, r['owner'], r['name'] if p == v else '', v))
    done = e
OV = {}
for l in open(os.path.join(xbe.ROOT, 'config', 'bounds.csv')):
    if not l.startswith('#') and l.strip():
        a, n, name = l.strip().split(',', 2)
        OV[int(a, 16)] = (int(n), name)
base = {x[0]: x for x in out}
out = [x for x in out if x[0] not in OV and not any(a <= x[0] < a + n for a, (n, _) in OV.items())]
for a, (n, name) in OV.items():
    k = bisect.bisect_right(S, a) - 1
    if not n:
        continue
    own = base.get(a) or (a, n, xbe.ROWS[S[k]]['owner'], '', S[k])
    out.append((a, n, own[2], name or own[3], own[4]))
out.sort()
rows = {}
with open(os.path.join(xbe.ROOT, 'config', 'functions.csv'), 'w') as f:
    f.write('va,size,owner,name,row\n')
    for p, n, o, name, v in out:
        f.write(f'{p:08x},{n},{o},{name},{v:08x}\n')
print(len(T), 'rows ->', len(out), 'functions; bytes', sum(xbe.ROWS[v]['n'] for v in T), '->', sum(x[1] for x in out))
big = [x for x in out if x[0] not in TS]
print('new starts', len(big), [hex(x[0]) for x in big[:10]], 'joined', len(T) - len({x[0] for x in out} & TS))
