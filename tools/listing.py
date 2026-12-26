"""Compact annotated listing of a retail function (for reading and for writing its source)."""
import json, os, re, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import image as xbe
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from capstone.x86 import X86_OP_MEM, X86_OP_IMM, X86_OP_REG
MD = Cs(CS_ARCH_X86, CS_MODE_32)
MD.detail = True
NAMES_FILE = os.path.join(xbe.ROOT, 'config', 'names.csv')


def load_names():
    n = {}
    for v, r in xbe.ROWS.items():
        if r['name']:
            n[v] = r['name']
    if os.path.exists(NAMES_FILE):
        for l in open(NAMES_FILE):
            p = l.strip().split(None, 1)
            if len(p) == 2 and not l.startswith('#'):
                n[int(p[0], 16)] = p[1]
    return n


NAMES = load_names()


def name_of(va):
    if va in xbe.IMPORTS:
        return xbe.import_symbol(xbe.IMPORTS[va])
    if va in NAMES:
        return NAMES[va]
    if va in xbe.ROWS:
        return f'function_{va:06x}'
    return None


def ins(va, n=None):
    """instructions of a function; stops at jump tables"""
    r = xbe.ROWS.get(va)
    n = n or r['n']
    out, tables = [], {}
    code = xbe.rd(va, n)
    o = 0
    end = n
    while o < end:
        i = next(MD.disasm(code[o:o + 16], va + o, 1), None)
        if i is None:
            out.append(None)
            o += 1
            continue
        for op in i.operands:
            if op.type == X86_OP_MEM and op.mem.scale == 4 and va < op.mem.disp & 0xffffffff <= va + n + 1024 and op.mem.base == 0:
                t = op.mem.disp & 0xffffffff
                tables[t] = 4
                end = min(end, t - va)
            elif i.mnemonic in ('movzx', 'mov') and op.type == X86_OP_MEM and va < op.mem.disp & 0xffffffff < va + n + 1024 and op.mem.scale == 1:
                t = op.mem.disp & 0xffffffff
                tables[t] = 1
        out.append(i)
        o += i.size
    return out, tables


_sig = {}


def sig(va):
    """guess of a callee's convention: bytes popped, ecx/edx read before written"""
    if va in _sig:
        return _sig[va]
    _sig[va] = ''
    if va not in xbe.ROWS:
        return ''
    L, _ = ins(va)
    pop = None
    for i in L:
        if i is not None and i.mnemonic == 'ret':
            pop = i.operands[0].imm if i.operands else 0
            break
    ecx = edx = False
    seen = set()
    for i in L[:40]:
        if i is None:
            break
        if i.mnemonic in ('jmp', 'call', 'ret'):
            if i.mnemonic == 'jmp' and i.operands[0].type == X86_OP_IMM and i.operands[0].imm not in range(va, va + xbe.ROWS[va]['n']):
                s2 = sig(i.operands[0].imm)
                if pop is None and s2 and s2[0] == 'p':
                    pop = int(re.match(r'p(\d+)', s2)[1])
                if 'ecx' in s2 and 'ecx' not in seen:
                    ecx = True
            break
        rr, rw = i.regs_access()
        rr = {i.reg_name(x) for x in rr}
        rw = {i.reg_name(x) for x in rw}
        if i.mnemonic == 'xor' and len(rw) and i.op_str.split(', ')[0] == i.op_str.split(', ')[-1]:
            rr = set()
        if i.mnemonic == 'push' and i.op_str in ('ecx', 'edx') and i.op_str not in seen:
            nxt = True  # a push of ecx is mostly a local
            rr = rr - {i.op_str}
        for a, b in (('ecx', 'cx'), ('edx', 'dx')):
            if a not in seen and (a in rr or b in rr or b[0] + 'l' in rr):
                if a == 'ecx':
                    ecx = True
                else:
                    edx = True
                seen.add(a)
        for a, b in (('ecx', 'cx'), ('edx', 'dx')):
            if a in rw or b in rw or b[0] + 'l' in rw:
                seen.add(a)
    s = '' if pop is None else f'p{pop}'
    if ecx:
        s += ' ecx' + ('+edx' if edx else '')
    _sig[va] = s
    return s


def printable(b):
    return all(32 <= c < 127 or c in (9, 10, 13) for c in b)


DATA_SECS = ('.rdata', '.data', 'XON_RD', 'BINKDATA', '.data1', 'DOLBY')


def is_data(x):
    """a data section, or the tables that stand behind the functions of a library's own section"""
    s = xbe.sec_of(x)
    if s in DATA_SECS:
        return True
    if s is None or s == '.text':
        return False
    import bisect
    k = bisect.bisect_right(xbe.ORDER, x) - 1
    return x >= xbe.ORDER[k] + xbe.ROWS[xbe.ORDER[k]]['n'] + 16


def datum(va, floaty=0):
    """what stands at a data address, for reading"""
    s = xbe.sec_of(va)
    if s is None or s in ('.text',):
        return ''
    if s in ('.rdata', '.data', 'DSOUND', 'WMADEC', 'XONLINE', 'XNET', 'D3D', 'XPP', 'XON_RD', 'BINKDATA', '.data1', 'DOLBY', 'BINK'):
        if floaty == 4:
            return repr(round(struct.unpack('<f', xbe.rd(va, 4))[0], 9)) + 'f'
        if floaty == 8:
            return repr(struct.unpack('<d', xbe.rd(va, 8))[0])
        b = xbe.rd(va, 80)
        z = b.find(b'\0')
        if z >= 4 and printable(b[:z]):
            return json.dumps(b[:z].decode())
        w = b[0::2]
        if b[1:80:2].count(0) > 10 or (b[1] == 0 and b[3] == 0):
            z = -1
            for k in range(0, 78, 2):
                if b[k + 1] != 0:
                    break
                if b[k] == 0:
                    z = k
                    break
            if z >= 6 and printable(b[:z:2]):
                return 'L' + json.dumps(b[:z:2].decode())
    return ''


CALLERS = None


def callers(va):
    """direct callers, from the code itself"""
    global CALLERS
    if CALLERS is None:
        import pickle
        f = os.path.join(xbe.ROOT, 'build', 'callers.pkl')
        src = os.path.join(xbe.ROOT, 'config', 'functions.csv')
        if os.path.exists(f) and os.path.getmtime(f) > os.path.getmtime(src):
            CALLERS = pickle.load(open(f, 'rb'))
        else:
            CALLERS = {}
            for v, r in xbe.ROWS.items():
                b = xbe.rd(v, r['n'])
                for k in range(len(b) - 4):
                    if b[k] in (0xe8, 0xe9):
                        t = (v + k + 5 + struct.unpack_from('<i', b, k + 1)[0]) & 0xffffffff
                        if t in xbe.ROWS and v not in CALLERS.setdefault(t, []):
                            CALLERS[t].append(v)
            os.makedirs(os.path.dirname(f), exist_ok=True)
            pickle.dump(CALLERS, open(f, 'wb'))
    return CALLERS.get(va, [])


def show(va, n=None, offsets=False):
    r = xbe.ROWS.get(va)
    L, tables = ins(va, n)
    n = n or r['n']
    out = []
    cs = callers(va)
    out.append(f"## {name_of(va) or hex(va)} @ {va:06x} size {n} {sig(va)}" + (f" callers: {' '.join(f'{c:x}' for c in cs[:6])}{' ..+%d' % (len(cs) - 6) if len(cs) > 6 else ''}" if cs else ' no direct callers'))
    targets = set()
    for i in L:
        if i is not None and (i.mnemonic[0] == 'j' or i.mnemonic.startswith('loop')) and i.operands[0].type == X86_OP_IMM and va <= i.operands[0].imm < va + n:
            targets.add(i.operands[0].imm)
    tlines = []
    for t in sorted(tables):
        if tables[t] == 4:
            es = []
            a = t
            while a < va + n + 4096:
                x = xbe.u32(a)
                if x is None or not va <= x < va + n or (a in tables and a != t) or a in xbe.ROWS:
                    break
                es.append(x)
                targets.add(x)
                a += 4
            tlines.append(f"table_{t:06x}: " + ' '.join(f'L{x - va:x}' for x in es))
        else:
            end = min([x for x in tables if x > t] + [x for x in [v for v in xbe.ORDER if v > va][:1]] + [t + 256])
            tlines.append(f"bytes_{t:06x}: " + ' '.join(str(x) for x in xbe.rd(t, end - t)))
    p = va
    for i in L:
        if i is None:
            out.append('  db ' + xbe.rd(p, 1).hex())
            p += 1
            continue
        p = i.address + i.size
        s = i.op_str
        c = ''
        if i.mnemonic in ('call', 'jmp') or i.mnemonic[0] == 'j' or i.mnemonic.startswith('loop'):
            op = i.operands[0]
            if op.type == X86_OP_IMM:
                t = op.imm & 0xffffffff
                if va <= t < va + n and i.mnemonic != 'call':
                    s = f'L{t - va:x}'
                else:
                    s = name_of(t) or f'0x{t:x}'
                    c = sig(t)
            elif op.type == X86_OP_MEM and op.mem.base == 0 and op.mem.index == 0:
                t = op.mem.disp & 0xffffffff
                s = f'[{name_of(t) or "data_%06x" % t}]'
        if i.mnemonic not in ('call',) or not s.startswith('['):
            for op in i.operands:
                x = None
                if op.type == X86_OP_MEM and (op.mem.disp & 0xffffffff) >= 0x12000 and xbe.sec_of(op.mem.disp & 0xffffffff):
                    x = op.mem.disp & 0xffffffff
                    if op.mem.base and x not in tables and not is_data(x):
                        x = None  # an offset into a large structure
                    fl = op.size if i.mnemonic[0] == 'f' and not i.mnemonic.startswith('fi') and op.size in (4, 8) else (4 if i.mnemonic.endswith('ss') else 0)
                elif op.type == X86_OP_IMM and i.mnemonic[0] not in 'jcl' and xbe.sec_of(op.imm & 0xffffffff) and i.size >= 5:
                    x = op.imm & 0xffffffff
                    fl = 0
                    if i.mnemonic in ('and', 'or', 'test', 'imul', 'shl', 'shr'):
                        x = None
                    elif x not in xbe.ROWS and not is_data(x):
                        x = None  # a number that looks like an address inside code
                if x is not None:
                    if x in tables:
                        nm = ('table_' if tables[x] == 4 else 'bytes_') + f'{x:06x}'
                    else:
                        nm = name_of(x) or f'data_{x:06x}'
                    s = re.sub(r'(?<![0-9a-f])0x%x(?![0-9a-f])' % x, nm, s)
                    d = datum(x, fl)
                    if d:
                        c = (c + ' ' + d).strip()
        s = s.replace('dword ptr ', '').replace(' ptr ', ' ').replace('xmmword [', 'xmm[')
        s = re.sub(r'0x([0-9a-f]+)', lambda m: m[1] if m[1].isdigit() and int(m[1], 16) < 10 else '0x' + m[1], s)
        lab = f'L{i.address - va:x}:' if i.address in targets else ''
        pre = f'{i.address - va:4x} ' if offsets else ''
        if lab:
            out.append(lab)
        out.append(f'{pre}  {i.mnemonic} {s}'.rstrip() + (f'  ; {c}' if c else ''))
    return '\n'.join(out + tlines)


if __name__ == '__main__':
    for a in sys.argv[1:]:
        print(show(int(a, 16)))
