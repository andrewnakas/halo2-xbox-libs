"""qdsrc.py - lane JR: source handling for qd.py (function extraction, variant copies, edits, crossover, lint).
Pure text work, no builds."""
import difflib, hashlib, re

KEYW = {'if', 'for', 'while', 'return', 'sizeof', 'switch', 'else', 'do', 'case', 'break', 'continue', 'goto',
        '__declspec', '__stdcall', '__cdecl', '__fastcall', '__thiscall'}


def norm_va(va):
    return va.lower().replace('0x', '').lstrip('0')


class Fn:
    """The target function inside its file: lines[m] = marker, sig = lines[m+1:o], body = lines[o:e+1] ('{'..'}')."""

    def __init__(self, text, va):
        self.text = text
        self.lines = text.split('\n')
        L = self.lines
        va = norm_va(va)
        self.m = next(n for n, l in enumerate(L) if re.match(r'\s*//\s*@retail\s+0x0*%s\b' % va, l, re.I))
        j = self.m + 1
        while L[j].strip() != '{' and not L[j].rstrip().endswith('{'):
            j += 1
        if L[j].strip() == '{':
            self.sig = L[self.m + 1:j]
            o = j
        else:
            raise SystemExit('signature with { on the same line: not supported')
        k = o + 1
        while L[k] != '}':
            k += 1
        self.o, self.e = o, k
        self.body = L[o + 1:k]               # inside the braces
        sig = ' '.join(self.sig)
        best = None
        for mm in re.finditer(r'((?:[A-Za-z_]\w*::)*)(~?[A-Za-z_]\w*)\s*\(', sig):
            if mm.group(2) in KEYW:
                continue
            best = mm
            break
        if best is None:
            raise SystemExit('cannot find the function name in: ' + sig)
        self.qual = best.group(1)[:-2] if best.group(1) else ''
        self.name = best.group(2)
        self.member = bool(self.qual)

    def with_body(self, body):
        """whole file text with the target's body replaced"""
        return '\n'.join(self.lines[:self.o + 1] + body + self.lines[self.e:])

    def copy(self, body, q):
        """(lines) a renamed copy `<name>__q<q>` of the function with this body (marker left out)."""
        sig = '\n'.join(self.sig)
        for kw in ('static', 'inline', '__forceinline', 'PRIVATE'):
            sig = re.sub(r'(?<![\w:])%s\s+' % kw, '', sig)
        pre = []
        if self.member:
            cls = 'qd_q%d' % q
            pat = re.compile(r'%s::%s\s*\(' % (re.escape(self.qual), re.escape(self.name)))
            decl = pat.sub(self.name + '(', sig, count=1).strip()
            decl = re.sub(r'\s*\n\s*', ' ', decl)
            pre = ['struct %s : %s { %s; };' % (cls, self.qual, decl)]
            sig = pat.sub('%s::%s(' % (cls, self.name), sig, count=1)
        else:
            sig = re.sub(r'\b%s\s*\(' % re.escape(self.name), '%s__q%d(' % (self.name, q), sig, count=1)
        return pre + sig.split('\n') + ['{'] + body + ['}']


def sha(s):
    return hashlib.sha1(s.encode() if isinstance(s, str) else s).hexdigest()[:16]


# ------------------------------------------------------------------ edits / crossover
def hunks(a, b):
    return [o for o in difflib.SequenceMatcher(None, a, b, autojunk=False).get_opcodes() if o[0] != 'equal']


def apply_hunks(a, hs):
    """hs: list of (i1, i2, newlines) against a, non-overlapping, any order"""
    out, ia = [], 0
    for i1, i2, nl in sorted(hs, key=lambda h: (h[0], h[1])):
        if i1 < ia:
            return None
        out += a[ia:i1] + list(nl)
        ia = i2
    return out + a[ia:]


def crossover(start, A, B, r):
    """apply the edit sets (line hunks vs start) of A and B together; overlapping hunks: one side wins (random)."""
    ha = [(i1, i2, A[j1:j2]) for _, i1, i2, j1, j2 in hunks(start, A)]
    hb = [(i1, i2, B[j1:j2]) for _, i1, i2, j1, j2 in hunks(start, B)]
    if not ha or not hb:
        return None
    first, second = (ha, hb) if r.random() < 0.5 else (hb, ha)
    keep = list(first)
    for h in second:
        # overlap test on [i1, i2] (pure inserts i1 == i2 overlap anything touching that point)
        if any(not (h[1] < k[0] or k[1] < h[0]) for k in keep):
            continue
        keep.append(h)
    # optionally drop a random subset of the union (keeps pieces that matter, loses passengers)
    if len(keep) > 2 and r.random() < 0.3:
        keep = [k for k in keep if r.random() < 0.8] or keep[:1]
    return apply_hunks(start, keep)


# ------------------------------------------------------------------ lint (banned forms in lines that are new vs start)
DECL_RE = re.compile(r'^\s*(?:const\s+)?(?:unsigned\s+|signed\s+)?[A-Za-z_]\w*(?:\s*\*+\s*(?:const\s+)?|\s+)(?:const\s+)?'
                     r'([A-Za-z_]\w*)\s*(?:=\s*(.+))?;\s*(?://.*)?$')
NOTDECL = {'return', 'else', 'goto', 'delete', 'case', 'break', 'continue', 'throw', 'new'}


def strip_comments(l):
    return re.sub(r'//.*', '', l)


def decls(body):
    out = []
    for n, l in enumerate(body):
        m = DECL_RE.match(strip_comments(l).rstrip())
        if not m:
            continue
        ty = strip_comments(l).strip().split()[0]
        if ty in NOTDECL or ty in KEYW:
            continue
        out.append((n, m.group(1), m.group(2)))
    return out


def lint(start, body, start_text_all=''):
    """None when legal, else the reason. Checks only forms that are new against start."""
    new = [strip_comments(l) for l in body if l not in set(start)]
    nt = '\n'.join(new)
    for bad, why in ((r'\bvolatile\b', 'volatile'), (r'noinline', 'noinline'), (r'^\s*#\s*pragma', 'pragma in body'),
                     (r'\(void\)\s*[A-Za-z_(*]', '(void) read'), (r'__assume', '__assume'),
                     (r'\bif\s*\(\s*(?:0|1|true|false)\s*\)', 'constant test'),
                     (r'\bwhile\s*\(\s*(?:0|false)\s*\)', 'constant loop')):
        if re.search(bad, nt, re.M):
            return why
    code = [strip_comments(l) for l in body]
    alltext = '\n'.join(code)
    # unused locals / never-read locals (declared new in this variant)
    for n, name, init in decls(body):
        if body[n] in set(start):
            continue
        uses = len(re.findall(r'\b%s\b' % re.escape(name), alltext))
        if uses <= 1:
            return 'unused local ' + name
        # read at least once: an occurrence that is not the left side of a plain assignment
        reads = 0
        for k, l in enumerate(code):
            for mm in re.finditer(r'\b%s\b' % re.escape(name), l):
                if k == n and init is None:
                    continue
                if k == n:
                    continue
                rest = l[mm.end():]
                if re.match(r'\s*=(?!=)', rest) and not re.search(r'[\[.]|->', l[:mm.start()][-3:]):
                    continue
                reads += 1
        if reads == 0:
            return 'never-read local ' + name
        # never-read initialiser: initialised, then plainly reassigned at the SAME indent before any read
        if init is not None:
            ind = len(body[n]) - len(body[n].lstrip())
            for k in range(n + 1, len(code)):
                l = code[k]
                if not re.search(r'\b%s\b' % re.escape(name), l):
                    if len(body[k]) - len(body[k].lstrip()) < ind and body[k].strip():
                        break
                    continue
                li = len(body[k]) - len(body[k].lstrip())
                if li == ind and re.match(r'^\s*%s\s*=(?!=)' % re.escape(name), l) and \
                        not re.search(r'\b%s\b' % re.escape(name), l.split('=', 1)[1]):
                    return 'never-read initialiser ' + name
                break
    # identical if/else arms (new)
    for n, l in enumerate(body):
        if l in set(start):
            continue
        t = l.strip()
        if re.match(r'^if\s*\(', t) and n + 1 < len(body) and body[n + 1].strip() == '{':
            e1 = block_end(body, n + 1)
            if e1 and e1 + 2 < len(body) and body[e1 + 1].strip() == 'else' and body[e1 + 2].strip() == '{':
                e2 = block_end(body, e1 + 2)
                if e2 and [x.strip() for x in body[n + 2:e1]] == [x.strip() for x in body[e1 + 3:e2]]:
                    return 'identical arms'
    for m in re.finditer(r'\?\s*([^:;?]+?)\s*:\s*([^;?]+?)\s*[;)]', nt):
        if m.group(1).strip() == m.group(2).strip():
            return 'identical ternary arms'
    # redundant test: the same condition directly nested
    conds = [(n, re.match(r'^\s*if\s*\((.*)\)\s*$', strip_comments(l))) for n, l in enumerate(body)]
    for n, m in conds:
        if not m or body[n] in set(start):
            continue
        c = m.group(1).strip()
        for k in range(max(0, n - 6), n):
            m2 = conds[k][1]
            if m2 and m2.group(1).strip() == c and len(body[k]) - len(body[k].lstrip()) < len(body[n]) - len(body[n].lstrip()):
                return 'redundant nested test'
    # pointer copy kept only to shape a lookup: new `T *p = ATOM;` (plain global/member copy)
    for l in new:
        if re.match(r'^\s*[A-Za-z_]\w*\s*\*+\s*(?:const\s+)?[A-Za-z_]\w*\s*=\s*g_\w+\s*;', l):
            return 'pointer copy of a global'
    return None


def block_end(b, n):
    d = 0
    for k in range(n, len(b)):
        t = strip_comments(b[k])
        d += t.count('{') - t.count('}')
        if d == 0:
            return k
    return None
