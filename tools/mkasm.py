"""./xl asmdraft OUT.asm VA...        a MASM source of functions that retail holds as hand-written assembly (or as the output of another
                                     compiler), from the listing: labels, names, operand sizes, alignment
./xl asmdraft OUT.asm NOTES.py     the same with names, comments and macros from a notes file (see `load`)

It is for code that no VC source can give; never use it for functions that this compiler made.

What it knows about ml.exe: `[a + b]` makes b the base and a the index; `align N` fills with ml's own long instructions (FILL), so a filler
in retail is written as `align N` with the `nop`s that stand before or behind it; memory operands need a size only where no register
gives it. The arguments are `[esp + depth + 4*k]`: `depth` is an assembly-time number, what the function has on the stack at that
place; the tool follows the pushes and writes `depth = n` where it changes between two uses."""
import difflib, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import image as xbe, listing
from capstone.x86 import X86_OP_MEM, X86_OP_IMM, X86_OP_REG

SIZE = {1: 'byte', 2: 'word', 4: 'dword', 8: 'qword', 10: 'tbyte', 16: 'oword', 6: 'fword', 28: 'byte', 512: 'byte'}
# what ml 7.1 writes for `align`, by length
FILL = {1: '90', 2: '8bff', 3: '8d4900', 4: '8d642400', 5: '0500000000', 6: '8d9b00000000', 7: '8da42400000000'}
for _n in range(8, 16):
    FILL[_n] = FILL[7] + FILL[_n - 7] if _n < 15 else FILL[7] * 2 + '90'
FILL = {n: bytes.fromhex(x) for n, x in FILL.items()}
ICC_MACRO = '''; n bytes of filler in front of a label at a multiple of 16, as Intel's compiler writes them. They are data because MASM has no
; spelling for these forms of `lea esi, [esi]` and `lea edi, [edi]` (an index byte without an index, or a displacement of 0)
fill	macro n
%s	endm
'''


def num(x, hexa=False):
    if x < 0:
        return '-' + num(-x, hexa)
    if x < 10 or x < 100 and not hexa:
        return str(x)
    h = f'{x:x}h'
    return '0' + h if h[0] in 'abcdef' else h


def symbol(v):
    n = listing.name_of(v)
    if n is None:
        return f'_data_{v:06x}'
    return n if not n.startswith('function_') else '_' + n


def is_filler(i):
    if i is None:
        return False
    if i.mnemonic == 'nop':
        return True
    o = i.operands
    if i.mnemonic == 'lea':
        r = o[0].reg
        m = o[1].mem
        return m.disp == 0 and (m.base == r and (m.index == 0 or i.reg_name(m.index) in ('eiz', 'riz')))
    if i.mnemonic == 'mov' and len(o) == 2 and o[1].type == X86_OP_REG and o[0].reg == o[1].reg:
        return True
    return i.mnemonic == 'add' and o[1].type == X86_OP_IMM and o[1].imm == 0 and i.size == 5


def filler_lines(b, a, base, icc=None):
    """the bytes b at address a as directives; None if they are no filler"""
    n = len(b)
    if n == 0:
        return []
    if icc is not None:
        if b == b'\xcc' * n:
            return []
        if (a + n - base) % 16 == 0 and n < 16:
            icc[n] = b
            return [f'\tfill {n}']
        if b == b'\x90' * n:
            return ['\tnop'] * n
        return None
    best = None
    for k in range(n + 1):
        for t in range(n - k + 1):
            if b[:k] != b'\x90' * k or b[n - t:] != b'\x90' * t:
                continue
            m = n - k - t
            e = a + n - t - base
            for al in (16, 8, 4):
                if m == 0 or e % al == 0 and m < al and FILL[m] == b[k:n - t]:
                    c = (k + t, 0 if al == 16 else 1)
                    if best is None or c < best[0]:
                        best = (c, ['\tnop'] * k + ([f'\talign {al}'] if m else []) + ['\tnop'] * t)
                    break
    if best is None and b == b'\0' * n:
        return [f'\torg $ + {n}\t\t; zeros in retail, not a filler']
    return best and best[1]


def pops(i):
    t = i.operands[0].imm & 0xffffffff if i.operands and i.operands[0].type == X86_OP_IMM else None
    m = re.match(r'p(\d+)', listing.sig(t)) if t else None
    return int(m[1]) if m else 0


def depths(L, v, end):
    """bytes on the stack above the return address in front of each instruction, by address, followed along the jumps"""
    at = {i.address: i for i in L if i is not None}
    D, saved = {}, {}          # saved: register that holds an old esp -> depth
    work = [(v, 0)]
    while work:
        a, d = work.pop()
        while a in at and a not in D:
            i = at[a]
            D[a] = d
            m, s = i.mnemonic, i.op_str
            if m == 'push':
                d += 4
            elif m == 'pop':
                d -= 4
            elif m in ('sub', 'add') and s.startswith('esp, ') and i.operands[1].type == X86_OP_IMM:
                d += i.operands[1].imm if m == 'sub' else -i.operands[1].imm
            elif m == 'mov' and s in ('ebx, esp', 'ebp, esp'):
                saved[s[:3]] = d
            elif m == 'mov' and s in ('esp, ebx', 'esp, ebp'):
                d = saved.get(s[-3:], d)
            elif m == 'leave':
                d = saved.get('ebp', d) - 4
            elif m == 'call':
                d -= pops(i)
            if (m[0] == 'j' or m.startswith('loop')) and i.operands[0].type == X86_OP_IMM:
                t = i.operands[0].imm & 0xffffffff
                if v <= t < end:
                    work.append((t, d))
            if m in ('ret', 'jmp'):
                break
            a = i.address + i.size
    return D


# instructions whose memory operand needs its size written, though a register may stand beside it
SELF = ('fld', 'fst', 'fstp', 'fild', 'fist', 'fistp', 'fadd', 'fmul', 'fsub', 'fsubr', 'fdiv', 'fdivr', 'fcom', 'fcomp', 'fldcw', 'fnstcw', 'push', 'pop',
        'inc', 'dec', 'neg', 'not', 'mul', 'div', 'idiv', 'call', 'jmp', 'cvtsi2ss', 'movzx', 'movsx', 'sar', 'shr', 'shl', 'fiadd', 'fimul', 'fidiv')


class Draft:
    def __init__(self, vas, notes=None):
        self.vas = vas
        self.N = notes or {}
        self.F = self.N.get('F', {})
        self.ext = {}
        self.names = {v: self.F.get(v, {}).get('name') or symbol(v) for v in vas}
        self.icc = {} if self.N.get('ICC') else None
        self.base = vas[0] - (0 if self.N.get('ICC') else vas[0] % 16)
        self.data = self.N.get('DATA', {})
        self.used = set()
        self.warn = []
        self.seg = '_TEXT'
        self.F0 = folds(self.N.get('FOLD', ''))

    def sym(self, v, kind):
        s = self.data.get(v, (None,))[0] or symbol(v)
        self.ext.setdefault(s, (kind, v))
        return s

    def function(self, v):
        """(lines in front of the code, code lines) of one function"""
        f = self.F.get(v, {})
        r = xbe.ROWS[v]
        L, tables = listing.ins(v)
        end = v + r['n']
        targets, back = set(), set()
        for i in L:
            if i is not None and i.operands and i.operands[0].type == X86_OP_IMM and (i.mnemonic[0] == 'j' or i.mnemonic.startswith('loop')):
                t = i.operands[0].imm & 0xffffffff
                if v < t < end:
                    targets.add(t)
                    if t <= i.address:
                        back.add(t)
        tab = {}
        for t in sorted(tables):
            if tables[t] == 4:
                a, es = t, []
                while v <= (xbe.u32(a) or 0) < end and (a == t or a not in tables):
                    es.append(xbe.u32(a))
                    a += 4
                tab[t] = es
                targets |= set(es)
        L = [i for i in L]
        # labels
        lab, nl, nn = {}, 0, 0
        ends = {}
        for k in range(len(L) - 1, -1, -1):      # places from which only the epilogue follows
            i = L[k]
            if i is None:
                continue
            m = i.mnemonic
            nxt = ends.get(k + 1, m == 'ret')
            ends[k] = m == 'ret' or nxt and (m in ('pop', 'emms', 'sfence', 'leave') or m == 'mov' and i.op_str.startswith('eax, dword ptr [esp') or m == 'add' and i.op_str.startswith('esp') or m == 'mov' and i.op_str.startswith('esp') or
                                             m == 'fstp' and i.op_str == 'st(0)')
        given = {v + k: x for k, x in f.get('labels', {}).items()}
        done = [i.address for k, i in enumerate(L) if i is not None and i.address in targets and ends.get(k)]
        for t in sorted(targets):
            if t in given:
                lab[t] = given[t]
            elif t in done:
                lab[t] = 'done' if len(done) == 1 else f'done_{done.index(t) + 1}'
            elif t in back:
                nl += 1
                lab[t] = f'loop_{nl}'
            else:
                nn += 1
                lab[t] = f'skip_{nn}'
        for t in given:
            if t not in targets:
                self.warn.append(f'{v:x}: no label at +{t - v:x}')
        lab[v] = self.names[v]
        D = depths(L, v, end)
        fb = f.get('frame')                       # register through which the arguments are read
        if fb is None:
            fb = 'ebp' if L[1] is not None and L[1].mnemonic == 'mov' and L[1].op_str == 'ebp, esp' else 'ebx' if L[1] is not None and L[1].op_str == 'ebx, esp' else 'esp'
        args = {4 + 4 * k: a for k, a in enumerate(f.get('args', [])) if a}
        args.update(f.get('at', {}))
        regs = f.get('regs', {})
        locs = f.get('locals', {})                # offset from the lowest esp (or -n from the frame register) -> name
        low = max(D.values()) if D else 0
        for i in L[:12]:                          # the frame: what stands on the stack behind the prologue
            if i is not None and i.mnemonic == 'sub' and i.op_str.startswith('esp') and i.address + i.size in D:
                low = D[i.address + i.size]
        cur = [None]
        head = []
        for o, a in sorted(args.items()):
            head.append(f'{a}\ttextequ <[esp + depth{f" + {o}" if o else ""}]>' if fb == 'esp' else f'{a}\ttextequ <[{fb} + {o + 4}]>')
        for o, a in sorted(locs.items()):
            head.append(f'{a}\ttextequ <[esp + depth - {low - o}]>' if fb == 'esp' else f'{a}\ttextequ <[esp + {o}]>' if o >= 0 else f'{a}\ttextequ <[{fb} - {-o}]>')
        body = []
        note = {v + k: x for k, x in f.get('notes', {}).items()}
        k = 0
        p = v
        while k < len(L):
            i = L[k]
            if i is None:
                body.append(f'\t; undecoded byte at {p:x}')
                self.warn.append(f'{v:x}: undecoded byte at {p:x}')
                p += 1
                k += 1
                continue
            if is_filler(i):
                j = k
                while j < len(L) and is_filler(L[j]):
                    if j > k and L[j].address in targets:
                        break
                    j += 1
                e = L[j - 1].address + L[j - 1].size
                fl = filler_lines(xbe.rd(i.address, e - i.address), i.address, self.base, self.icc)
                if fl is not None:
                    body += [f'{lab[i.address]}:'] if i.address in targets else []
                    body += fl
                    p = e
                    k = j
                    continue
                self.warn.append(f'{v:x}: filler at +{i.address - v:x} {xbe.rd(i.address, e - i.address).hex()}')
            p = i.address + i.size
            if i.address in note:
                body += ['\t; ' + x for x in note[i.address].split('\n')]
                del note[i.address]
            if i.address in targets:
                body.append(f'{lab[i.address]}:')
            line = self.line(i, v, end, lab, tab, D, fb, args, locs, low, cur, body)
            body.append(line)
            k += 1
        for a in note:
            self.warn.append(f'{v:x}: note at +{a - v:x} not placed')
        for t, es in tab.items():
            body.append(f'T_{t:x}\tdd ' + ', '.join(lab[e] for e in es))
        return head, fold(body, self.F0) if self.F0 else body

    def line(self, i, v, end, lab, tab, D, fb, args, locs, low, cur, body):
        m = i.mnemonic
        p = i.address + i.size
        ops = []
        if m.split()[-1] in ('movsb', 'movsw', 'stosb', 'stosw', 'stosd', 'cmpsb', 'scasb', 'lodsb', 'lodsd') or m.endswith('movsd') and 'edi' in i.op_str and 'esi' in i.op_str:
            return f'\t{m}'
        need = m in SELF or not any(o.type == X86_OP_REG for o in i.operands)
        for op in i.operands:
            if op.type == X86_OP_REG:
                ops.append(i.reg_name(op.reg))
            elif op.type == X86_OP_IMM:
                x = op.imm
                t = x & 0xffffffff
                if m[0] == 'j' or m.startswith('loop') or m == 'call':
                    if v <= t < end:
                        ops.append(('near ptr ' if i.size > 2 and m != 'call' and -128 <= t - p < 128 else 'short ' if i.address - v in self.F.get(v, {}).get('short', ()) else '') + lab[t])
                    elif t in self.names:
                        ops.append(self.names[t])
                    else:
                        ops.append(self.sym(t, 'near'))
                elif i.size >= 5 and x > 0x12000 and (t in xbe.ROWS or listing.is_data(t)) and m in ('mov', 'push', 'cmp', 'add'):
                    ops.append('offset ' + self.sym(t, 'near' if t in xbe.ROWS else 'dword'))
                else:
                    if x < 0 and op.size == 4 and x < -128:
                        x &= 0xffffffff
                    ops.append(num(x, m in ('shufps', 'pshufw', 'and', 'or', 'xor', 'test')))
            elif op.type == X86_OP_MEM:
                b = op.mem
                size = SIZE.get(op.size, 'dword')
                if m in ('punpcklwd', 'punpcklbw', 'punpckldq'):
                    size = 'dword'
                if m.startswith('prefetch'):
                    size = 'byte'
                parts = []
                br = i.reg_name(b.base) if b.base else None
                ir = i.reg_name(b.index) if b.index else None
                if ir in ('eiz', 'riz'):
                    ir = None
                if ir:
                    parts.append(ir + (f'*{b.scale}' if b.scale > 1 else ''))
                if br:
                    parts.append(br)
                if ir and b.scale > 1:
                    parts.reverse()
                d = b.disp
                t = d & 0xffffffff
                seg = i.reg_name(b.segment) + ':' if b.segment else ''
                typ = '' if m == 'lea' else f'{size} ptr ' if need or seg else ''
                if t in tab:
                    ops.append(typ + f'T_{t:x}[{" + ".join(parts)}]')
                    continue
                if t >= 0x12000 and (listing.is_data(t) or t in xbe.ROWS and not parts):
                    s = self.sym(t, size)
                    k0 = self.ext[s][0]
                    ops.append(('' if k0 == size or m == 'lea' else f'{size} ptr ') + s + (f'[{" + ".join(parts)}]' if parts else ''))
                    continue
                nm = None
                if ir is None and br == 'esp' and i.address in D:
                    if fb == 'esp' and d - D[i.address] in args:
                        nm = args[d - D[i.address]]
                    elif d + low - D[i.address] in locs and (fb == 'esp' or D[i.address] == low):
                        nm = locs[d + low - D[i.address]]
                    if nm and fb == 'esp' and cur[0] != D[i.address]:
                        cur[0] = D[i.address]
                        body.append(f'depth = {cur[0]}')
                elif ir is None and br == fb and br in ('ebp', 'ebx') and fb != 'esp' and i.address in D:
                    if d - 4 in args:
                        nm = args[d - 4]
                    elif d in locs:
                        nm = locs[d]
                if nm:
                    ops.append((f'{size} ptr ' if typ else '') + nm)
                    continue
                z = ' + '.join(parts)
                if d or not parts:
                    z += (' + ' if d >= 0 else ' - ') * bool(parts) + num(abs(d))
                ops.append(typ + seg + f'[{z}]')
        if m[0] == 'f' and len(i.operands) == 1 and i.operands[0].type == X86_OP_REG and m.replace('p', '') in ('fadd', 'fmul', 'fsub', 'fsubr', 'fdiv', 'fdivr'):
            ops = ['st', ops[0]] if i.bytes[0] == 0xd8 else [ops[0], 'st']
        ops = ['st' if o == 'st(0)' and m not in ('fstp', 'fld', 'fst', 'ffree') else o for o in ops]
        if m == 'fxch':
            ops = [o for o in ops if o not in ('st', 'st(1)')]
        if m == 'test' and len(i.operands) == 2 and i.operands[1].type == X86_OP_REG and i.operands[0].type == X86_OP_REG:
            ops.reverse()
        if m in ('fcompi', 'fucompi', 'fcomi', 'fucomi'):
            m = m.replace('compi', 'comip')
            ops = ['st', ops[-1]]
        return f'\t{m} {", ".join(ops)}'.rstrip()

    def between(self, v):
        """the filler in front of a function"""
        if v == self.vas[0]:
            return ['\tnop'] * ((v - self.base) % 16)
        u = self.vas[self.vas.index(v) - 1]
        e = u + xbe.ROWS[u]['n']
        if set(xbe.rd(e, v - e)) == {0xcc} and self.icc is None:      # the linker's filler: another object file in retail
            old, self.seg = self.seg, f'_TEXT${self.seg.count("$") and int(self.seg[6:]) + 1 or 2}'
            return ['', f'{old}\tends', '', '; another object file in retail', f"{self.seg}\tsegment para public 'CODE'"] + ['\tnop'] * ((v - self.base) % 16)
        fl = filler_lines(xbe.rd(e, v - e), e, self.base, self.icc)
        if fl is None:
            self.warn.append(f'{v:x}: no filler {xbe.rd(e, v - e).hex()}')
            return ['\talign 16']
        return fl

    def proc(self, v, nm, body):
        return [f'\tpublic {nm}', f'{nm}\tproc near', *body, f'{nm}\tendp']

    def text(self, title):
        out, macros = [], []
        inmacro = {}
        for mac in self.N.get('MACROS', []):
            vs = mac['va']
            res = [self.function(v) for v in vs]
            heads = [h for h, _ in res]
            B = [b for _, b in res]
            if len(B) == 2 and len(B[0]) != len(B[1]):
                K = [[re.findall(r'\S+', x)[0] if x.strip() else x for x in b] for b in B]
                same = mac.get('same', {})
                K = [[same.get(x, x) for x in b] for b in K]
                C = [[], []]
                for tag, i1, i2, j1, j2 in difflib.SequenceMatcher(None, *K, autojunk=False).get_opcodes():
                    n = max(i2 - i1, j2 - j1)
                    C[0] += B[0][i1:i2] + [None] * (n - i2 + i1)
                    C[1] += B[1][j1:j2] + [None] * (n - j2 + j1)
                B = C
            if len({len(b) for b in B}) > 1 or any(h != heads[0] for h in heads):
                self.warn.append(f'{mac["name"]}: the functions differ in shape {[len(b) for b in B]}')
                continue
            par = {tuple(k) if isinstance(k, (tuple, list)) else k: n for n, k in mac.get('params', {}).items()}
            auto = {tuple(self.names[v] for v in vs): 'name'}
            new = []
            for rows in zip(*B):
                if len(set(rows)) == 1:
                    new.append(rows[0])
                    continue
                if None in rows:
                    q = tuple('' if x is None else x.strip() for x in rows)
                    n = par.get(q) or auto.get(q)
                    if n is None:
                        n = auto[q] = f'p{len(auto)}'
                        self.warn.append(f'{mac["name"]}: parameter {n} = {q}')
                    new.append('\t' + n)
                    continue
                T = [re.findall(r'\w+|\W', x) for x in rows]
                if len({len(t) for t in T}) > 1:
                    self.warn.append(f'{mac["name"]}: rows differ {rows}')
                    new.append(rows[0])
                    continue
                o = ''
                for q in zip(*T):
                    if len(set(q)) == 1:
                        o += q[0]
                    else:
                        n = par.get(q) or auto.get(q)
                        if n is None:
                            n = auto[q] = f'p{len(auto)}'
                            self.warn.append(f'{mac["name"]}: parameter {n} = {q}')
                        o += n
                new.append(o)
            plist = {n: q for q, n in list(par.items()) + list(auto.items()) if n != 'name'}
            macros += ['', *[f'; {x}' for x in mac['text'].split('\n')], f'{mac["name"]}\tmacro name' + ''.join(f', {n}' for n in plist)]
            macros += ['\tpublic name', 'name\tproc near'] + [self.semi(x) for x in heads[0] + new] + ['name\tendp', '\tendm']
            for k, v in enumerate(vs):
                inmacro[v] = f'\t{mac["name"]} {self.names[v]}' + ''.join(f', {q[k] if re.fullmatch("[^,<> ]+", q[k]) else "<" + q[k] + ">"}' for q in plist.values())
        for v in self.vas:
            f = self.F.get(v, {})
            gap = self.between(v)
            out += gap + ['']
            out += [f'; {x}' for x in f.get('text', '').split('\n') if x]
            out.append(f'; @asm 0x{v:06x}')
            if v in inmacro:
                out.append(inmacro[v])
                continue
            h, b = self.function(v)
            out += self.proc(v, self.names[v], h + b)
        top = [f'; {x}'.rstrip() for x in title.strip('\n').split('\n')] + ['', '\t.686', '\t.xmm', '\t.model flat', '\toption scoped', '']
        for s, (k, a) in sorted(self.ext.items(), key=lambda x: (x[1][0] != 'near', x[1][1])):
            c = self.data.get(a, (None, ''))
            top.append(f'\textern {s}:{k}' + (f'\t; {c[1]}' if len(c) > 1 and c[1] else ''))
        if self.icc:
            t = ''
            for n, b in sorted(self.icc.items()):
                t += f'\t{"if" if not t else "elseif"} n eq {n}\n\tdb ' + ', '.join(num(c, True) for c in b) + '\n'
            top += ['', *(ICC_MACRO % (t + '\tendif\n')).rstrip('\n').split('\n')]
        if self.N.get('FOLD'):
            top += ['', *self.N['FOLD'].strip('\n').split('\n')]
        top += macros
        top += ['', "_TEXT\tsegment para public 'CODE'"] 
        lines = top + out + ['', f'{self.seg}\tends', '\tend', '']
        res = []
        for l in lines:
            if l == '' and res and res[-1] == '':
                continue
            res.append(l)
        return '\n'.join(res)

    @staticmethod
    def semi(x):
        return x.replace('\t; ', '\t;; ', 1) if x.startswith('\t; ') else x


def folds(text):
    """the macros of a piece of MASM as [(name, parameters, lines)], for replacing what they stand for; only plain ones"""
    out = []
    for m in re.finditer(r'^(\w+)[ \t]+macro[ \t]*([^\n]*)\n(.*?)^\tendm', text, re.M | re.S):
        body = [l for l in m[3].split('\n') if l.strip()]
        if any(re.match(r'\s*(local|if|else|endif|repeat|public|\w+\s*=)', l) for l in body):
            continue
        out.append((m[1], [x.strip() for x in m[2].split(',') if x.strip()], [' '.join(l.split()) for l in body]))
    return out


def fold(lines, F):
    """replaces what is the body of a macro by its call; macros in the order they are given, so later ones may use earlier ones"""
    for name, par, body in F:
        rx = []
        for l in body:
            r = ''
            for t in re.findall(r'\w+|\W', l):
                r += f'\x00{t}\x00' if t in par else re.escape(t)
            rx.append(r)
        k = 0
        out = []
        while k < len(lines):
            got = {}
            ok = k + len(rx) <= len(lines)
            for j, r in enumerate(rx if ok else []):
                r2, seen = '', set()
                for t in re.split(r'\x00(\w+)\x00', r):
                    r2 += t if t not in par else re.escape(got[t]) if t in got else f'(?P={t})' if t in seen else f'(?P<{t}>[^,\\[\\]]+)'
                    if t in par:
                        seen.add(t)
                m = re.fullmatch(r2, ' '.join(lines[k + j].split()))
                if not m:
                    ok = False
                    break
                got.update(m.groupdict())
            if ok:
                a = ', '.join(got[x] if re.fullmatch(r'[^<>,]+', got[x]) else f'<{got[x]}>' for x in par)
                out.append(f'\t{name} {a}'.rstrip())
                k += len(rx)
            else:
                out.append(lines[k])
                k += 1
        lines = out
    return lines


def load(path):
    """a notes file is Python and sets
      VAS     the functions, in the order of retail
      TITLE   the comment at the top of the source
      ICC     True for the output of Intel's compiler (its own filler; the file's first function is where the section starts)
      DATA    {address: (name or None, comment)} of external data
      F       {va: dict(text=comment in front, args=[names], at={offset from the return address: name}, locals={offset: name},
                        labels={offset: name}, notes={offset: comment}, frame='esp')}, offsets from the start of the function
      MACROS  [dict(name=, va=[functions of the same shape], text=, params={name: (value in the first, in the second, ..)})]: one macro for all;
              what differs becomes a parameter
      FOLD    MASM text with macros; it goes to the top of the source, and where the code has the lines of such a macro its call is written"""
    d = {}
    exec(compile(open(path).read(), path, 'exec'), d)
    return d


if __name__ == '__main__':
    out = sys.argv[1]
    if sys.argv[2].endswith('.py'):
        N = load(sys.argv[2])
        d = Draft(N['VAS'], N)
        title = N.get('TITLE', '')
    else:
        vas = [int(x, 16) for x in sys.argv[2:]]
        d = Draft(vas)
        title = 'draft of ' + ' '.join(f'{v:x}' for v in vas)
        if os.path.exists(out) and not os.path.basename(out).startswith('w_'):
            sys.exit('exists already')
    t = d.text(title)
    open(out, 'w').write(t)
    for w in d.warn:
        print('note:', w)
