#!/usr/bin/env python3
"""resort: moves functions into files by subject.
  resort.py PLAN OUTDIR      PLAN has lines `file.cpp: 408940 409c12-40a04a ... | what the file holds`; a range means all functions from..to
Declarations between functions go with the next function of their old file; declarations used in several new files are repeated there.
Writes the new files to OUTDIR only: check them with xl.py, then replace the old ones."""
import glob, os, re, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def chunks(t):
    """[(address or None, text)], split at blank lines outside of braces"""
    out, cur, d = [], [], 0
    for l in t.split('\n'):
        c = re.sub(r"//.*|'.'|\"(\\.|[^\"])*\"", '', l)
        if not l.strip() and d == 0:
            if cur:
                out.append('\n'.join(cur))
            cur = []
            continue
        cur.append(l)
        d += c.count('{') - c.count('}')
    if cur:
        out.append('\n'.join(cur))
    r = []
    for x in out:
        m = re.search(r'^(?=[A-Za-z_])(?!return|typedef|struct|union|class|enum)[^;\n#=]*?\b\w+_([0-9a-f]{6})\([^;{}]*\)[^;{}]*\n\{', x, re.M)
        k = re.search(r'^// @retail 0x([0-9a-f]+)$', x, re.M)
        r.append((int((k or m)[1], 16) if k or m else None, x))
    return r


def names(x):
    """what a declaration declares"""
    c = re.sub(r'//.*', '', x)
    s = set(re.findall(r'^\s*#define (\w+)', c, re.M)) | set(re.findall(r'\b(?:struct|union|class)\s+(\w+)\s*(?:\{|:|//|\n)', x))
    s |= set(re.findall(r'\b(\w+)\s*\([^;{}]*\)\s*;', c)) | set(re.findall(r'\b(\w+)(?:\[[^\]]*\])*\s*;', c)) if not s else set()
    s |= set(re.findall(r'\b(?:inline|__forceinline)\b[^;{(]*?\b(\w+)\s*\(', c)) | set(re.findall(r'\(\s*__\w+\s*\*(\w+)\)', c))
    return s


def main(plan, outdir):
    lib = os.path.splitext(os.path.basename(plan))[0]
    F, D, order = {}, [], []
    for p in sorted(glob.glob(f'{ROOT}/src/{lib}/*.cpp')):
        t = open(p).read()
        for a, x in chunks(t):
            if a:
                F.setdefault(a, []).append((x, p))
            elif not re.match(r'// (?!@symbol|-)[^\n]*(\n//[^\n]*)*\n#include', x) and '#include "xl.h"' not in x and not re.fullmatch(r'// ----.*', x):
                D.append((x, p, names(x)))
    used = set()
    os.makedirs(outdir, exist_ok=True)
    files = []
    for l in open(plan):
        l = l.split('#')[0].strip()
        if not l:
            continue
        f, rest = l.split(':', 1)
        what, note = rest.split('|')
        A = []
        for w in what.split():
            lo, _, hi = w.partition('-')
            lo, hi = int(lo, 16), int(hi or lo, 16)
            A += [a for a in sorted(F) if lo <= a <= hi and a not in used and a not in A] if hi != lo else [lo]
        used |= set(A)
        files.append((f, note.strip(), A))
    for a in sorted(set(F) - used):
        print(f'not in the plan: {a:06x}')
    for f, note, A in files:
        body, src = [], set()
        for a in A:
            x, p = F[a][0]
            body.append(x)
            src.add(p)
        text = '\n\n'.join(body)
        have, put, need = set(), [], set(re.findall(r'\w+', text))
        while True:   # declarations that are needed, and what these need
            more = [k for k, (x, p, n) in enumerate(D) if k not in put and (p in src) and n & need]
            if not more:
                break
            put += more
            for k in more:
                need |= set(re.findall(r'\w+', D[k][0]))
        head = []
        for k in sorted(put):
            for x in [D[k][0]]:
                if x not in head:
                    head.append(x)
        # forward declarations of what is defined further down or not needed are harmless
        open(f'{outdir}/{f}', 'w').write(f'// {note}\n// @flags /O1 /Oi /Ob1\n#include "xl.h"\n#include "{lib}_lib.h"\n\n' + '\n\n'.join(head + body) + '\n')
    for k, (x, p, n) in enumerate(D):
        if not any(x in open(f'{outdir}/{f}').read() for f, _, _ in files):
            print(f'left out ({os.path.basename(p)}): {x[:100]!r}')


main(sys.argv[1], sys.argv[2])
