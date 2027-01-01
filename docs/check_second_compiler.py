#!/usr/bin/env python3
"""check_second_compiler: clang reads the sources, which were written for a compiler of 2003 that says little.
  python docs/check_second_compiler.py                what does not go through, and how many warnings of each kind there are: 5 seconds
  python docs/check_second_compiler.py src/xnet       only files whose path begins so; several are possible
  python docs/check_second_compiler.py --show KIND    each warning of a kind, such as sign-compare; `new` shows all that the list lacks
  python docs/check_second_compiler.py --between      functions and variables with C names that two files declare differently: half a minute
It ends with 1 if a file does not go through, or if docs/second_compiler/left_on_purpose.tsv does not have what is found.

A row of that list has five columns: the kind of the warning (`between` for the last command), the file (`*` in it stands for anything), a
piece of the message or of the line of the source (`*`: any), how many places there are, and why they stay. So one place more is noticed.

docs/second_compiler/*.h stand in for the standard headers of the old compiler: a few lines of our own with the names that the sources use.
Nothing is compiled to machine code here, so this says nothing about the bytes; `./xl` checks these. docs/SECOND_COMPILER.md has more."""
import collections, concurrent.futures, fnmatch, glob, json, os, re, subprocess, sys, time
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STANDINS = 'docs/second_compiler'
LIST = STANDINS + '/left_on_purpose.tsv'
k_at_once = 6                           # copies of clang that run side by side

CLANG = os.environ.get('CLANG', 'clang')
# 13.10 is the version of the old compiler. For it wchar_t is an unsigned short, not a type of its own.
READ = ['--target=i686-pc-windows-msvc13.10', '-fms-compatibility', '-fms-extensions', '-fsyntax-only', '-nostdinc', '-Xclang', '-fno-wchar',
        '-isystem', STANDINS, '-I', 'include', '-ferror-limit=0', '-fno-caret-diagnostics', '-fno-color-diagnostics']
WARN = ['-Wall', '-Wextra', '-Wno-unused-parameter', '-Wno-missing-field-initializers',
        # kinds that these two leave out and that can hide a mistake
        '-Wimplicit-int-conversion', '-Wfloat-conversion', '-Wshorten-64-to-32', '-Wconditional-uninitialized', '-Wshadow', '-Wcast-qual',
        '-Wcast-function-type', '-Wcomma', '-Wimplicit-fallthrough', '-Wunused-macros']
MESSAGE = re.compile(r'^(?P<file>[^\s:][^:]*):(?P<line>\d+):\d+: (?P<sort>warning|error|fatal error): (?P<text>.*?)(?: \[-W(?P<kind>[^\]]*)\])?$')


def sources(starts):
    """the C and C++ files of src/, without the originals of others in the folders `orig` and the scratch files of the tools"""
    found = sorted(p for x in ('c', 'cpp') for p in glob.glob(f'src/*/*.{x}') if not os.path.basename(p).startswith(('w_', 'zz_')))
    return [p for p in found if not starts or p.startswith(tuple(starts))]


def options(path):
    """what the line `@flags` of a source means for clang"""
    flags = re.search(r'@flags\s+(.*)', open(path, encoding='utf-8').read(3000))
    flags = flags[1].split() if flags else []
    return (['-Xclang', '-fdefault-calling-conv=stdcall'] if '/Gz' in flags else []) + (['-msse'] if '/arch:SSE' in flags else [])


def clang(path, *more):
    return subprocess.run([CLANG, *READ, *more, *options(path), path], cwd=ROOT, capture_output=True, text=True, errors='replace')


def read(path):
    """what clang says about a file: a list of (file, line, kind, text)"""
    run = clang(path, *WARN)
    found = []
    for l in run.stderr.splitlines():
        m = MESSAGE.match(l)
        if m:
            kind = 'error' if m['sort'] != 'warning' else (m['kind'] or 'other').split(',')[-1].removeprefix('-W')
            found.append((os.path.normpath(m['file']), int(m['line']), kind, m['text']))
    if run.returncode and not any(f[2] == 'error' for f in found):
        found.append((path, 0, 'error', run.stderr.strip()[-300:] or f'clang ended with {run.returncode}'))
    return found


# ---- between the files

SIZES = {'char': 1, 'signed char': 1, 'unsigned char': 1, 'bool': 1, 'short': 2, 'unsigned short': 2, 'long long': 8, 'unsigned long long': 8,
         'float': 'float', 'double': 'double', 'void': 'void'}


def size(name, types):
    """how declarations are compared. Use byte counts for known integers and addresses. Keep names such as float, double, void and record names."""
    for _ in range(20):
        if re.search(r'[*&(\[]', name):
            return 4                    # an address
        name = re.sub(r'\b(const|volatile|struct|union|enum|class) ', '', name + ' ').strip()
        if name not in types:
            break
        name = types[name]
    return SIZES.get(name, 4 if re.fullmatch(r'(unsigned )?(int|long)|(un)?signed|e_\w+', name) else name)


def split(function):
    """the type of a function: what it returns, its parameters, and what stands behind them"""
    start = depth = function.index('(')
    result, parts, part, depth = function[:start].strip(), [], '', 0
    for end, c in enumerate(function[start:], start):
        depth += c in '([' and 1 or c in ')]' and -1 or 0
        if not depth:
            break
        if c == ',' and depth == 1:
            parts.append(part)
            part = ''
        elif end > start:
            part += c
    return result, [p.strip() for p in (*parts, part) if p.strip() not in ('', 'void')], function[end + 1:]


def declared(path):
    """functions and variables with C names, including definitions but excluding statics and built-ins. Each entry gives the name, form and type."""
    types, found = {}, set()

    def visit(node):
        for d in node.get('inner', []):
            kind, name = d.get('kind'), d.get('name')
            spelled = d.get('type', {}).get('qualType', '')
            if kind == 'TypedefDecl' and name:
                types[name] = spelled
            elif kind in ('LinkageSpecDecl', 'NamespaceDecl'):
                visit(d)
            elif d.get('storageClass') == 'static' or not name or name.startswith('__builtin') or d.get('mangledName', '?').startswith('?'):
                continue
            elif kind == 'FunctionDecl':
                result, parameters, rest = split(spelled)
                how = re.search(r'stdcall|fastcall', rest)
                found.add((name, (size(result, types), *(size(p, types) for p in parameters), how[0] if how else ''), spelled))
            elif kind == 'VarDecl':
                element = re.sub(r'\[\d*\]', '', spelled, count=1)
                found.add((name, ('row of ' if '[' in spelled else '') + str(size(element, types)), spelled))
    visit(json.loads(clang(path, '-w', '-Xclang', '-ast-dump=json').stdout))
    return found


def between(files):
    """the names whose declarations do not fit each other, in the form of the warnings"""
    said = collections.defaultdict(lambda: collections.defaultdict(dict))
    with concurrent.futures.ProcessPoolExecutor(k_at_once) as pool:
        for path, found in zip(files, pool.map(declared, files)):
            for name, form, spelled in sorted(found, key=str):
                said[name][form].setdefault(re.sub(r' __attribute__\(\(\w+\)\)', '', spelled), path)
    out = []
    for name, forms in sorted(said.items()):
        if len(forms) > 1:
            each = [next(iter(f.items())) for f in forms.values()]
            out.append((each[0][1], 0, 'between', f'{name}: ' + '; '.join(f'{path} says {spelled}' for spelled, path in each)))
    return out


# ---- the list

def left_on_purpose():
    rows = []
    for n, l in enumerate(open(LIST, encoding='utf-8'), 1):
        if l.strip() and not l.startswith('#'):
            row = l.rstrip('\n').split('\t')
            if len(row) != 5 or not all(row) or not row[3].isdigit():
                sys.exit(f'{LIST}:{n}: a row has five columns, the fourth is a number')
            rows.append((*row[:3], int(row[3]), row[4]))
    return rows


def report(found, rows, show, whole):
    """prints what was found beside the list. `whole`: all files were read, so the numbers of the list have to be right. Returns 1 if not"""
    lines, met = {}, collections.Counter()
    kinds, left, wrong = collections.Counter(), collections.Counter(), []
    for file, line, kind, text in found:
        if file not in lines:
            lines[file] = open(file, encoding='utf-8', errors='replace').read().split('\n') if os.path.exists(file) else []
        source = lines[file][line - 1].strip() if 0 < line <= len(lines[file]) else ''
        row = next((r for r in rows if r[0] == kind and fnmatch.fnmatch(file, r[1]) and (r[2] == '*' or r[2] in text or r[2] in source)), None)
        met[row] += 1
        kinds[kind] += 1
        left[kind] += row is not None
        if show == kind or show == 'new' and not row:
            print(f'{file}:{line}: {kind}: {text}\n    {source}' if line else f'{kind}: {text}')
        elif kind == 'error' and not row:
            wrong.append(f'does not go through: {file}:{line}: {text}')
    print(f'\n{"kind":45}{"found":>7}{"in the list":>13}{"new":>6}')
    for kind, n in sorted(kinds.items(), key=lambda k: (left[k[0]] - k[1], -k[1], k[0])):
        print(f'{kind:45}{n:7}{left[kind]:13}{n - left[kind]:6}')
    print(f'{"all":45}{sum(kinds.values()):7}{sum(left.values()):13}{met[None]:6}')
    if whole:
        wrong += [f'the list has {r[3]} of {r[0]}, {r[1]}, {r[2]}; found: {met[r]}' for r in rows if met[r] != r[3]]
    print('\n'.join(wrong))
    return 1 if wrong or met[None] else 0


def main(arguments):
    show = None
    if '--show' in arguments:
        at = arguments.index('--show')
        show = arguments[at + 1]
        del arguments[at:at + 2]
    compare = '--between' in arguments
    starts = [a for a in arguments if a != '--between']
    os.chdir(ROOT)
    files, began = sources(starts), time.time()
    rows = [r for r in left_on_purpose() if (r[0] == 'between') == compare]
    version = subprocess.run([CLANG, '--version'], capture_output=True, text=True).stdout.split('\n')[0]
    if compare:
        found = between(files)
        print(f'{version}: {len(files)} files in {time.time() - began:.0f} s')
        return report(found, rows, show or 'between', not starts)
    with concurrent.futures.ThreadPoolExecutor(k_at_once) as pool:
        answers = dict(zip(files, pool.map(read, files)))
    stopped = [f for f in files if any(x[2] == 'error' for x in answers[f])]
    print(f'{version}: {len(files)} files in {time.time() - began:.0f} s, {len(files) - len(stopped)} go through')
    # a warning in a header comes with each file that includes it, and counts once
    return report(sorted({x for found in answers.values() for x in found}), rows, show, not starts)


if __name__ == '__main__':
    if any(a in ('-h', '--help') for a in sys.argv[1:]):
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1:]))
