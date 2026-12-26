"""Sources whose library was built with link-time code generation (`// @ltcg` in the source): compile with /GL, link a small
image with stand-ins for everything outside, and compare the functions of that image with retail.

`// @with FILE` lines add further sources to the link (their functions give and take register conventions).
Functions that code of another library or the game calls keep their standard convention (a stand-in object takes their address);
`// @free 0xVA` undoes that for one function, `// @nopin` for all, `// @pin NAME` asks for it. `// @taken`: only functions whose
address retail itself takes keep it (callers outside count as LTCG code of the same link, which is what the game is)."""
import os, re, struct, subprocess, sys, tempfile, shutil
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import image as xbe, cc, listing
from referee import symbols_in, Referee, base_name, SUFFIX, BYNAME

WITH = re.compile(r'^\s*//\s*@with\s+(\S+)', re.M)
PIN = re.compile(r'^\s*//\s*@pin\s+(\S+)', re.M)
FREE = re.compile(r'^\s*//\s*@free\s+0x([0-9a-f]+)', re.M)
UNRES = re.compile(r'unresolved external symbol (?:".*?" \((\S+)\)|(\S+))')
STEP = 0x20000


TAKE = re.compile(rb'(?:\x68|[\xb8-\xbf]|\xc7[\x40-\x47].|\xc7\x44\x24.|\xc7[\x00-\x03\x06\x07]|\xc7\x05....|\xc7[\x80-\x87]....)$', re.S)


def taken(va, cache={}):
    """does retail take the address of this function (a pointer in data, or an immediate of push/mov)?"""
    import json
    f = os.path.join(xbe.ROOT, 'build', 'taken.json')
    if not cache and os.path.exists(f):
        cache.update({int(k): v for k, v in json.load(open(f)).items()})
    if va in cache:
        return cache[va]
    r = _taken(va, cache)
    json.dump(cache, open(f'{f}.{os.getpid()}', 'w'))
    os.replace(f'{f}.{os.getpid()}', f)
    return r


def _taken(va, cache):
    if va not in cache:
        cache[va] = False
        p, w = -1, struct.pack('<I', va)
        while not cache[va]:
            p = xbe.D.find(w, p + 1)
            if p < 0:
                break
            for nm, a, vs, ro, rs in xbe.SECS:
                if ro <= p < ro + min(vs, rs) and nm != '.XTLID':
                    k = a + p - ro
                    import bisect
                    i = bisect.bisect_right(xbe.ORDER, k) - 1
                    f = xbe.ORDER[i] if i >= 0 else None
                    code = f is not None and k < f + xbe.ROWS[f]['n']
                    cache[va] = bool(TAKE.search(xbe.D[p - 8:p])) if code else k % 4 == 0
    return cache[va]


def stub_obj(funcs, datas, pins):
    """a COFF object: code stubs, far apart zero data, and a table that takes the pins' addresses"""
    names = [(n, 1, 16 * k) for k, n in enumerate(funcs)] + [(n, 2, STEP * k + 0x8000) for k, n in enumerate(datas)]
    code = b''.join(b'\xc3' + b'\xcc' * 15 for _ in funcs) or b'\xc3'
    bss = STEP * (len(datas) + 1)
    table = b'\0' * 4 * max(1, len(pins))
    strtab, syms = b'', []

    def sym(name, value, sec, typ, cls=2):
        nonlocal strtab
        if len(name) <= 8:
            f = name.encode('latin1').ljust(8, b'\0')
        else:
            f = struct.pack('<II', 0, len(strtab) + 4)
            strtab += name.encode('latin1') + b'\0'
        syms.append(f + struct.pack('<IhHBB', value & 0xffffffff, sec, typ, cls, 0))
    for n, s, v in names:
        sym(n, v, s, 0x20 if s == 1 else 0)
    first_pin = len(syms)
    for n in pins:
        sym(n, 0, 0, 0x20)
    sym('_xl_pins', 0, 3, 0)
    ptr = 20 + 40 * 3
    c0 = ptr
    t0 = c0 + len(code)
    r0 = t0 + len(table)
    s0 = r0 + 10 * len(pins)
    head = struct.pack('<HHIIIHH', 0x14c, 3, 0, s0, len(syms), 0, 0)
    h = lambda nm, size, raw, rel, nrel, ch: nm.ljust(8, b'\0') + struct.pack('<IIIIIIHHI', 0, 0, size, raw, rel, 0, nrel, 0, ch)
    head += h(b'.text', len(code), c0, 0, 0, 0x60500020)
    head += h(b'.bss', bss, 0, 0, 0, 0xC0500080)
    head += h(b'.data', len(table), t0, r0 if pins else 0, len(pins), 0xC0300040)
    rel = b''.join(struct.pack('<IIH', 4 * k, first_pin + k, 6) for k in range(len(pins)))
    return head + code + table + rel + b''.join(syms) + struct.pack('<I', len(strtab) + 4) + strtab


def run(tool, args, cwd):
    with open(os.path.join(cwd, tool + '.log'), 'w+b') as log:
        subprocess.run(['wine', os.path.join(cc.BIN, tool + '.exe'), '/nologo', *args], env=cc.env(), stdout=log, stderr=subprocess.STDOUT,
                       stdin=subprocess.DEVNULL, timeout=300, cwd=cwd)
        log.seek(0)
        return log.read().decode('latin1').replace('\r', '')


class Image:
    """the linked image, with its symbols and base relocations"""

    def __init__(self, exe, mapfile):
        d = self.d = open(exe, 'rb').read()
        pe = struct.unpack_from('<I', d, 0x3c)[0]
        n, opt = struct.unpack_from('<H', d, pe + 6)[0], struct.unpack_from('<H', d, pe + 20)[0]
        self.base = struct.unpack_from('<I', d, pe + 24 + 28)[0]
        self.secs = []
        for i in range(n):
            o = pe + 24 + opt + 40 * i
            vs, va, rs, ro = struct.unpack_from('<IIII', d, o + 8)
            self.secs.append((d[o:o + 8].rstrip(b'\0').decode(), va + self.base, vs, ro, rs))
        self.rel = set()
        for nm, va, vs, ro, rs in self.secs:
            if nm == '.reloc':
                p = ro
                while p < ro + min(rs, vs) - 7:
                    page, size = struct.unpack_from('<II', d, p)
                    if size < 8:
                        break
                    for k in range(p + 8, p + size, 2):
                        e = struct.unpack_from('<H', d, k)[0]
                        if e >> 12 == 3:
                            self.rel.add(self.base + page + (e & 0xfff))
                    p += size
        self.sym = {}
        self.at = {}
        for l in open(mapfile, encoding='latin1'):
            m = re.match(r'\s*[0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{8})\s', l)
            if m:
                self.sym.setdefault(m[1], int(m[2], 16))
                self.at.setdefault(int(m[2], 16), []).append(m[1])
        self.sorted = sorted(self.at)

    def rd(self, va, n):
        for nm, a, vs, ro, rs in self.secs:
            if a <= va < a + vs:
                o = va - a
                b = self.d[ro + o:ro + max(o, min(rs, o + n))]
                return b + b'\0' * (n - len(b))
        return b''


def includes(text, seen):
    """the text of every header of ours that a source includes"""
    for m in re.finditer(r'^\s*#\s*include\s+["<]([^">]+)[">]', text, re.M):
        p = os.path.join(xbe.ROOT, 'include', m[1])
        if p not in seen and os.path.exists(p):
            seen[p] = open(p, encoding='utf-8', errors='replace').read()
            includes(seen[p], seen)
    return seen


def compiled(path, text, flags):
    """the object of a source, kept in build/obj_gl until the source, a header or the flags change: (object or None, messages)"""
    import hashlib
    key = hashlib.sha1(repr((text, sorted(includes(text, {}).items()), flags)).encode()).hexdigest()
    d = os.path.join(xbe.ROOT, 'build', 'obj_gl')
    os.makedirs(d, exist_ok=True)
    o = os.path.join(d, f'{key}.obj')
    if os.path.exists(o):
        os.utime(o)
        return o, open(o + '.txt').read() if os.path.exists(o + '.txt') else ''
    t = os.path.join(d, f'{key}.{os.getpid()}.obj')
    m = cc.compile_file(path, t, flags, text)
    if not os.path.exists(t):
        return None, m
    if m:
        open(o + '.txt', 'w').write(m)
    os.replace(t, o)
    if len(os.listdir(d)) > 4000:
        for f in sorted((os.path.join(d, f) for f in os.listdir(d)), key=os.path.getmtime)[:2000]:
            os.remove(f)
    return o, m


def build(path, text, tmp):
    """returns (Image, stub names, messages)"""
    import concurrent.futures, json
    msgs, objs = [], []
    pins = PIN.findall(text)
    files = [path] + [os.path.join(os.path.dirname(path), f) for f in WITH.findall(text)]
    jobs = []
    for k, f in enumerate(files):
        t = text if not k else open(f, encoding='utf-8', errors='replace').read()
        if k:
            pins += PIN.findall(t)
        if not cc.FL.search(t[:3000]):
            t = '// @flags ' + ' '.join(cc.flags_of(text)) + '\n' + t
        jobs.append((f, t, () if '/GL-' in cc.flags_of(t) else ('/GL',)))
    with concurrent.futures.ThreadPoolExecutor(3) as ex:
        for o, m in ex.map(lambda j: compiled(*j), jobs):
            if o is None:
                return None, None, m
            if m:
                msgs.append(m)
            objs.append(o)
    exe, mp = os.path.join(tmp, 'x.exe'), os.path.join(tmp, 'x.map')
    base = ['/LTCG', '/NODEFAULTLIB', '/ENTRY:xl_entry', '/SUBSYSTEM:CONSOLE', '/MAP:' + cc.win(mp), '/FIXED:NO', '/OPT:NOREF,NOICF',
            '/FORCE:UNRESOLVED', '/OUT:' + cc.win(exe)]
    funcs, datas = ['_xl_entry'], []
    # the names that the last link of this source left open and the functions it pinned: usually right, which saves two links
    sf = os.path.join(xbe.ROOT, 'build', 'obj_gl', 'state_' + re.sub(r'\W', '_', os.path.relpath(path, xbe.ROOT)) + '.json')
    try:
        old = json.load(open(sf))
    except Exception:
        old = None
    asked = list(pins)
    if old:
        funcs, datas, pins = old[0], old[1], asked + [n for n in old[2] if n not in asked]
    outside = {}
    for round_ in range(4):
        st = os.path.join(tmp, 'stub.obj')
        open(st, 'wb').write(stub_obj(funcs, datas, pins))
        for f in (exe, mp):
            if os.path.exists(f):
                os.remove(f)
        out = run('link', base + ['/INCLUDE:_xl_pins'] + [cc.win(o) for o in objs] + [cc.win(st)], tmp)
        if old and ('LNK2005' in out or not os.path.exists(mp)):  # a name of the last link is now a function of ours
            old, funcs, datas, pins = None, ['_xl_entry'], [], list(asked)
            continue
        miss = []
        for a, b in UNRES.findall(out):
            n = a or b
            if n not in miss and n not in funcs and n not in datas:
                miss.append(n)
        if old and any(n in pins for n in miss):  # a pinned function is gone
            old, funcs, datas, pins = None, ['_xl_entry'], [], list(asked)
            continue
        if os.path.exists(mp) and '@nopin' not in text:  # functions that code of another owner calls keep the standard convention
            R = Referee.__new__(Referee)
            R.local, R.lenient = symbols_in(text), False
            free = set(FREE.findall(text))
            now = list(asked)
            for l in open(mp, encoding='latin1'):
                m = re.match(r'\s*[0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{8}) f', l)
                if m and m[1] not in funcs and m[1] not in now:
                    v = R.address(m[1])
                    if v in xbe.ROWS and f'{v:x}' not in free and (taken(v) if '@taken' in text else
                                                                   any(xbe.ROWS[c]['owner'] != xbe.ROWS[v]['owner'] for c in listing.callers(v))):
                        now.append(m[1])
            if set(now) != set(pins):
                pins = now
                miss = miss or [None]
        if not miss:
            break
        for n in filter(None, miss):
            data = n.startswith('__imp_') or '@@3' in n or '@@2' in n or re.match(r'_\w*data_[0-9a-f]{5,6}$', n) or n.startswith('??_7')
            (datas if data else funcs).append(n)
    if not os.path.exists(exe) or not os.path.exists(mp):
        return None, None, out[:3000]
    try:
        t = f'{sf}.{os.getpid()}'
        json.dump([funcs, datas, pins], open(t, 'w'))
        os.replace(t, sf)
    except OSError:
        pass
    return Image(exe, mp), set(funcs) | set(datas), '\n'.join(msgs)


class LtcgReferee:
    def __init__(self, img, text, stubs):
        self.i = img
        self.stubs = stubs
        self.local = symbols_in(text)
        self.credit = set()
        self.R = Referee.__new__(Referee)
        self.R.local, self.R.lenient = self.local, False

    def address(self, name):
        return self.R.address(name)

    def where(self, a):
        """image address -> (symbol, offset)"""
        import bisect
        k = bisect.bisect_right(self.i.sorted, a) - 1
        if k < 0:
            # data symbols stand in the middle of their stand-in block, so a negative offset is possible
            return None, 0
        b = self.i.sorted[k]
        if k + 1 < len(self.i.sorted):
            nx = self.i.sorted[k + 1]
            if any(n in self.stubs for n in self.i.at[nx]) and nx - a <= 0x8000 and a - b >= 0x8000:
                return self.i.at[nx][0], a - nx
        return self.i.at[b][0], a - b

    def functions(self):
        out = {}
        for n, a in self.i.sym.items():
            if n in self.stubs:
                continue
            v = self.address(n)
            if v in xbe.ROWS and v not in out:
                out[v] = (n, a)
        return out

    def beside(self, ours, theirs):
        """a table that is indexed with a number that starts at K is addressed K entries before its start: the same distance from a symbol whose
        retail address is known"""
        import bisect
        k = bisect.bisect_right(self.i.sorted, ours)
        while k < len(self.i.sorted) and self.i.sorted[k] - ours <= 0x400:
            a = self.i.sorted[k]
            if any(self.address(n) == theirs + a - ours for n in self.i.at[a]):
                return True
            k += 1
        return False

    def target(self, ours, theirs, size_hint=4, depth=0):
        n, o = self.where(ours)
        if n is not None:
            v = self.address(n)
            if v is not None:
                if v + o == theirs or self.beside(ours, theirs):
                    return None
                return f'{n}+{o:x} is not the target; retail refers to {listing.name_of(theirs) or "data_%06x" % theirs}'
        a, b = self.i.rd(ours, 64), xbe.rd(theirs, 64)
        z = a.find(b'\0')
        need = max(size_hint, z + 1 if z >= 4 and listing.printable(a[:z]) else 0)
        if self.beside(ours, theirs):
            return None
        ok = bool(a)
        for k in range(0, need, 4):
            if ours + k in self.i.rel:  # a pointer in the data: follow it
                x, y = struct.unpack_from('<I', a, k)[0], struct.unpack_from('<I', b, k)[0]
                if depth > 3 or self.target(x, y, 4, depth + 1):
                    ok = False
            elif a[k:min(k + 4, need)] != b[k:min(k + 4, need)]:
                ok = False
        if ok:
            return None
        return f'{n}+{o:x} ({a[:need].hex()}) differs from retail\'s data_{theirs:06x} ({b[:need].hex()})'

    def relocs(self, a, n, va):
        """(offset, kind, our target, retail's target)"""
        ours, theirs = self.i.rd(a, n), xbe.rd(va, n)
        out = []
        k = 0
        for r in range(a, a + n - 3):
            if r in self.i.rel:
                out.append((r - a, 'abs', struct.unpack_from('<I', ours, r - a)[0], struct.unpack_from('<I', theirs, r - a)[0]))
        table = {o for o, kind, x, t in out if a <= x < a + n}
        while k < n:
            if k in table:  # a jump table, which stands behind the code
                break
            i = next(listing.MD.disasm(ours[k:k + 16], a + k, 1), None)
            if i is None:
                k += 1
                continue
            if (i.mnemonic in ('call', 'jmp') or i.mnemonic[0] == 'j') and i.size >= 5 and i.operands[0].type == 2:
                t = i.operands[0].imm & 0xffffffff
                if not a <= t < a + n:
                    q = k + i.size - 4
                    out.append((q, 'rel', t, (va + k + i.size + struct.unpack_from('<i', theirs, q)[0]) & 0xffffffff))
            k += i.size
        return out

    def widths(self, a, n):
        """how many bytes the instruction at each absolute operand reads there"""
        out, k, code = {}, 0, self.i.rd(a, n)
        while k < n:
            i = next(listing.MD.disasm(code[k:k + 16], a + k, 1), None)
            if i is None:
                k += 1
                continue
            for op in i.operands:
                if op.type == 3 and i.disp_offset and a + k + i.disp_offset in self.i.rel:
                    out[k + i.disp_offset] = op.size
            k += i.size
        return out

    def size(self, a):
        import bisect
        k = bisect.bisect_right(self.i.sorted, a)
        e = self.i.sorted[k] if k < len(self.i.sorted) else a + 0x1000
        b = self.i.rd(a, e - a)
        n = len(b)
        while n and b[n - 1] == 0xcc:
            n -= 1
        return n

    def function(self, y, a, va):
        n = xbe.ROWS[va]['n']
        ours, theirs = self.i.rd(a, n), xbe.rd(va, n)
        m = self.size(a)
        rel = self.relocs(a, n, va)
        mask = {q for o, *_ in rel for q in range(o, o + 4)}
        bad = [k for k in range(n) if k not in mask and ours[k:k + 1] != theirs[k:k + 1]]
        if bad:
            return ('bytes' if m == n else 'size'), f'code: bytes differ at +{bad[0]:x} ({len(bad)} bytes)' + (f'; {m} bytes, retail {n}' if m != n else '')
        errs = []
        width = self.widths(a, n)
        for o, kind, x, t in rel:
            if a <= x < a + n and va <= t < va + n:
                if x - a != t - va:
                    errs.append(f'+{o:x}: label')
                continue
            e = self.target(x, t, width.get(o, 4))
            if e:
                errs.append(f'+{o:x}: {e}')
        return ('targets', '; '.join(errs[:6])) if errs else None

    def constant(self, name, x, off, va, cache={}):
        """the name of retail's copy of a float constant"""
        q = re.match(r'__real@((?:\w{8}){1,2})$', name or '')
        if not q:
            return None
        if q[1] not in cache:
            w = bytes.fromhex(q[1])[::-1]
            cache[q[1]] = next((f'data_{p:06x}' for p in range(0x45db00, 0x45de00, 4) if xbe.rd(p, len(w)) == w), None)
        return cache[q[1]]

    def lines(self, y, a, va):
        """our code as listing lines"""
        n = max(self.size(a), 1)
        rel = {o: x for o, k, x, t in self.relocs(a, n, va) if k == 'abs'}
        L = []
        k = 0
        code = self.i.rd(a, n)
        while k < n:
            i = next(listing.MD.disasm(code[k:k + 16], a + k, 1), None)
            if i is None:
                L.append((k, 'db', code[k:k + 1].hex(), None))
                k += 1
                continue
            op, lab = i.op_str, None
            rs = [o for o in rel if k <= o < k + i.size]
            for r in rs:
                x = rel[r]
                if a <= x < a + n:
                    nm = f'@{x - a:x}'
                else:
                    s, o = self.where(x)
                    v = self.address(s) if s else None
                    if v is not None:
                        nm = listing.name_of(v + o) or f'data_{v + o:06x}'
                        if nm.startswith('data_') and xbe.sec_of(v + o) not in listing.DATA_SECS and (r == k + i.size - 4 and i.op_str.endswith(' 0x%x' % x) or
                                                                                                   re.search(r'\[e\w\w[^\]]*0x%x\]' % x, op)):
                            nm = f'0x{v + o:x}'  # as the listing of retail shows it
                    else:
                        nm = self.constant(s, x, r - k, va) or f'data_{x:06x}'
                op = re.sub(r'0x%x(?![0-9a-f])' % x, nm, op)
            if rs:
                pass
            elif i.mnemonic[0] == 'j' or i.mnemonic in ('call',) or i.mnemonic.startswith('loop'):
                if i.operands and i.operands[0].type == 2:
                    t = i.operands[0].imm & 0xffffffff
                    if a <= t < a + n and i.mnemonic != 'call':
                        lab, op = t - a, 'L'
                    else:
                        s, o = self.where(t)
                        v = self.address(s) if s else None
                        op = (listing.name_of(v) if v is not None else None) or str(s)
            L.append((k, i.mnemonic, op, lab))
            k += i.size
        return L
