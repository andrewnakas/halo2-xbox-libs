"""./xl trace FILE VA [trace options]: what the compiler's register allocator, scheduler and frame packer decided for one function
(localtools/h2m.py trace: priorities, ties, picks, splits, frame slots; options --split, --cut, --frame, --order, --reload, -v ...)"""
import os, re, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import image, cc
import xl
path, va, rest = sys.argv[1], int(sys.argv[2], 16), sys.argv[3:]
text, o, msg = xl.build(path)
if o is None:
    sys.exit(msg)
R, F = xl.find(o, text)
if va not in F:
    sys.exit('no such function in the file')
sym = F[va][0]['name']
d = os.path.join(image.ROOT, 'build', f'trace_{os.getpid()}')
os.makedirs(d, exist_ok=True)
fl = [x for x in cc.flags_of(text) if not x.startswith('/GL')]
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
env = dict(os.environ, H2M_ROOT=W5, H2REPO=W5, RETAIL_XBE=os.path.join(cc.W, 'default.xbe'), OBJCMP_FLAGS=' '.join(fl + ['/GL-'] + (['/TC'] if ext == '.c' else [])))
r = subprocess.run([os.path.join(cc.W, '.venv/bin/python'),  # one small compile: no need for a heavy-job slot
                   
                    os.path.join(cc.W, 'localtools/h2m.py'), 'trace', src, '--sym', sym, *rest], cwd=W5, env=env, stdin=subprocess.DEVNULL)
import shutil
shutil.rmtree(d, ignore_errors=True)
