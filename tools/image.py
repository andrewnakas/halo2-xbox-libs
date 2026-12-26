"""The retail image: bytes by address, sections, kernel imports, function rows."""
import csv, os, re, struct
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
XBE = os.environ.get('RETAIL_XBE') or os.path.join(os.path.dirname(ROOT), 'default.xbe')
D = open(XBE, 'rb').read()
BASE = struct.unpack_from('<I', D, 0x104)[0]
SECS = []
_n, _a = struct.unpack_from('<II', D, 0x11c)
for _i in range(_n):
    _f = struct.unpack_from('<IIIIIII', D, _a - BASE + 56 * _i)
    SECS.append((D[_f[5] - BASE:D.index(b'\0', _f[5] - BASE)].decode(), *_f[1:5]))


def rd(va, n):
    for nm, a, vs, ro, rs in SECS:
        if a <= va < a + vs:
            o = va - a
            b = D[ro + o:ro + max(o, min(rs, o + n))]
            return b + b'\0' * (n - len(b))
    return b''


def sec_of(va):
    for s in SECS:
        if s[1] <= va < s[1] + s[2]:
            return s[0]


def u32(va):
    b = rd(va, 4)
    return struct.unpack('<I', b)[0] if len(b) == 4 else None


# kernel imports: thunk table of ordinals (retail key), names from nxdk's public definition file (CC0)
ORD = {}
for _l in open(os.path.join(ROOT, 'config', 'xboxkrnl.def')):
    _m = re.match(r'\s+(\S+)\s+@\s*(\d+) NONAME( DATA)?', _l)
    if _m:
        ORD[int(_m[2])] = _m[1]
IMPORTS = {}
_t = struct.unpack_from('<I', D, 0x158)[0] ^ 0x5B6D40B6
while True:
    _v = u32(_t)
    if not _v:
        break
    IMPORTS[_t] = ORD.get(_v & 0x7fffffff, f'ordinal_{_v & 0x7fffffff}')
    _t += 4

def _read_rows():
    ROWS = {}
    RAW = {}
    for _r in csv.DictReader(open(os.path.join(ROOT, 'config', 'functions_upstream.csv'))):
        _r['v'] = int(_r['va'], 16)
        _r['n'] = int(_r['size'])
        RAW[_r['v']] = _r
    _own = os.path.join(ROOT, 'config', 'functions.csv')
    if os.environ.get('XL_RAWROWS') or not os.path.exists(_own):
        ROWS = RAW
    else:  # the game's rows as they are, the libraries' from our own table
        ROWS = {v: r for v, r in RAW.items() if r['status'] == 'matched'}
        for _r in csv.DictReader(open(_own)):
            v = int(_r['va'], 16)
            ROWS[v] = dict(va=_r['va'], v=v, n=int(_r['size']), size=_r['size'], owner=_r['owner'], name=_r['name'],
                           status='todo', row=int(_r['row'], 16))
    return RAW, ROWS, sorted(ROWS)


def _rows():
    """the function tables, kept as a pickle beside the build (reading the csv files takes seconds on a loaded machine)"""
    import pickle
    raw = bool(os.environ.get('XL_RAWROWS'))
    src = [os.path.join(ROOT, 'config', f) for f in ('functions_upstream.csv', 'functions.csv')]
    key = [os.path.getmtime(f) if os.path.exists(f) else 0 for f in src] + [os.path.getmtime(os.path.abspath(__file__))]
    f = os.path.join(ROOT, 'build', 'rows_raw.pkl' if raw else 'rows.pkl')
    try:
        k, v = pickle.load(open(f, 'rb'))
        if k == key:
            return v
    except Exception:
        pass
    v = _read_rows()
    os.makedirs(os.path.dirname(f), exist_ok=True)
    t = f'{f}.{os.getpid()}'
    pickle.dump((key, v), open(t, 'wb'), 4)
    os.replace(t, f)
    return v


RAW, ROWS, ORDER = _rows()


def import_symbol(name):
    if name.startswith('@'):
        return '__imp_' + name
    return '__imp__' + name
