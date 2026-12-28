#!/usr/bin/env python3
"""oddities: collects from the comments of the sources what the executable does and a reader would not expect ("as in the original ..").
  oddities.py write     writes docs/AS_IN_THE_ORIGINAL.md
  oddities.py check     ends with 1 if that file is not what `write` would make"""
import glob, os, re, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = ROOT + '/docs/AS_IN_THE_ORIGINAL.md'
MARK = re.compile(r'\bas in the (original|executable)\b|\bas the executable does\b|\bmistakes? of the original\b|\bA mistake:', re.I)
HEAD = """# As in the original

What the libraries in the executable do and a reader would not expect: probably mistakes, sometimes only odd. Whoever ports the game or writes
these functions anew may want to know them. The sources keep every one of them, because their bytes have to be those of retail.

All of this comes from reading the code. Hardly anything was tried in a running game, so take each entry as a hint. Many of these cases can
hardly happen, for example because the game never passes such a value.

Made by `python tools/oddities.py write` from the comments; correct an entry there, not here. The number is the function's address.
"""


def comments(lines):
    """(line number, text, code in front of it) of each comment: neighboring lines that hold nothing else are one"""
    out, block, start = [], [], 0
    for i, l in enumerate(lines + ['']):
        m = re.match(r'\s*(?://|;) ?(.*)', l)
        if m and not m[1].startswith('@') and not m[1].startswith('----'):
            if not block:
                start = i
            block.append(m[1].strip())
            continue
        if block:
            out.append((start, ' '.join(block), ''))
            block = []
        m = re.search(r'\S.*?\s//\s?(.*)', l)
        if m:
            code = l[:l.rindex('//')].strip()
            out.append((i, m[1].strip(), code))
    return out


def collect():
    result = {}
    for p in sorted(glob.glob(ROOT + '/src/**/*', recursive=True)):
        if not p.endswith(('.c', '.cpp', '.asm')) or '/orig/' in p:
            continue
        lines = open(p, encoding='latin1').read().replace('\r', '').split('\n')
        tags = [(i, m[1]) for i, l in enumerate(lines) if (m := re.match(r'(?://|;) @retail 0x([0-9a-f]+)', l))]
        for i, text, code in comments(lines):
            if not MARK.search(text):
                continue
            parts = re.split(r'(?<=[^.]\.) (?=[A-Z`_0-9*])', text)
            said = [k for k, s in enumerate(parts) if MARK.search(s)]
            for k in list(said):                    # a sentence that needs the one in front of it
                if k and k - 1 not in said and (len(parts[k]) < 90 or re.match(r'(If (that|it|the)|Then|And|But|Not|Once|Again|Always|They|It|The two|With|So)\b', parts[k])):
                    said.append(k - 1)
            says = ' '.join(parts[k] for k in sorted(said))
            if code:
                says = f'at `{code}`: {says}' if '`' not in code else says
            after = [(n, a) for n, a in tags if n > i]
            before = [(n, a) for n, a in tags if n <= i]
            j = i                                   # a comment right above a function speaks of that one
            while j < len(lines) and re.match(r'(?://|;)', lines[j]):
                j += 1
            above = [a for n, a in after if n <= j]
            a = above[0] if above else before[-1][1] if before else None
            name = None
            if a:
                n = next(n for n, b in tags if b == a) + 1
                m = re.match(r'[^(;={]*?((?:\w+::)*[~\w$]+)\s*\(', ' '.join(l for l in lines[n:n + 8] if not l.startswith('//')))
                name = m and m[1]
            result.setdefault(p[len(ROOT) + 5:].split('/')[0], []).append((a or '', name, os.path.relpath(p, ROOT), says))
    return result


def page():
    out = [HEAD]
    for lib, entries in sorted(collect().items()):
        out.append(f'\n## {lib} ({len(entries)})\n')
        for a, name, path, says in sorted(entries, key=lambda e: (e[0], e[3])):
            says = says[0].upper() + says[1:]
            where = f'`{a}` `{name}`' if name else f'`{a}`' if a else 'the whole file'
            out.append(f'- {where} ([{path.split("/")[-1]}](../{path})): {says}' + ('' if says[-1] in '.:' else '.'))
    return '\n'.join(out) + '\n'


text = page()
if sys.argv[1:] == ['write']:
    open(OUT, 'w', encoding='utf-8').write(text)
    print(text.count('\n- '), 'entries')
elif sys.argv[1:] == ['check']:
    same = os.path.exists(OUT) and open(OUT, encoding='utf-8').read() == text
    print('up to date' if same else 'old: run oddities.py write')
    sys.exit(0 if same else 1)
else:
    sys.exit(__doc__)
