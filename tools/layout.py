"""Record sizes and field offsets, asked from the compiler.
  layout.py check [WORD...]   compares `// 0x14` behind the fields, and `0x88 bytes` behind the record's name, with the compiler's numbers
  layout.py write [WORD...]   the same, and puts CHECK_SIZE(record, size); behind each record that has none
WORD: only sources and headers whose path contains it."""
import concurrent.futures, os, re, struct, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cc
from style import CODE, read
os.chdir(cc.ROOT)
# the checks of these stand at their end: the number of declarations in front of a class decides registers there (docs/STEERED.md, G)
AT_END = ('include/xnet.h', 'include/xonline_lib.h')
SKIP = ('include/xl.h', 'include/layout_checks.h')      # in front of all, for the same reason
MARK = b'layout-probe-begin..'
HEAD = re.compile(r'^([ \t]*)(typedef )?(struct|class|union) (\w+)?([^;{}()\n]*)(//[^\n]*)?\r?\n?[ \t]*\{', re.M)


def records(text):
    """(name, needs `struct` in C, end of its last line, note, [(field, offset in the comment)])"""
    blank = re.sub(r'//[^\n]*|/\*.*?\*/|"(?:[^"\\\n]|\\.)*"', lambda m: re.sub(r'[^\n]', ' ', m[0]), text, flags=re.S)
    out = []
    for m in HEAD.finditer(text):
        if blank[m.start():m.start() + len(m[0])].count('{') != 1 or blank[:m.start()].count('(') != blank[:m.start()].count(')'):
            continue
        i, deep = m.end(), 1
        while deep and i < len(blank):
            deep += {'{': 1, '}': -1}.get(blank[i], 0)
            i += 1
        tail = re.match(r'\s*(\w*)\s*;', blank[i:])
        if not tail or m[2] and not tail[1] or not m[2] and tail[1] or not m[2] and not m[4]:
            continue
        # only at file scope, or inside extern "C"
        before = blank[:m.start()]
        depth = before.count('{') - before.count('}')
        if depth > len(re.findall(r'^extern\s+\{', re.sub(r'"C"', '', re.sub(r'//[^\n]*', '', text[:m.start()])), re.M)):
            continue
        end = text.find('\n', i + tail.end() - 1)
        body, fields, d = text[m.end():i - 1], [], 0
        for line in body.split('\n'):
            c = re.sub(r'//.*', '', line)
            f = re.match(r'^\s*[\w\s*:<>,]*?[\s*](\w+)\s*((?:\[[^\]]*\])*)\s*;\s*//\s*(0x[0-9a-f]+)\b(?!\s*(bytes|=))', line)
            if d == 0 and f and ',' not in c.split('[')[0]:
                fields.append((f[1], int(f[3], 16)))
            d += c.count('{') - c.count('}')
        out.append((tail[1] if m[2] else m[4], m[1], len(text) if end < 0 else end + 1, (m[6] or '') + text[i:end], fields, bool(m[2])))
    return out


def ask(source, items, all_c):
    """numbers of the expressions at the end of a source; those that do not compile are None"""
    text, todo, got = read(source), list(range(len(items))), {}
    for _ in range(12):
        lines = [f'0x{0x5a000000 + k:x}, (unsigned long)({items[k]}),' for k in todo]
        space = ''.join(f'using namespace {n};\n' for n in set(re.findall(r'^namespace (\w+)', ' '.join([text] + [read(h) for h in includes(source, set())]), re.M)))
        probe = text + '\n' + space + '#line 1 "PROBE"\nextern const unsigned long zz_probe[];\nconst unsigned long zz_probe[] = { 0x1a5ec0de, 0x9e0be000,\n' + '\n'.join(lines) + '\n0x5b000000 };\n'
        with tempfile.TemporaryDirectory(dir='build') as d:
            p = os.path.join(os.path.dirname(source), f'zz_{os.path.basename(d)}{os.path.splitext(source)[1]}')
            open(p, 'w', encoding='latin1', newline='').write(probe)
            try:
                msg = cc.compile_file(p, os.path.join(d, 'x.obj'), extra=('/GL-', '/Od'))
                obj = open(os.path.join(d, 'x.obj'), 'rb').read() if os.path.exists(os.path.join(d, 'x.obj')) else b''
            finally:
                os.remove(p)
        at = obj.find(struct.pack('<2I', 0x1a5ec0de, 0x9e0be000))
        if at >= 0:
            w = struct.unpack_from(f'<{2 * len(todo)}I', obj, at + 8)
            return {**{k: w[2 * j + 1] for j, k in enumerate(todo)}}, ''
        bad = {int(x) - 3 for x in re.findall(r'(?i)probe\((\d+)\) : (?:fatal )?error', msg)}
        if not bad:
            return {}, msg[:300]
        names = {re.search(r'\((?!char)(\w+)( \*|\))', items[todo[j]])[1] for j in bad if 0 <= j < len(todo)}
        left = [k for k in todo if re.search(r'\((?!char)(\w+)( \*|\))', items[k])[1] not in names]
        if left == todo:
            return {}, msg[:300]
        todo = left
        if not todo:
            return {}, 'nothing left'
    return {}, 'too many errors'


def includes(f, seen):
    for h in re.findall(r'#[ \t]*include "([^"]+)"', read(f)):
        for p in (os.path.join('include', h), os.path.join(os.path.dirname(f), h)):
            if os.path.exists(p) and p not in seen:
                seen.add(p)
                includes(p, seen)
    return seen


def with_include(f, text):
    """the header of the checks, behind the last #include in front of the first check"""
    if f in SKIP or 'CHECK_SIZE(' not in text or 'layout_checks.h' in text:
        return text
    first = text.find('CHECK_SIZE(')
    at = [m.end() for m in re.finditer(r'^#[ \t]*(include .*|pragma once)\n', text[:first], re.M)]
    at = at[-1] if at else re.match(r'(//.*\n)*', text).end()
    return text[:at] + '#include "layout_checks.h"\n' + text[at:]


def main(write, words):
    files = [f for f in CODE if f not in SKIP and not f.endswith(('.asm', '.inc')) and (not words or any(w in f for w in words))]
    recs = {f: records(read(f)) for f in files}
    recs = {f: r for f, r in recs.items() if r}
    sources = [f for f in CODE if f.endswith(('.c', '.cpp'))]
    inc = {s: includes(s, set()) for s in sources}
    users = {f: [f] if f in inc else sorted((s for s in sources if f in inc[s]), key=lambda s: len(read(s))) for f in recs}

    def work(f):
        items, what = [], []
        for name, _, _, _, fields, _ in recs[f]:
            items.append(f'sizeof({name})'); what.append((name, None, None))
            for x, off in fields:
                items.append(f'(char *)&(({name} *)16)->{x} - (char *)16'); what.append((name, x, off))
        best, err = {}, 'no user'
        for s in users[f][:4]:
            got, err = ask(s, items, s.endswith('.c'))
            for k, v in got.items():
                best.setdefault(k, v)
            if len(best) == len(items):
                break
        return f, what, best, err
    wrong = unknown = sizes = offsets = 0
    with concurrent.futures.ThreadPoolExecutor(6) as ex:
        for f, what, best, err in ex.map(work, recs):
            size, shift = {}, {}
            if not best:
                print(f'{f}: not compiled: {err}')
            for k, (name, x, off) in enumerate(what):
                if k not in best:
                    unknown += 1
                elif x is None:
                    size[name] = best[k]; sizes += 1
                else:
                    if best[k] != off and name in size and off > size[name] + 0x200:
                        continue      # a value, not an offset
                    offsets += 1
                    if best[k] != off:
                        shift.setdefault(name, []).append((x, best[k], off))
            for name, bad in shift.items():
                count = sum(1 for k, w in enumerate(what) if w[0] == name and w[1] and k in best)
                if len(bad) == count > 1 and len({off - at for _, at, off in bad}) == 1:
                    print(f'{f}: {name}: the comments count from {bad[0][2] - bad[0][1]:#x}, its place in a larger record')
                    continue
                for x, at, off in bad:
                    wrong += 1; print(f'{f}: {name}::{x} is at {at:#x}, the comment says {off:#x}')
            text = read(f)
            if f in AT_END and write:
                new = [f'CHECK_SIZE({n}, {size[n]:#x});' for n, *_ in recs[f] if n in size and f'CHECK_SIZE({n},' not in text]
                if new and 'layout_checks.h' not in text:
                    new = ['', '// ---- the sizes of the records. They stand here and not behind each record, because the number of declarations in front of a',
                           '// class decides registers in a few functions (docs/STEERED.md, G)', '#include "layout_checks.h"'] + new
                if new:
                    text = text.rstrip('\n') + '\n' + '\n'.join(new) + '\n'
            for name, tab, end, note, _, _ in sorted(recs[f], key=lambda r: -r[2]):
                m = re.search(r'\b(0x[0-9a-f]+) bytes', note)
                if m and name in size and int(m[1], 16) != size[name]:
                    wrong += 1; print(f'{f}: {name} has {size[name]:#x} bytes, the comment says {m[1]}')
                if write and f not in AT_END and name in size and not re.search(rf'CHECK_SIZE\({name},', text):
                    text = text[:end] + ('' if text[:end].endswith('\n') else '\n') + f'{tab}CHECK_SIZE({name}, {size[name]:#x});\n' + text[end:]
            if write:
                text = with_include(f, text)
                open(f, 'w', encoding='latin1', newline='').write(text)
    print(f'{sizes} sizes, {offsets} offsets asked; {wrong} comments are wrong, {unknown} could not be asked')
    return wrong


if __name__ == '__main__':
    sys.exit(1 if main(sys.argv[1] == 'write', sys.argv[2:]) else 0)
