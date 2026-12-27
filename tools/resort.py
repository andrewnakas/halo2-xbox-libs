#!/usr/bin/env python3
"""resort: moves functions into files by subject.
  resort.py PLAN OUTDIR      PLAN has lines `file.cpp: 408940 409c12-40a04a ... | what the file holds`; a range means all functions from..to
Only .cpp files are read. A new file gets those declarations of its functions' old files that these functions name, and what such a declaration
names in turn; a declaration that several new files need is repeated in each.
Writes the new files to OUTDIR only: check them with xl.py, then replace the old ones."""
import glob, os, re, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def chunks(t):
    """[(address or None, text)], split at blank lines outside of braces"""
    out, chunk, depth = [], [], 0
    for line in t.split('\n'):
        bare = re.sub(r"//.*|'.'|\"(\\.|[^\"])*\"", '', line)
        if not line.strip() and depth == 0:
            if chunk:
                out.append('\n'.join(chunk))
            chunk = []
            continue
        chunk.append(line)
        depth += bare.count('{') - bare.count('}')
    if chunk:
        out.append('\n'.join(chunk))
    result = []
    for text in out:
        definition = re.search(r'^(?=[A-Za-z_])(?!return|typedef|struct|union|class|enum)[^;\n#=]*?\b\w+_([0-9a-f]{6})\([^;{}]*\)[^;{}]*\n\{', text, re.M)
        tag = re.search(r'^// @retail 0x([0-9a-f]+)$', text, re.M)
        found = tag or definition
        result.append((int(found[1], 16) if found else None, text))
    return result


def names(x):
    """what a declaration declares"""
    c = re.sub(r'//.*', '', x)
    s = set(re.findall(r'^\s*#define (\w+)', c, re.M)) | set(re.findall(r'\b(?:struct|union|class)\s+(\w+)\s*(?:\{|:|//|\n)', x))
    s |= set(re.findall(r'\b(\w+)\s*\([^;{}]*\)\s*;', c)) | set(re.findall(r'\b(\w+)(?:\[[^\]]*\])*\s*;', c)) if not s else set()
    s |= set(re.findall(r'\b(?:inline|__forceinline)\b[^;{(]*?\b(\w+)\s*\(', c)) | set(re.findall(r'\(\s*__\w+\s*\*(\w+)\)', c))
    return s


def main(plan, outdir):
    lib = os.path.splitext(os.path.basename(plan))[0]
    functions, declarations = {}, []
    for p in sorted(glob.glob(f'{ROOT}/src/{lib}/*.cpp')):
        t = open(p).read()
        for a, x in chunks(t):
            if a:
                functions.setdefault(a, []).append((x, p))
            elif not re.match(r'// (?!@symbol|-)[^\n]*(\n//[^\n]*)*\n#include', x) and '#include "xl.h"' not in x and not re.fullmatch(r'// ----.*', x):
                declarations.append((x, p, names(x)))
    used, texts = set(), {}
    os.makedirs(outdir, exist_ok=True)
    files = []
    for l in open(plan):
        l = l.split('#')[0].strip()
        if not l:
            continue
        f, rest = l.split(':', 1)
        what, note = rest.split('|')
        addresses = []
        for w in what.split():
            if not re.fullmatch(r'[0-9a-f]+(-[0-9a-f]+)?', w):   # a remark such as `(src/xonlines)`
                continue
            lo, _, hi = w.partition('-')
            lo, hi = int(lo, 16), int(hi or lo, 16)
            addresses += [a for a in sorted(functions) if lo <= a <= hi and a not in used and a not in addresses] if hi != lo else [lo]
        for a in [a for a in addresses if a not in functions]:
            print(f'{f}: no function {a:06x} in a .cpp file')
        addresses = [a for a in addresses if a in functions]
        used |= set(addresses)
        files.append((f, note.strip(), addresses))
    for a in sorted(set(functions) - used):
        print(f'not in the plan: {a:06x}')
    for f, note, addresses in files:
        body, src = [], set()
        for a in addresses:
            x, p = functions[a][0]
            body.append(x)
            src.add(p)
        text = '\n\n'.join(body)
        chosen, need = [], set(re.findall(r'\w+', text))
        while True:   # declarations that are needed, and what these need
            more = [k for k, (x, p, n) in enumerate(declarations) if k not in chosen and (p in src) and n & need]
            if not more:
                break
            chosen += more
            for k in more:
                need |= set(re.findall(r'\w+', declarations[k][0]))
        head = []
        for k in sorted(chosen):
            x = declarations[k][0]
            if x not in head:
                head.append(x)
        # forward declarations of what is defined further down or not needed are harmless
        texts[f] = f'// {note}\n// @flags /O1 /Oi /Ob1\n#include "xl.h"\n#include "{lib}_lib.h"\n\n' + '\n\n'.join(head + body) + '\n'
        open(f'{outdir}/{f}', 'w').write(texts[f])
    for k, (x, p, n) in enumerate(declarations):
        if not any(x in text for text in texts.values()):
            print(f'left out ({os.path.basename(p)}): {x[:100]!r}')


main(sys.argv[1], sys.argv[2])
