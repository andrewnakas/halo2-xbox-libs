"""./xl trace FILE VA [trace options]: what the compiler's register allocator, scheduler and frame packer decided for one function
(localtools/h2m.py trace: priorities, ties, picks, splits, frame slots; options --split, --cut, --frame, --order, --reload, -v ...)"""
import os, re, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import image, cc
import xl
path, va, rest = sys.argv[1], int(sys.argv[2], 16), sys.argv[3:]
if '--graph' in rest and (rest.index('--graph') + 1 >= len(rest) or rest[rest.index('--graph') + 1].startswith('-')):
    sys.exit('--graph needs a place, for example --graph ebp:63311; without one it writes gigabytes and does not end')
text, o, msg = xl.build(path)
if o is None:
    sys.exit(msg)
R, F = xl.find(o, text)
if va not in F:
    sys.exit('no such function in the file')
sym = F[va][0]['name']
if sym.startswith('_'):  # the tracer names C functions without the decoration
    sym = re.sub(r'@\d+$', '', sym[1:])
d = os.path.join(image.ROOT, 'build', f'trace_{os.getpid()}')
os.makedirs(d, exist_ok=True)
fl = [x for x in cc.flags_of(text) if not x.startswith('/GL')]
if not any(x in ('/Gr', '/Gz', '/Gd') for x in fl):
    fl.append('/Gd')  # the tracer's own default is fastcall
ext = os.path.splitext(path)[1]
src = os.path.join(d, 't.cpp')
with open(src, 'wb') as f:
    subprocess.run(['wine', os.path.join(cc.BIN, 'cl.exe'), '/nologo', '/EP', *(['/TC'] if ext == '.c' else []), *fl,
                    '/I' + cc.win(os.path.join(image.ROOT, 'include')), '/I' + cc.win(os.path.dirname(os.path.abspath(path))), cc.win(path)],
                   env=cc.ENV, stdout=f, stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL)
t = open(src, encoding='latin1').read().replace('\r', '')
t = re.sub(r'\n\s*\n+', '\n', t)
open(src, 'w').write('// @flags ' + ' '.join(fl + ['/GL-']) + '\n' + t)
W5 = os.path.join(cc.W, 'work5')
env = dict(os.environ, H2M_ROOT=W5, H2REPO=W5, RETAIL_XBE=os.path.join(cc.W, 'default.xbe'), H2M_TU='0',
           OBJCMP_FLAGS=' '.join(fl + ['/GL-'] + (['/TC'] if ext == '.c' else [])))
rest = [os.path.abspath(x) if x.endswith('.cfg') and os.path.exists(x) else x for x in rest]
# h2m with the flags of this file alone (the game tree's build adds /Gr, another calling convention)
RUN = "import sys, runpy; sys.path[:0] = [sys.argv[1] + '/tools', sys.argv[2]]; import build; build.source_flags = lambda f: list(f); " \
      "p = sys.argv[2] + '/h2m.py'; sys.argv[:3] = [p]; runpy.run_path(p, run_name='__main__')"
r = subprocess.run([sys.executable, '-c', RUN, W5, os.path.join(cc.W, 'localtools'), 'trace', src, '--sym', sym, *rest],  # one small compile: no heavy-job slot
                   cwd=W5, env=env, stdin=subprocess.DEVNULL)
import shutil
shutil.rmtree(d, ignore_errors=True)
