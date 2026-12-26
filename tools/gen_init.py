"""Writes the straight-line start-up and exit functions (0x3762e0..0x379c50): copies of constants, constructors, atexit calls."""
import struct, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import image as xbe, listing
LO, HI = 0x3762e0, 0x379c4a
HAND = {0x378500}
rows = [v for v in xbe.ORDER if LO <= v < HI and xbe.ROWS[v]['owner'] != 'eh' and v not in HAND]
fl, ptr, objs, meth, fn, body, skipped = set(), set(), {}, set(), set(), [], []


def lit(a):
    f = struct.unpack('<f', xbe.rd(a, 4))[0]
    s = f'{f:.9g}'
    if '.' not in s and 'e' not in s:
        s += '.0'
    return s + 'f'


def arg(x):
    x &= 0xffffffff
    s = xbe.sec_of(x)
    if x in xbe.ROWS:
        fn.add(x)
        return f'(long)function_{x:06x}'
    if x >= 0x411520 and s:
        ptr.add(x)
        return f'(long)&data_{x:06x}'
    x = x - (1 << 32) if x >> 31 else x
    return str(x) if abs(x) < 1024 else hex(x)


def lift(v):
    L, _ = listing.ins(v)
    st, regs, out, x0 = [], {}, [], None
    for k, i in enumerate(L):
        o = i.operands
        m = i.mnemonic
        mem = lambda q: q.type == 3 and not q.mem.base and not q.mem.index
        A = lambda q: q.mem.disp & 0xffffffff
        if m == 'ret':
            return out if not i.operands else None
        if m == 'push' and o[0].type == 2:
            st.append(arg(o[0].imm))
        elif m == 'push' and o[0].type == 1 and i.reg_name(o[0].reg) in regs:
            st.append(regs[i.reg_name(o[0].reg)])
        elif m == 'mov' and o[0].type == 1 and o[1].type == 2:
            regs[i.reg_name(o[0].reg)] = ('imm', o[1].imm & 0xffffffff)
        elif m == 'mov' and o[0].type == 1 and mem(o[1]) and o[1].size == 4:
            ptr.add(A(o[1]))
            regs[i.reg_name(o[0].reg)] = f'data_{A(o[1]):06x}'
        elif m == 'mov' and mem(o[0]) and o[1].type == 1 and isinstance(regs.get(i.reg_name(o[1].reg)), str):
            ptr.add(A(o[0]))
            out.append(f'data_{A(o[0]):06x} = {regs[i.reg_name(o[1].reg)]};')
        elif m == 'mov' and mem(o[0]) and o[1].type == 2 and o[0].size == 4:
            ptr.add(A(o[0]))
            out.append(f'data_{A(o[0]):06x} = {arg(o[1].imm)};')
        elif m == 'movss' and o[0].type == 1 and mem(o[1]):
            a = A(o[1])
            if xbe.sec_of(a) == '.rdata':
                regs[i.reg_name(o[0].reg)] = lit(a)
            else:
                fl.add(a)
                regs[i.reg_name(o[0].reg)] = f'data_{a:06x}'
        elif m == 'mulss' and mem(o[1]) and xbe.sec_of(A(o[1])) == '.rdata':
            regs[i.reg_name(o[0].reg)] += f' * {lit(A(o[1]))}'
        elif m == 'mulss' and mem(o[1]) and xbe.sec_of(A(o[1])) != '.rdata':
            fl.add(A(o[1]))
            regs[i.reg_name(o[0].reg)] += f' * data_{A(o[1]):06x}'
        elif m == 'movss' and mem(o[0]):
            fl.add(A(o[0]))
            out.append(f'data_{A(o[0]):06x} = {regs[i.reg_name(o[1].reg)]};')
        elif m in ('call', 'jmp') and o[0].type == 2 and xbe.ROWS.get(o[0].imm):
            t = o[0].imm
            nm = listing.name_of(t)
            if nm in ('_atexit', '__atexit'):
                a = st.pop()
                out.append(f'atexit((void (__cdecl *)()){a.replace("(long)", "")});')
                if m == 'jmp':
                    return out
                continue
            if not nm.startswith('function_'):
                return None
            c = regs.get('ecx')
            pop = xbe.ROWS[t]
            s = listing.sig(t)
            n = int(s[1:].split()[0]) // 4 if s.startswith('p') else 0
            if isinstance(c, tuple) and n == len(st):
                objs.setdefault(c[1], None)
                meth.add((t, n))
                out.append(f'((s_object *)&data_{c[1]:06x})->{nm}({", ".join(reversed(st))});')
                st = []
                regs.pop('ecx')
                ptr.add(c[1])
            else:
                return None
            if m == 'jmp':
                return out
        elif m == 'pop' and i.op_str == 'ecx' and L[k - 1].mnemonic == 'call':
            pass
        else:
            return None
    return None


for v in rows:
    r = lift(v)
    if r is None:
        skipped.append(v)
        continue
    body.append((v, r))
fl -= ptr & set()
both = fl & ptr
for a in both:
    ptr.discard(a)
with open(os.path.join(xbe.ROOT, 'src', 'initializers', '3762e0.cpp'), 'w') as f:
    f.write('// Start-up and exit code of file-scope objects and constants, one function each as the compiler emits them: constants that\n'
            '// headers define in every source file, constructor calls with their exit registrations, destructor calls.\n'
            '// Written by tools/gen_init.py from the retail code.\n// @flags /O2 /arch:SSE\n'
            'extern "C" int __cdecl atexit(void (__cdecl *function)());\n\nstruct s_object\n{\n')
    for t, n in sorted(meth):
        f.write(f'\tvoid function_{t:06x}({", ".join(["long"] * n)});\n')
    f.write('};\n\n')
    for a in sorted(fl):
        f.write(f'extern float data_{a:06x};\n')
    for a in sorted(ptr):
        f.write(f'extern long data_{a:06x};\n')
    names = {v for v, _ in body}
    for t in sorted(fn | names):
        f.write(f'void function_{t:06x}();\n')
    f.write('\n')
    for v, r in body:
        f.write(f'void function_{v:06x}()\n{{\n' + ''.join(f'\t{x}\n' for x in r) + '}\n\n')
print(len(body), 'written, skipped', len(skipped), ' '.join(f'{v:x}' for v in skipped))
