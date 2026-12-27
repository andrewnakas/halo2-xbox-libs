"""Compare compiled functions with the retail bytes: every byte, and every relocation's target.

A symbol's retail address comes from, in this order:
  1. `// @symbol <decorated name> 0x<va>` lines in the source (or an included header of this tree),
  2. config/names.csv and the names of config/functions_upstream.csv,
  3. an address suffix in the name itself: function_3b0670, data_48480c, get_state_3b0670,
  4. `// @retail 0x<va>` above the function's definition, anywhere in src/ (the form of halo2-decompiled), and config/globals.csv for
     global variables. Members count with their class, so two classes may both have a `release`.
Constants the compiler makes (strings, floats, tables, unwind data) are compared by content.
"""
import os, re, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import image as xbe, coff, listing

SYM = re.compile(r'^\s*(?://|/\*)\s*@symbol\s+(\S+)\s+0x([0-9a-fA-F]+)', re.M)
INC = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.M)
SUFFIX = re.compile(r'_([0-9a-f]{5,6})$')
BYNAME = {}
for _v, _n in listing.NAMES.items():
    BYNAME.setdefault(_n, _v)
for _v, _n in xbe.IMPORTS.items():
    BYNAME[xbe.import_symbol(_n)] = _v
RETAIL = re.compile(r'^[ \t]*// @retail 0x([0-9a-fA-F]+)[ \t]*\r?\n((?:[ \t]*//[^\n]*\n)*)([^\n]*)', re.M)
DECL = re.compile(r'((?:\w+::)?\w+)\s*\((?!\s*\*)')


def marked():
    """name (Class::name for a member) -> address, from the @retail lines and config/globals.csv"""
    d = {}
    for top, _, fs in os.walk(os.path.join(xbe.ROOT, 'src')):
        for f in fs:
            if f.endswith(('.c', '.cpp')) and not f.startswith('w_'):
                x = open(os.path.join(top, f), encoding='utf-8', errors='replace').read()
                if '@retail' not in x:
                    continue
                for m in RETAIL.finditer(x):
                    n = DECL.search(m[3])
                    a = int(m[1], 16)
                    if not n:
                        sys.exit(f'{f}: no function below // @retail 0x{a:x}')
                    if d.setdefault(n[1], a) != a:
                        sys.exit(f'{f}: {n[1]} stands for 0x{d[n[1]]:x} and 0x{a:x}; give one of them another name')
    at = {}
    for n, a in d.items():
        if at.setdefault(a, n) != n:
            sys.exit(f'// @retail 0x{a:x} stands above {at[a]} and above {n}')
    p = os.path.join(xbe.ROOT, 'config', 'globals.csv')
    if os.path.exists(p):
        for l in open(p).read().splitlines()[1:]:
            a, n = l.split(',')[:2]
            if d.setdefault(n, int(a, 16)) != int(a, 16):
                sys.exit(f'config/globals.csv: {n} has two addresses')
    return d


MARKED = marked()
for _n, _v in MARKED.items():
    if _v in xbe.ROWS:
        listing.NAMES.setdefault(_v, _n)


def full_name(n):
    """Class::name of a decorated member, the plain name of anything else"""
    m = re.match(r'\?(\w+)@(\w+)@@', n)
    return f'{m[2]}::{m[1]}' if m else base_name(n)


ABS = {'__except_list': 0, '__fltused': None}


def symbols_in(text, seen=None):
    seen = seen if seen is not None else set()
    d = {m[1]: int(m[2], 16) for m in SYM.finditer(text)}
    for m in INC.finditer(text):
        p = os.path.join(xbe.ROOT, 'include', m[1].replace('\\', '/'))
        if p not in seen and os.path.exists(p):
            seen.add(p)
            d.update(symbols_in(open(p, encoding='utf-8', errors='replace').read(), seen))
    return d


def base_name(n):
    if n.startswith(('__ehhandler$', '__unwindfunclet$', '__catch$', '$')):
        return None
    if n.startswith('?'):
        if n.startswith('??'):
            return None
        return n[1:].split('@')[0]
    if n.startswith('@'):
        return n[1:].split('@')[0]
    if n.startswith('_'):
        return n[1:].split('@')[0]
    return n


class Referee:
    def __init__(self, obj, text, lenient=False):
        self.o = obj
        self.lenient = lenient   # unknown symbols take the address they are first seen at (for foreign sources)
        self.bound = {}
        self.local = symbols_in(text)
        self.placed = {}      # section index -> retail base assumed for it
        self.credit = set()   # retail ranges verified beside the functions themselves

    def address(self, name):
        if name in self.local:
            return self.local[name]
        if name in BYNAME:
            return BYNAME[name]
        b = None if self.lenient else base_name(name)
        if b and b in self.local:
            return self.local[b]
        if b:
            m = SUFFIX.search(b)
            if m:
                return int(m[1], 16)
            if b in BYNAME:
                return BYNAME[b]
            return MARKED.get(full_name(name))
        return None

    def section(self, s, base, lo, hi, depth, errs, where):
        """compare bytes lo..hi of section s with retail at base+lo.."""
        theirs = xbe.rd(base + lo, hi - lo)
        ours = s['data'][lo:hi]
        mask = set()
        rel = [r for r in s['rel'] if lo <= r[0] < hi]
        for off, _, typ in rel:
            mask.update(range(off - lo, off - lo + 4))
        bad = [k + lo for k in range(hi - lo) if k not in mask and (k >= len(theirs) or ours[k] != theirs[k])]
        if bad:
            errs.append((bad[0], f'{where}: bytes differ at +{bad[0]:x} ({len(bad)} bytes)'))
            return False
        ok = True
        for off, si, typ in rel:
            y = self.o.syms[si]
            add = struct.unpack_from('<I', s['data'], off)[0]
            val = struct.unpack_from('<I', theirs, off - lo)[0]
            if typ == 0x14:
                tgt = (val + base + off + 4 - add) & 0xffffffff
            elif typ in (6,):
                tgt = (val - add) & 0xffffffff
            else:
                continue
            if not self.target(y, tgt, add, s, base, depth, errs, f'+{off:x}'):
                ok = False
        return ok

    def target(self, y, tgt, add, s, base, depth, errs, where):
        n = y['name']
        if y['sec'] == s['i']:
            if (base + y['value']) & 0xffffffff == tgt:
                return True
            errs.append((0, f'{where}: label {n} stands elsewhere'))
            return False
        if n in ABS or y['sec'] == -1:
            if ABS.get(n, 0) in (None, tgt) or y['value'] == tgt:
                return True
        a = self.address(n)
        if a is None and self.lenient and (y['sec'] == 0 or (y['typ'] >> 4) == 2 and self.o.secs[y['sec'] - 1]['name'] == '.text'):
            a = self.bound.setdefault(n, tgt)
        if a is not None:
            if a == tgt:
                return True
            errs.append((0, f'{where}: {n} is not the target; retail refers to {listing.name_of(tgt) or "data_%06x" % tgt}'))
            return False
        if y['sec'] > 0:
            t = self.o.secs[y['sec'] - 1]
            code = t['ch'] & 0x20
            if code and not t['name'].startswith('.text$x') and not n.startswith(('$', '__ehhandler', '__unwindfunclet', '__catch')) and not (y['typ'] == 0 and y['cls'] == 3):
                if not re.match(r'^(_\$E\d+|\$E\d+)$', n):
                    errs.append((0, f'{where}: {n} was not inlined and has no address in its name; retail calls {listing.name_of(tgt) or hex(tgt)} here'))
                    return False
            b = (tgt - y['value']) & 0xffffffff
            if self.placed.get(t['i']) == b:
                return True
            if depth > 6:
                return True
            comdat = t['ch'] & 0x1000
            if comdat or code or t['name'].startswith('.xdata'):
                lo, hi = 0, t['size']
            else:
                lo = y['value']
                nx = [z['value'] for z in t['syms'] if z['value'] > lo]
                hi = min(nx) if nx else t['size']
                if t['bss']:
                    if self.lenient:
                        return self.bound.setdefault(n, tgt) == tgt
                    errs.append((0, f'{where}: uninitialised {n} needs an address (retail: data_{tgt:06x})'))
                    return False
            e2 = []
            old = dict(self.placed)
            self.placed[t['i']] = b
            while hi > lo and code and t['data'][hi - 1] in (0xcc, 0x90):
                hi -= 1
            if self.section(t, b, lo, hi, depth + 1, e2, n):
                if code:
                    self.credit.add((b + lo, b + hi))
                return True
            self.placed = old
            errs.append((0, f'{where}: {n} differs from retail\'s data_{tgt:06x} ({e2[0][1] if e2 else ""})'))
            return False
        errs.append((0, f'{where}: {n} has no known address; retail refers to {listing.name_of(tgt) or "data_%06x" % tgt}'))
        return False

    def function(self, y, s, va):
        """None if equal to retail, else (kind, text)"""
        n = xbe.ROWS[va]['n']
        ends = [z['value'] for z in s['syms'] if (z['typ'] >> 4) == 2 and z['value'] > y['value']]
        hi = min(ends) if ends else s['size']
        d = s['data']
        lo = y['value']
        while hi - lo > n and d[hi - 1] in (0xcc, 0x90):
            hi -= 1
        if hi - lo < n:
            return 'size', f'{hi - lo} bytes, retail {n}'
        errs = []
        self.placed[s['i']] = va - lo
        if self.section(s, va - lo, lo, hi, 0, errs, 'code'):
            if hi - lo > n:  # a function whose inner blocks have rows of their own
                self.credit.add((va, va + hi - lo))
            return None
        if hi - lo != n and any(e[1].startswith('code') for e in errs):
            return 'size', f'{hi - lo} bytes, retail {n}'
        kind = 'bytes' if any(e[1].startswith('code') for e in errs) else 'targets'
        return kind, '; '.join(e[1] for e in errs[:6])
