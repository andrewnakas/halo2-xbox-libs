"""Compile a source of this tree with VC 7.1 (13.10.3077) under Wine."""
import hashlib, os, random, re, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import image as xbe
ROOT = xbe.ROOT
W = os.path.dirname(ROOT)
# the compiler: VC71_BIN = the folder with cl.exe (13.10.3077) and ml.exe, VC71_INCLUDE = its standard C headers (string.h, ...)
BIN = os.environ.get('VC71_BIN') or os.path.join(W, 'vs2003', 'msvc71', 'bin')
STDINC = os.environ.get('VC71_INCLUDE') or os.path.join(os.path.dirname(BIN), 'include')
NATIVE = os.name == 'nt'
WINE = [] if NATIVE else ['wine']


def win(p):
    return os.path.abspath(p) if NATIVE else 'Z:' + os.path.abspath(p).replace('/', '\\')


ENV = dict(os.environ, INCLUDE=win(os.path.join(ROOT, 'include')) + ';' + win(STDINC))
if not NATIVE:
    ENV['WINEDEBUG'] = '-all'
    _own = os.path.join(W, 'vs2003', 'wineprefix')
    if os.path.exists(_own):
        ENV['WINEPREFIX'] = _own
# several wine prefixes (vs2003/wp1..), one server each: a single wineserver serialises the compilers of all lanes.
# vs2003/warm.sh keeps their servers running
POOL = [p for p in (os.path.join(W, 'vs2003', f'wp{k}') for k in range(1, 9)) if os.path.exists(os.path.join(p, 'system.reg'))]


def env():
    e = dict(ENV, WINEPREFIX=random.choice(POOL)) if POOL else dict(ENV)
    return e


DEFAULT = '/O1'
FL = re.compile(r'^\s*(?://|/\*)\s*@flags\s+(.+?)\s*(?:\*/)?\s*$', re.M)



def flags_of(text):
    m = FL.search(text[:3000])
    return (m[1] if m else DEFAULT).split()


def compile_file(path, obj, extra=(), text=None):
    """returns the compiler's messages ('' if clean); obj is absent on failure"""
    text = text if text is not None else open(path, encoding='utf-8', errors='replace').read()
    if os.path.exists(obj):
        os.remove(obj)
    args = [*WINE, os.path.join(BIN, 'cl.exe'), '/nologo', '/c', *flags_of(text), *extra,
            '/I' + win(os.path.join(ROOT, 'include')), '/Fo' + win(obj), win(path)]
    if path.endswith('.asm'):
        args = [*WINE, os.path.join(BIN, 'ml.exe'), '/nologo', '/c', '/coff', '/Fo' + win(obj), win(path)]
    for k in range(3):
        try:
            # a file, not a pipe: wine's services outlive the compiler and would keep a pipe open
            with open(obj + '.log', 'w+b') as log:
                p = subprocess.run(args, env=env(), stdout=log, stderr=subprocess.STDOUT, timeout=60, stdin=subprocess.DEVNULL,
                                   cwd=os.path.dirname(os.path.abspath(obj)))
                log.seek(0)
                text_out = log.read()
        except subprocess.TimeoutExpired:
            continue
        out = text_out.decode('latin1').replace('\r', '')
        if p.returncode in (0, 1, 2) or os.path.exists(obj):
            break
    else:
        out = 'compiler did not answer'
    if os.path.exists(obj + '.log'):
        os.remove(obj + '.log')
    lines = [l for l in out.splitlines() if l.strip() and l.strip() != os.path.basename(path) and ':err:' not in l]
    return '\n'.join(l.replace(win(path), os.path.basename(path)) for l in lines)
