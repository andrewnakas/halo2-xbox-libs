#!/usr/bin/env python3
"""wholelink: links all libraries of this tree in one image and compares it with the original: each function, each reference, each variable.
It needs what ./xl needs (README.md, "Build and check"): the executable, the compiler with its linker, and capstone.
  python docs/wholelink.py                 what differs, how many variables nothing defines, and a table of the libraries
  python docs/wholelink.py vars LIB...     the variables only, those of these libraries (folders of src/) one by one: address, size, state, name, files
The first run compiles everything and takes about a minute, later ones 10 to 30 seconds. It writes to build/wholelink/ only; the image is never run.

./xl compares each source alone and believes the names in it. Here the linker joins them, so a name that is written in two ways, or that
nothing defines, comes to light. What the tree does not define (the game, the kernel, missing variables) lies in a stand-in: one empty section
in which every name has its address in the original less a constant, so that references to it can be compared as well.
A declaration with the comment `left out on purpose: a key` is counted apart. What `initializers` does not define
belongs to the game, or is an object that a function there constructs.
"""
import bisect, collections, concurrent.futures, csv, hashlib, json, os, re, struct, sys, time
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'tools'))
import image as xbe, cc, coff, layout, listing, ltcg, xl
from referee import Referee, base_name
OUT = os.path.join(xbe.ROOT, 'build', 'wholelink')
LOW, HIGH, FAR = 0x10000, 0x700000, 0x100000      # the original lies between LOW and HIGH; names without an address follow, FAR apart
ON_PURPOSE = re.compile(r'^[^/\n]*\b(g_\w+)\b[^/\n]*//[^\n]*left out on purpose: ([^\n]*)', re.M)
MADE_BY_COMPILER = ('??_C@', '??_R', '__real@', '__CT', '__TI', '$', '_$S', '?$S', '.')      # texts, numbers, records for exceptions, "is it set up"
# error: None if equal; behind: how many bytes without a name follow it in the original, if they are not all 0 (is the variable too short?)
Variable = collections.namedtuple('Variable', 'address size name library files error behind')


def rel(path):
    return os.path.relpath(path, xbe.ROOT)


def read(path):
    return open(path, encoding='utf-8', errors='replace').read()


class Tree:
    """the sources with their objects. A library with link-time code generation has a main source that lists the others (`// @with`)"""

    def __init__(self):
        self.text, self.main, self.object, self.names = {}, {}, {}, {}
        paths = xl.sources()
        inside = {os.path.normpath(os.path.join(os.path.dirname(p), f)) for p in paths for f in re.findall(r'^\s*#\s*include\s*"([^"]+\.(?:c|cpp))"', read(p), re.M)}
        for p in paths:
            t = read(p)
            if re.search(r'^\s*//\s*@ltcg\b', t, re.M):
                for f in [p] + [os.path.join(os.path.dirname(p), f) for f in ltcg.WITH.findall(t)]:
                    self.main[rel(f)] = rel(p)
        for r in sorted({rel(p) for p in paths if p not in inside} | set(self.main)):
            self.text[r] = read(r)
        os.makedirs(os.path.join(OUT, 'obj'), exist_ok=True)
        self.compiled = 0
        with concurrent.futures.ThreadPoolExecutor(6) as pool:
            for r, o, message in pool.map(self.compile, self.text):
                if o is None:
                    sys.exit(f'{r} does not compile: {message[:600]}')
                self.object[r] = o
        self.source = {os.path.basename(o).lower(): r for r, o in self.object.items()}
        for r, m in self.main.items():      # the marks of the main source count for all of them
            if m != r:
                self.text[r] = self.text[m] + '\n' + self.text[r]
        self.referee = {r: Referee(None, t) for r, t in self.text.items()}
        self.referee[None] = Referee(None, '')
        self.plain = [r for r in self.text if r not in self.main]
        for r in self.plain:
            self.referee[r].o = coff.Obj(open(self.object[r], 'rb').read())

    def compile(self, r):
        path, t = os.path.join(xbe.ROOT, r), self.text[r]
        if r in self.main:
            if not cc.FL.search(t[:3000]):
                t = '// @flags ' + ' '.join(cc.flags_of(self.text[self.main[r]])) + '\n' + t
            return (r, *ltcg.compiled(path, t, () if '/GL-' in cc.flags_of(t) else ('/GL',)))
        used = {}
        xl.source_key(path, used)
        key = hashlib.sha1(repr(sorted(used.items())).encode()).hexdigest()
        o = os.path.join(OUT, 'obj', r[4:].replace('/', '__') + '.obj')
        if os.path.exists(o) and os.path.exists(o + '.key') and read(o + '.key') == key:
            return r, o, ''
        message = cc.compile_file(path, o)
        if not os.path.exists(o):
            return r, None, message
        self.compiled += 1
        open(o + '.key', 'w').write(key)
        return r, o, message

    def sizes(self, r, names):
        """{name: sizeof} as the compiler says; kept beside the object"""
        f = self.object[r] + '.sizes'
        if os.path.exists(f) and os.path.getmtime(f) >= os.path.getmtime(self.object[r]):
            old = json.load(open(f))
            if old['names'] == names:
                return old['sizes']
        got, _ = layout.ask(r, [f'sizeof({n})' for n in names], False)
        json.dump(dict(names=names, sizes={names[k]: z for k, z in got.items()}), open(f, 'w'))
        return {names[k]: z for k, z in got.items()}

    def address(self, name, r):
        """the place of a name in the original, as the marks of the source `r` or its own address say"""
        return self.referee[r].address(name)

    def order(self):
        """the objects in link order. Ordinary xapilib objects come first, then the other ordinary objects.
        Each link-time group begins with its main object and follows the @with list."""
        out = sorted(self.plain, key=lambda r: (not r.startswith('src/xapilib/'), r))
        for m in sorted(set(self.main.values())):
            out += [m] + [rel(os.path.join(os.path.dirname(m), f)) for f in ltcg.WITH.findall(self.text[m])]
        return [self.object[r] for r in out]


def symbols(tree):
    """public names of the ordinary objects: defined {name: [(source, symbol)]}, asked for {name: [source]}"""
    defined, asked = collections.defaultdict(list), collections.defaultdict(list)
    for r in tree.plain:
        for y in tree.referee[r].o.syms.values():
            if y['cls'] == 2:
                if y['sec'] == 0 and y['value'] == 0:
                    asked[y['name']].append(r)
                else:
                    defined[y['name']].append((r, y))
    return defined, asked


def stand_in(places):
    """an entry, a stand-in section and four bytes of thread storage. Use offsets from LOW for addresses, starting at HIGH for unknowns. Numbers are absolute."""
    strings, table = b'', []

    def symbol(name, value, section, kind):
        nonlocal strings
        b = name.encode('latin1')
        table.append((b.ljust(8, b'\0') if len(b) <= 8 else struct.pack('<II', 0, len(strings) + 4)) + struct.pack('<IhHBB', value, section, kind, 2, 0))
        if len(b) > 8:
            strings += b + b'\0'
    symbol('_xl_entry', 0, 1, 0x20)
    symbol('_original_start', 0, 2, 0)
    end = HIGH
    for name, a in sorted(places.items(), key=lambda x: (x[1] or 0, x[0])):
        if name in ('__except_list', '__fltused') or a is not None and a < LOW:      # numbers, not places
            symbol(name, a or 0, -1, 0)
            continue
        if a is None:
            a, end = end, end + FAR
        symbol(name, a - LOW, 2, 0)
    head = lambda name, size, at, flags: name.ljust(8, b'\0') + struct.pack('<IIIIIIHHI', 0, 0, size, at, 0, 0, 0, 0, flags)
    code = 20 + 3 * 40
    return (struct.pack('<HHIIIHH', 0x14c, 3, 0, code + 20, len(table), 0, 0) + head(b'.text', 16, code, 0x60500020) +
            head(b'.stand', end + FAR - LOW, 0, 0xC0D00080) + head(b'.tls', 4, code + 16, 0xC0300040) +      # four bytes begin each thread's block
            b'\xc3' + b'\xcc' * 15 + b'\0' * 4 + b''.join(table) + struct.pack('<I', len(strings) + 4) + strings)


def link(tree, defined, asked):
    """the linked image and a map from unresolved names to original addresses or None"""
    where = lambda *f: os.path.join(OUT, *f)
    places = {n: next((a for a in (tree.address(n, r) for r in l) if a is not None), None) for n, l in asked.items() if n not in defined}
    open(where('objects.rsp'), 'w').write(''.join(f'"{cc.win(o)}"\n' for o in tree.order()))
    for _ in range(3):      # what link-time code asks for is known only after a link
        open(where('stand_in.obj'), 'wb').write(stand_in(places))
        for f in ('all.exe', 'all.map'):
            if os.path.exists(where(f)):
                os.remove(where(f))
        log = ltcg.run('link', ['/LTCG', '/NODEFAULTLIB', '/ENTRY:xl_entry', '/SUBSYSTEM:CONSOLE', '/FIXED:NO', '/OPT:NOREF,NOICF', '/FORCE',
                                '/MAP:' + cc.win(where('all.map')), '/OUT:' + cc.win(where('all.exe')), '@' + cc.win(where('objects.rsp')),
                                cc.win(where('stand_in.obj'))], OUT)
        more = {a or b for a, b in ltcg.UNRES.findall(log)} - set(places)
        if not more:
            break
        for n in more:
            places[n] = next((a for a in (tree.address(n, r) for r in [None, *tree.main]) if a is not None), None)
    if not os.path.exists(where('all.exe')):
        sys.exit('the link failed:\n' + log[-1500:])
    return Image(where('all.exe'), where('all.map'), tree), places


class Image(ltcg.Image):
    """the linked image; a symbol is a pair (name, source), because the marks of the source say where it belongs"""

    def __init__(self, exe, mapfile, tree):
        super().__init__(exe, mapfile)
        self.at, self.all = collections.defaultdict(list), []
        # variables of C without a value are "common": the map does not say which source they are from
        common = {y['name']: r for r in tree.plain for y in tree.referee[r].o.syms.values() if y['cls'] == 2 and y['sec'] == 0 and y['value']}
        for l in open(mapfile, encoding='latin1'):
            m = re.match(r'\s*([0-9a-f]{4}):[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{8}) (.) . *(\S*)', l)
            if m and m[1] != '0000':
                y, a = (m[2], common.get(m[2]) if m[5] == '<common>' else tree.source.get(re.split(r'[:\\]', m[5])[-1].lower())), int(m[3], 16)
                self.all.append((y, a, m[4] == 'f'))
                self.at[a].append(y)
        self.add_statics(tree)
        self.sorted = sorted(self.at)
        self.start = next(a for (n, _), a, _ in self.all if n == '_original_start')

    def add_statics(self, tree):
        """the map does not have the static variables; where they are is found from the code and the data that refer to them"""
        places = {y: a for y, a, _ in self.all}
        for r in tree.plain:
            o = tree.referee[r].o
            for s in o.secs:
                start = next((places[y['name'], r] - y['value'] for y in s['syms'] if (y['name'], r) in places), None)
                for at, k, kind in s['rel'] if start else ():
                    y = o.syms[k]
                    if kind == 6 and y['cls'] == 3 and y['sec'] > 0 and not o.secs[y['sec'] - 1]['ch'] & 0x20 and not y['name'].startswith(('$', '.')):
                        a = struct.unpack('<I', self.rd(start + at, 4))[0] - struct.unpack_from('<I', s['data'], at)[0]
                        if (y['name'], r) not in self.at[a]:
                            self.at[a].append((y['name'], r))


class Check(ltcg.LtcgReferee):
    """compares code and data of the image with the original. A reference is right if its symbol belongs to the place that the original
    refers to, or if there is the same text, number or table"""

    def __init__(self, image, tree):
        self.i, self.tree, self.stubs, self.credit = image, tree, set(), set()
        self.ours_of, self.theirs_of, self.open, self.pieces = {}, {}, set(), {}

    def address(self, y):
        return self.tree.address(*y) if y[1] else None

    def beside(self, ours, theirs):
        """a table is also addressed in front of its start, if its index begins above 0, and at or behind its end: then the reference is right if a
        symbol near it, or the last one in front of it, has the same distance from its place in the original"""
        last = bisect.bisect_left(self.i.sorted, ours) - 1
        near = self.i.sorted[bisect.bisect_left(self.i.sorted, ours - 0x400):bisect.bisect_right(self.i.sorted, ours + 0x400)]
        return any(self.address(y) == theirs + a - ours for a in near + self.i.sorted[max(last, 0):last + 1] for y in self.i.at[a])

    def target(self, ours, theirs, size_hint=4, depth=0):
        """None if our reference leads to the same thing as the original's, else what is wrong"""
        a = ours - self.i.start
        if 0 <= a < HIGH - LOW:
            return None if a + LOW == theirs or self.beside(ours, theirs) else f'refers to {a + LOW:06x}, the original to {theirs:06x}'
        if ours < LOW or theirs < LOW:
            return None if ours == theirs else f'number {ours:x}, in the original {theirs:x}'
        if self.beside(ours, theirs):
            return None
        y, offset = self.where(ours)
        v = self.address(y) if y else None
        if v is not None and v + offset == theirs:
            return None
        if theirs in xbe.ROWS and (v is None or offset):      # a piece of code that has no name of its own, such as those for exceptions
            if (ours, theirs) not in self.pieces:
                if (ours, theirs) in self.open:
                    return None
                self.open.add((ours, theirs))
                self.pieces[ours, theirs] = self.function(dict(name=y), ours, theirs)
            e = self.pieces[ours, theirs]
            return e and f'piece {theirs:06x}: {e[1][:150]}'
        if y and offset == 0 and y[0].startswith('??_C@'):
            w = 2 if y[0].startswith('??_C@_1') else 1
            a, b, k = self.i.rd(ours, 1024), xbe.rd(theirs, 1024), 0
            while k < 1024 and any(a[k:k + w]):
                k += w
            return None if a[:k + w] == b[:k + w] else 'another text'
        if y and offset == 0 and y[0].startswith('__real@'):      # the linker keeps one of equal numbers, the original has some of them twice
            w = len(y[0]) // 2 - 3
            return None if self.i.rd(ours, w) == xbe.rd(theirs, w) else f'another number than {y[0]}'
        if v is not None and offset == 0:
            return f'{y[0]} is not the target; the original refers to {listing.name_of(theirs) or f"{theirs:06x}"}'
        if self.i.rd(ours, 4) == xbe.rd(theirs, 4) == b'\x20\x05\x93\x19':      # how VC marks the table of a function with exceptions
            return self.clean_ups(ours, theirs, depth)
        same = self.i.rd(ours, size_hint) == xbe.rd(theirs, size_hint)
        if self.ours_of.setdefault(theirs, ours) != ours and not same or self.theirs_of.setdefault(ours, theirs) != theirs:
            return f'one variable for {self.theirs_of.get(ours, theirs):06x} and {theirs:06x}'      # one without a public name
        return None if same else super().target(ours, theirs, size_hint, depth)

    def clean_ups(self, ours, theirs, depth):
        """compares the numbers of states and try blocks, then the states and targets in the cleanup list"""
        a, b = struct.unpack('<7I', self.i.rd(ours, 28)), struct.unpack('<7I', xbe.rd(theirs, 28))
        if (a[1], a[3]) != (b[1], b[3]):
            return 'another table of exceptions'
        for k in range(0, 8 * a[1], 8):
            (state, ours_do), (state2, theirs_do) = struct.unpack('<iI', self.i.rd(a[2] + k, 8)), struct.unpack('<iI', xbe.rd(b[2] + k, 8))
            if state != state2 or bool(ours_do) != bool(theirs_do) or ours_do and self.target(ours_do, theirs_do, 4, depth + 1):
                return 'another list of clean-ups'
        return None


def functions(check):
    """({address: (error or None, name, source)} of the library functions in the image, addresses of their pieces that are equal)"""
    found = collections.defaultdict(set)
    for (n, r), a, _ in check.i.all:
        v = check.address((n, r))
        if v in xbe.ROWS and xbe.ROWS[v]['status'] != 'matched' and not n.startswith('__imp_'):
            found[v].add((n, r, a))
    out, pieces = {}, set()
    for v, copies in found.items():      # the compiler puts some functions into several objects: one of them has to be the original's
        for n, r, a in sorted(copies):
            e = check.function(dict(name=n), a, v)
            if v not in out or e is None:
                out[v] = (e, n, r)
            if e is None:
                length, row = check.size(a), xbe.ROWS[v]
                if length > row['n']:      # rows inside or behind it, such as its __finally blocks
                    xbe.ROWS[v] = dict(row, n=length)
                    if check.function(dict(name=n), a, v) is None:
                        pieces |= {w for w in xbe.ORDER if v < w and w + xbe.ROWS[w]['n'] <= v + length}
                    xbe.ROWS[v] = row
                break
    return out, pieces | {theirs for (_, theirs), e in check.pieces.items() if e is None}


def is_variable(name, a):
    """a known address at or above LOW outside the listed functions, excluding import names"""
    if a is None or a < LOW or name.startswith('__imp_'):
        return False
    k = bisect.bisect_right(xbe.ORDER, a) - 1
    return k < 0 or a >= xbe.ORDER[k] + xbe.ROWS[xbe.ORDER[k]]['n']


def variables(check, defined, asked, places):
    """(variables that a source defines, variables that nothing defines, names of defined ones without an address)"""
    tree, image = check.tree, check.i
    in_image = {y: a for y, a, code in image.all if not code}
    here, out, unplaced = [], [], []      # here: name, source, size, and either the place in the image or, for a static, section and offset
    for r in tree.plain:
        o = tree.referee[r].o
        for s in o.secs:
            if not s['ch'] & 0x20 and not s['name'].startswith(('.debug', '.drectve', '.tls')):
                for y, end in zip(s['syms'], [z['value'] for z in s['syms'][1:]] + [s['size']]):
                    if y['cls'] == 3 and '$' not in y['name'] and y['name'] != s['name']:      # not one for the section itself, such as LIST$A
                        here.append((y['name'], r, end - y['value'], None, s, y['value']))
                    elif (y['name'], r) in in_image:      # of equal copies the linker keeps one
                        here.append((y['name'], r, end - y['value'], in_image[y['name'], r], None, 0))
        here += [(y['name'], r, y['value'], in_image[y['name'], r], None, 0) for y in o.syms.values()
                 if y['cls'] == 2 and y['sec'] == 0 and y['value'] and (y['name'], r) in in_image]
    here += [(n, r, image.sorted[bisect.bisect_right(image.sorted, a)] - a, a, None, 0) for (n, r), a in in_image.items() if r in tree.main]
    here = [(tree.address(x[0], x[1]), *x) for x in here if not x[0].startswith(MADE_BY_COMPILER)]
    missing = {n: a for n, a in places.items() if is_variable(n, a)}
    known = sorted(set(xbe.ORDER) | set(missing.values()) | {x[0] for x in here if x[0]})
    ends = [v + n for _, v, n, *_ in xbe.SECS]
    room = lambda a: min(q for q in known[bisect.bisect_right(known, a):][:1] + ends if q > a) - a      # up to the next name or the section's end
    # Ask for sizeof if the space is too short or trailing zeros disagree. Skip assembly and names without a base name.
    doubtful = collections.defaultdict(list)
    for a, n, r, size, ours_at, s, start in here:
        end = (s['data'][start:start + size] if s else image.rd(ours_at, size))[-15:]
        zeros = len(end) - len(end.rstrip(b'\0'))
        if a and (size > room(a) or any(xbe.rd(a + size - zeros, zeros))) and base_name(n) and not r.endswith('.asm'):
            doubtful[r].append(base_name(n))
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        exact = dict(zip(doubtful, pool.map(lambda r: tree.sizes(r, doubtful[r]), doubtful)))
    for a, n, r, size, ours_at, s, start in here:
        if a is None:
            unplaced.append((n, r))
            continue
        size = exact.get(r, {}).get(base_name(n), size)
        errors = [f'{size} bytes reach {size - room(a)} into the next variable'] if size > room(a) else []
        ours = s['data'][start:start + size] if s else image.rd(ours_at, size)
        if s:
            R = tree.referee[r]
            R.placed, wrong = {s['i']: a - start}, []
            R.section(s, a - start, start, start + size, 0, wrong, n)
            errors += [w[1] for w in wrong]
        else:
            owners = sorted({q for q, y in defined.get(n, ()) if y['sec'] > 0 and not tree.referee[q].o.secs[y['sec'] - 1]['ch'] & 0x1000})
            if len(owners) > 1:
                errors.append('defined in ' + ' and in '.join(owners))
            theirs, k = xbe.rd(a, size), 0
            while k < size:
                if ours_at + k in image.rel:
                    e = check.target(*(struct.unpack_from('<I', b, k)[0] for b in (ours, theirs)))
                    errors += [f'+{k:x}: {e}'] if e else []
                    k += 4
                else:
                    errors += [f'byte +{k:x} differs'] if ours[k] != theirs[k] else []
                    k += 1
        behind = room(a) - size if any(xbe.rd(a + size, room(a) - size)) else 0
        out.append(Variable(a, size, n, r.split('/')[1], (r,), '; '.join(errors[:2]) + (f' and {len(errors) - 2} more' if len(errors) > 2 else '') or None, behind))
    none = []
    for n, a in missing.items():
        word = re.compile(rf'\b{re.escape(base_name(n) or n)}\b')
        files = asked.get(n) or [r for r in tree.main if word.search(tree.text[r])] or sorted(set(tree.main.values()))[:1]
        library = collections.Counter(f.split('/')[1] for f in files).most_common(1)[0][0]
        none.append(Variable(a, room(a), n, library, tuple(files), 'nothing defines it', 0))
    return sorted(out), sorted(none), sorted(unplaced)


def on_purpose():
    """{name: what it is} of the variables that a comment beside the declaration leaves out"""
    out = {}
    for top in ('include', 'src'):
        for d, _, files in os.walk(os.path.join(xbe.ROOT, top)):
            for f in files:
                if f.endswith(('.h', '.c', '.cpp', '.asm', '.inc')):
                    out.update(ON_PURPOSE.findall(read(os.path.join(d, f))))
    return out


def report_functions(check, defined, places):
    results, pieces = functions(check)
    wanted = [v for v in xbe.ORDER if xbe.ROWS[v]['status'] != 'matched']
    wrong = [v for v in results if results[v][0]]
    others = {int(q[0], 16) for q in csv.reader(open(xl.STATUS)) if not q[3].startswith('src/')} - set(results) - pieces
    lost = [v for v in wanted if v not in results and v not in pieces and v not in others]
    print(f'functions: {len(wanted)} in the libraries; {len(results)} in the image, {len(results) - len(wrong)} equal with every reference; '
          f'{len(pieces - set(results))} pieces of them, equal; {len(others)} come from the sources of the game; missing {len(lost)}')
    for v in sorted(wrong):
        print(f'  {v:06x} {results[v][1]} ({results[v][2]}): {results[v][0][1][:200]}')
    for v in lost:
        print(f'  {v:06x} {listing.name_of(v)}: nowhere in the image')

    at = collections.defaultdict(set)
    for n, l in defined.items():
        for r, _ in l:
            at[check.tree.address(n, r)].add(n)
    double = sorted((a, n) for n, a in places.items() if a is not None and a >= LOW and at.get(a))
    if double:
        print(f'asked for under another name than the one that is defined: {len(double)}')
        for a, n in double:
            print(f'  {a:06x} {n}, defined as {", ".join(sorted(at[a])[:3])}')


def report_variables(check, defined, asked, places, show):
    ours, none, unplaced = variables(check, defined, asked, places)
    skip = on_purpose()
    reason = lambda v: skip.get(base_name(v.name) or v.name)
    bad = [v for v in ours if v.error]
    print(f'variables: {len(ours)} defined, {len(ours) - len(bad)} of them equal; nothing defines {len(none)}, {sum(1 for v in none if reason(v))} of them on purpose')
    for v in bad:
        print(f'  {v.address:06x} {v.name} ({v.files[0]}): {v.error}')
    if unplaced:
        print(f'defined without an address (config/globals.csv), so not compared: {len(unplaced)}')
        for n, r in unplaced:
            print(f'  {n} ({r})')
    for lib in show:
        print(f'-- {lib}: address, bytes (up to the next name if nothing defines it), state, name, files')
        for v in sorted(x for x in ours + none if x.library == lib):
            state = v.error if v in none else 'differs' if v.error else 'equal'
            state = f'left out: {reason(v)}' if reason(v) else state + ('' if any(xbe.rd(v.address, 4)) or v not in none else ', begins with 0') + (f', {v.behind} bytes without a name behind it' if v.behind else '')
            print(f'  {v.address:06x} {v.size:6} {state}: {v.name}  {" ".join(f.split("/", 1)[1] for f in v.files)}')
    print(f'{"library":15}{"variables":>10}{"equal":>9}{"differ":>9}{"missing":>9}{"begin with 0":>14}{"left out":>10}')
    rows = [(lib, [v for v in ours if lib in (v.library, 'all')], [v for v in none if lib in (v.library, 'all')])
            for lib in sorted({v.library for v in ours + none}) + ['all']]
    for lib, a, b in rows:
        m = [v for v in b if not reason(v)]
        print(f'{lib:15}{len(a) + len(b):10}{sum(1 for v in a if not v.error):9}{sum(1 for v in a if v.error):9}{len(m):9}'
              f'{sum(1 for v in m if not any(xbe.rd(v.address, 4))):14}{len(b) - len(m):10}')
    return ours, none


def run(all_functions=True, show=()):
    """links, compares, prints; returns the variables (defined, missing)"""
    os.chdir(xbe.ROOT)
    start = time.time()
    tree = Tree()
    defined, asked = symbols(tree)
    image, places = link(tree, defined, asked)
    check = Check(image, tree)
    print(f'{len(tree.object)} objects ({tree.compiled} compiled now) in one image, {time.time() - start:.0f} s')
    xl.tell_assembler(tree.text)
    if all_functions:
        report_functions(check, defined, places)
    return report_variables(check, defined, asked, places, show)


if __name__ == '__main__':
    if sys.argv[1:] and (sys.argv[1] != 'vars' or not sys.argv[2:]):
        sys.exit(__doc__)
    run(not sys.argv[1:], sys.argv[2:])
