"""./xl whatif FILE VA [options]: which single decision INSIDE the compiler gives retail's bytes for a near function.

  ./xl whatif FILE VA                          every kind of decision, nearest to the first wrong row first
  ./xl whatif FILE VA --kind ready,height      only the scheduler (an instruction one place too early or late)
  ./xl whatif FILE VA --kind prio,pick         only the register allocator (swapped or rotated registers)
  ./xl whatif FILE VA --depth 2 [--keep 3]     on top of the best single decisions every other one
  ./xl whatif FILE VA --force CFG              the code with the decisions of a file (build/whatif/VA/best0.cfg) and what is still wrong
  ./xl whatif FILE VA --legal CFG [-- ...]     source changes that give these decisions (localtools/h2m/legalise.py), written to build/whatif/VA/
  ./xl trace FILE VA --order --cfg CFG         the compiler's lists with the decisions applied

kinds: prio (rank of a value in the colouring order), pick (another free register), cut (a value split at a place), flag (a reload kept or not),
height / ready (scheduler: priority, earliest cycle of an instruction), alias (a call that may touch every local), cost.
Others: --budget N compiles (default 600), --jobs N (default 4), --grep REGEX on the labels, --reach N, --top N.
A MATCH here is a statement about the compiler, not a source: look the decision up with `./xl trace`, then change the property of the source that
makes it. Results are kept in build/whatif/VA/, so the same command goes on where it stopped."""
import argparse, json, os, re, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
W = os.path.dirname(ROOT)


def parent():
    sys.path.insert(0, HERE)
    import image, cc, xl
    p = argparse.ArgumentParser(usage=__doc__)
    p.add_argument('file'); p.add_argument('va', type=lambda s: int(s, 16))
    p.add_argument('--kind'); p.add_argument('--budget', type=int, default=600); p.add_argument('--jobs', type=int, default=4)
    p.add_argument('--depth', type=int, default=1); p.add_argument('--keep', type=int, default=3); p.add_argument('--reach', type=int, default=2)
    p.add_argument('--grep'); p.add_argument('--top', type=int, default=20); p.add_argument('--timeout', type=int, default=40)
    p.add_argument('--force', nargs='+'); p.add_argument('--legal', nargs='+'); p.add_argument('--catalog'); p.add_argument('--pairs', type=int, default=0)
    a = p.parse_args()
    text, o, msg = xl.build(a.file)
    if o is None:
        sys.exit(msg)
    R, F = xl.find(o, text)
    if a.va not in F:
        sys.exit('no such function in the file')
    y, s = F[a.va]
    if isinstance(s, int):
        sys.exit('link-time code generation: not supported here')
    out = os.path.join(ROOT, 'build', 'whatif', f'{a.va:x}')
    os.makedirs(out, exist_ok=True)
    fl = [x for x in cc.flags_of(text) if not x.startswith('/GL')]
    c = os.path.splitext(a.file)[1] == '.c'
    src = os.path.join(out, 'base.cpp')
    args = ['wine', os.path.join(cc.BIN, 'cl.exe'), '/nologo', '/EP', *(['/TC'] if c else []), *fl, '/I' + cc.win(os.path.join(ROOT, 'include')),
            '/I' + cc.win(os.path.dirname(os.path.abspath(a.file))), cc.win(a.file)]
    with open(src, 'wb') as f:
        subprocess.run(args, env=cc.env(), stdout=f, stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL)
    t = re.sub(r'\n\s*\n+', '\n', open(src, encoding='latin1').read().replace('\r', ''))
    # the mark that legalise looks for, in front of the function (brace at column 0)
    m = re.search(r'(?m)^[^\s#{}/][^\n;{}]*\b\w*%06x\s*\([^;{}]*\)[^;{}]*\n\{' % a.va, t)
    if m:
        t = t[:m.start()] + f'// @retail 0x{a.va:x}\n' + t[m.start():]
    open(src, 'w', encoding='latin1').write(t)
    n = image.ROWS[a.va]['n']
    job = dict(vars(a), src=src, sym=y['name'], flags=fl + ['/GL-'] + (['/TC'] if c else ['/TP']), out=out, n=n, bytes=image.rd(a.va, n).hex(),
               pool=cc.POOL or [cc.ENV['WINEPREFIX']], force=[os.path.abspath(x) if os.path.exists(x) else x for x in a.force or []],
               legal=[os.path.abspath(x) if os.path.exists(x) else x for x in a.legal or []])
    jf = os.path.join(out, 'job.json')
    json.dump(job, open(jf, 'w'))
    W5 = os.path.join(W, 'work5')
    env = dict(os.environ, H2M_ROOT=W5, H2REPO=W5, RETAIL_XBE=image.XBE, H2M_TU='0', HALO2_TOOL_TIMEOUT=str(a.timeout))
    sys.exit(subprocess.run([sys.executable, os.path.abspath(__file__), '--child', jf], cwd=ROOT, env=env, stdin=subprocess.DEVNULL).returncode)


def child(jf):
    J = json.load(open(jf))
    sys.path[:] = [p for p in sys.path if os.path.abspath(p or '.') != HERE]
    sys.path.insert(0, os.path.join(W, 'localtools'))
    import difflib, hashlib, random, threading, time
    from concurrent.futures import ThreadPoolExecutor
    from types import SimpleNamespace as NS
    from h2m import project
    va, name = J['va'], J['sym']
    project.OUT, project.DB = os.path.join(ROOT, 'build', 'whatif'), os.path.join(ROOT, 'build', 'whatif', 'h2m.db')
    row = dict(va=hex(va), size=str(J['n']), source='x.cpp', owner='library', status='todo', name=name)
    project.rows = lambda: {va: row}
    project.retail = lambda v: bytes.fromhex(J['bytes'])
    from h2m import metrics, force as F, trace as T
    blind = lambda rows: [re.sub(r'^(j\w+|loop\w*) L[0-9a-f]+$', r'\1 L', i.text) for i in rows]     # a jump is a jump wherever it goes
    metrics.aligned = lambda x, y: difflib.SequenceMatcher(None, blind(x), blind(y), autojunk=False).get_opcodes()
    plain = metrics.vector

    def code_end(data, masked):
        """where the jump tables behind the code start (runs of relocated dwords up to the end), or the whole length"""
        n = len(data)
        while n and data[n - 1] in (0xcc, 0x90) and n - 1 not in masked:
            n -= 1
        k = n
        while k >= 4 and all(x in masked for x in range(k - 4, k)):
            k -= 4
        return k if n - k >= 12 else n

    def vector(data, masked, theirs, va):
        v = plain(data, masked, theirs, va)
        if not v['match']:                       # tables read as instructions would drown the difference
            k = code_end(data, masked)
            n = len(theirs) - (len(bytes(data).rstrip(b'\xcc\x90')) - k)
            if k < len(data) and n > 0:
                w = plain(data[:k], {x for x in masked if x < k}, theirs[:n], va)
                v = {**w, 'match': 0} if not w['match'] else {**v, 'dist': 1, 'sem': 0}
        return v if v['match'] or v['dist'] else {**v, 'dist': 1}
    metrics.vector = vector
    F.ensure_bin()
    os.makedirs(F.TMP, exist_ok=True)
    cnt = [0]
    lock = threading.Lock()
    zp = lambda p: 'Z:' + os.path.abspath(p).replace('/', '\\')

    def compile_cfg(src, lines, obj, cfg2=None):
        """as force.compile_cfg, but with an environment of its own for each compile, so that several can run at once"""
        with lock:
            cnt[0] += 1
            stem = os.path.join(F.TMP, f'x{os.getpid()}_{cnt[0]}')
        cfg, out, log = stem + '.cfg', stem + '.bin', stem + '.log'
        open(cfg, 'w').write('\n'.join(lines) + '\n')
        env = dict(os.environ, WINEPREFIX=random.choice(J['pool']), WINEDEBUG='-all', INCLUDE='', H2M_TRACE_CFG=zp(cfg), H2M_TRACE_OUT=zp(out))
        env.pop('H2M_TRACE_CFG2', None)
        try:
            with open(log, 'w+b') as lf:
                p = subprocess.Popen(['wine', os.path.join(F.UBIN, 'cl.exe'), '/nologo', '/c', *J['flags'], '/Fo' + zp(obj), zp(src)], env=env, stdout=lf,
                                     stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, start_new_session=True, cwd=os.path.dirname(obj))
                try:
                    rc = p.wait(J['timeout'])
                except subprocess.TimeoutExpired:
                    os.killpg(p.pid, 9); p.wait()
                    raise SystemExit(f'HANG: compile killed after {J["timeout"]}s')
                lf.seek(0)
                if rc or not os.path.exists(obj):
                    raise SystemExit('compile failed: ' + lf.read().decode('latin1')[-300:])
            return F.parse(out, F.spec_of(lines))
        finally:
            for q in (cfg, out, log):
                if os.path.exists(q):
                    os.remove(q)
    F.compile_cfg = compile_cfg
    F.compile_timeout = lambda s: None

    def init(self, v, text, sym=None):
        self.va, self.text, self.sym, self.theirs, self.dir, self.stem, self.name = v, text, None, project.retail(v), project.workdir(v), 'x.cpp', name
    F.Forcer.__init__ = init
    F.Forcer.fn_key = lambda self: f'{va:06x}' if f'{va:06x}' in name else re.sub(r'@\d+$', '', name.lstrip('?_@')).split('@@')[0]

    def run_list(fz, cache, todo, budget, prefix=()):
        jobs, res, pending = [], [], 0
        for label, lines in todo:
            full = list(prefix) + list(lines)
            v = cache.get(full)
            if v is None:
                if len(jobs) >= budget:
                    pending += 1
                    continue
                jobs.append((label, full))
            res.append([label, full, v])
        done = {}

        def one(j):
            vec, f, recs = fz.vector(j[1])
            vec = dict(vec, fired=sum(1 for r in recs if r[0] == 'F'))
            if 'HANG:' in vec.get('error', ''):
                vec['hang'] = 1
            with lock:
                done['\n'.join(j[1])] = vec
                if len(done) % 40 == 0:
                    for k, x in done.items():
                        cache.d[k] = x
                    cache.put(j[1], vec)
                    print(f'  {len(done)}/{len(jobs)}', file=sys.stderr, flush=True)
                if vec.get('match'):
                    print(f'  MATCH {j[0]}', flush=True)
        with ThreadPoolExecutor(J['jobs']) as ex:
            list(ex.map(one, jobs))
        cache.d.update(done)
        if jobs:
            cache.put(jobs[0][1], done['\n'.join(jobs[0][1])])
        for r in res:
            if r[2] is None:
                r[2] = done['\n'.join(r[1])]
        return [tuple(r) for r in res], len(jobs), pending
    F.run_list = run_list
    a = NS(**dict(J, file=J['src'], sym=None, backend='object', scratch=None, extra=None))
    if J['force']:
        a.cfg, a.quiet, a.no_base = J['force'], False, False
        return F.cmd_force(a)
    if J['legal']:
        from h2m import legalise as L
        a.cfg, a.list, a.pool, a.rounds, a.no_siblings, a.out, a.top = J['legal'], 0, 12, 4, True, J['out'], min(J['top'], 12)
        return L.cmd_legalise(a)
    r = F.cmd_whatif(a)
    print(f'look at one: ./xl whatif {J["file"]} {va:x} --force build/whatif/{va:x}/whatif/best0.cfg   (or ./xl trace {J["file"]} {va:x} --order --cfg <the same>)')
    return r


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--child':
        sys.exit(child(sys.argv[2]))
    parent()
