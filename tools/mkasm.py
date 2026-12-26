"""./xl asmdraft OUT.asm VA...: a first MASM source of functions that retail holds as hand-written assembly (or as the output of another
compiler), from the listing: labels, names, operand sizes. The author then adds names, comments and structure. It is a draft for code
that no VC source can give; never use it for functions that this compiler made."""
import os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import image as xbe, listing
from capstone.x86 import X86_OP_MEM, X86_OP_IMM, X86_OP_REG

SIZE = {1: 'byte', 2: 'word', 4: 'dword', 8: 'qword', 10: 'tbyte', 16: 'oword', 6: 'fword', 28: 'byte', 512: 'byte'}


def num(x):
    if x < 0:
        return '-' + num(-x)
    if x < 10:
        return str(x)
    h = f'{x:x}h'
    return '0' + h if h[0] in 'abcdef' else h


def symbol(v):
    n = listing.name_of(v)
    if n is None:
        return f'_data_{v:06x}'
    return n if not n.startswith('function_') else '_' + n


def filler(i):
    o = i.operands
    if i.mnemonic == 'nop':
        return True
    if i.mnemonic == 'lea' and o[1].mem.disp == 0 and o[1].mem.index == 0 and o[0].reg == o[1].mem.base:
        return True
    if i.mnemonic == 'lea' and o[1].mem.disp == 0 and o[1].mem.base == 0 and o[1].mem.scale == 1 and o[0].reg == o[1].mem.index:
        return True
    if i.mnemonic == 'mov' and len(o) == 2 and o[1].type == X86_OP_REG and o[0].reg == o[1].reg:
        return True
    return i.mnemonic == 'add' and o[1].type == X86_OP_IMM and o[1].imm == 0


def draft(vas, title):
    ext, body = {}, []
    names = {v: symbol(v) for v in vas}
    for v in vas:
        r = xbe.ROWS[v]
        L, tables = listing.ins(v)
        end = v + r['n']
        targets = set()
        for i in L:
            if i is not None and i.operands and i.operands[0].type == X86_OP_IMM and (i.mnemonic[0] == 'j' or i.mnemonic.startswith('loop') or i.mnemonic == 'call'):
                t = i.operands[0].imm & 0xffffffff
                if v < t < end:
                    targets.add(t)
        tab = {}
        for t in sorted(tables):
            if tables[t] == 4:
                a, es = t, []
                while v <= (xbe.u32(a) or 0) < end and (a == t or a not in tables):
                    es.append(xbe.u32(a))
                    a += 4
                tab[t] = es
                targets |= set(es)
        lab = lambda t: f'L_{t:x}' if t != v else names[v]
        nm = names[v]
        body += ['', f'; @asm 0x{v:06x}', '\talign 16', *(['\tnop'] * (v % 16)), f'\tpublic {nm}', f'{nm}\tproc near']
        p = v
        # filler in front of an aligned label: written as the directive that made it
        skip = {}
        for k, i in enumerate(L):
            if i is None or not filler(i) or i.address in skip:
                continue
            j = k
            while j < len(L) and L[j] is not None and filler(L[j]):
                j += 1
            e = L[j - 1].address + L[j - 1].size
            for al in (16, 8, 4):
                if e % al == 0 and e - i.address < al:
                    skip[i.address] = al
                    for q in L[k + 1:j]:
                        skip[q.address] = 0
                    break
        for i in L:
            if i is not None and i.address in skip:
                if skip[i.address]:
                    body.append(f'\talign {skip[i.address]}')
                p = i.address + i.size
                continue
            if i is None:
                body.append(f'\t; undecoded byte at {p:x}')
                p += 1
                continue
            p = i.address + i.size
            if i.address in targets:
                body.append(f'{lab(i.address)}:')
            m = i.mnemonic
            ops = []
            string = m.split()[-1] in ('movsb', 'movsw', 'stosb', 'stosw', 'stosd', 'cmpsb', 'scasb', 'lodsb', 'lodsd') or m.endswith('movsd') and 'edi' in i.op_str and 'esi' in i.op_str
            for op in ([] if string else i.operands):
                if op.type == X86_OP_REG:
                    q = i.reg_name(op.reg)
                    ops.append(q if not q.startswith('st') or q == 'st' else q)
                elif op.type == X86_OP_IMM:
                    x = op.imm
                    t = x & 0xffffffff
                    if m[0] == 'j' or m.startswith('loop') or m == 'call':
                        if v <= t < end:
                            k = 'short ' if i.size == 2 else 'near ptr ' if m != 'call' and abs(t - p) < 120 else ''
                            ops.append(k + lab(t))
                        else:
                            s = names.get(t) or symbol(t)
                            if t not in names:
                                ext[s] = 'near'
                            ops.append(s)
                    elif i.size >= 5 and x > 0x12000 and (t in xbe.ROWS or listing.is_data(t)) and m in ('mov', 'push', 'cmp', 'add'):
                        s = symbol(t)
                        ext.setdefault(s, 'near' if t in xbe.ROWS else 'byte')
                        ops.append('offset ' + s)
                    else:
                        if x < 0 and op.size == 4 and x < -128:
                            x &= 0xffffffff
                        ops.append(num(x))
                elif op.type == X86_OP_MEM:
                    b = op.mem
                    parts = []
                    if b.base:
                        parts.append(i.reg_name(b.base))
                    if b.index:
                        parts.append(i.reg_name(b.index) + (f'*{b.scale}' if b.scale > 1 else ''))
                    d = b.disp
                    t = d & 0xffffffff
                    seg = i.reg_name(b.segment) + ':' if b.segment else ''
                    pre = f'{SIZE.get(op.size, "dword")} ptr ' if m not in ('lea',) else ''
                    if t in tab:
                        ops.append(pre + f'T_{t:x}[{"+".join(parts)}]')
                    elif t >= 0x12000 and listing.is_data(t) or t in xbe.ROWS and not parts:
                        s = symbol(t)
                        ext.setdefault(s, 'byte')
                        ops.append(pre + s + (f'[{"+".join(parts)}]' if parts else ''))
                    else:
                        z = ' + '.join(parts)
                        if d or not parts:
                            z += (' + ' if d >= 0 else ' - ') * bool(parts) + num(abs(d))
                        ops.append(pre + seg + f'[{z}]')
            if m[0] == 'f' and len(i.operands) == 1 and i.operands[0].type == X86_OP_REG and m.replace('p', '') in ('fadd', 'fmul', 'fsub', 'fsubr', 'fdiv', 'fdivr'):
                ops = ['st', ops[0]] if i.bytes[0] == 0xd8 else [ops[0], 'st']
            if m == 'fxch':
                ops = ops[-1:]
            if m in ('punpcklwd', 'punpcklbw', 'punpckldq') and ops[0].startswith('mm'):
                ops[1] = ops[1].replace('qword ptr', 'dword ptr') if ops[1].startswith('qword') else ops[1].replace('dword ptr', 'qword ptr')
            if m.startswith('prefetch'):
                ops = [o.replace('dword ptr ', 'byte ptr ') for o in ops]
            body.append(f'\t{m} {", ".join(ops)}'.rstrip())
        for t, es in tab.items():
            body.append(f'T_{t:x}\tdd ' + ', '.join(lab(e) for e in es))
        body.append(f'{nm}\tendp')
    head = [f'; {title}', '', '\t.686', '\t.xmm', '\t.model flat', '\toption scoped', '']
    head += [f'\textern {s}:{k}' for s, k in sorted(ext.items())]
    head += ['', "_TEXT\tsegment para public 'CODE'"]
    return '\n'.join(head + [l for l in body if l != ''] + ['_TEXT\tends', '\tend', ''])


if __name__ == '__main__':
    out, vas = sys.argv[1], [int(x, 16) for x in sys.argv[2:]]
    if os.path.exists(out):
        sys.exit('exists already')
    open(out, 'w').write(draft(vas, 'draft of ' + ' '.join(f'{v:x}' for v in vas)))
