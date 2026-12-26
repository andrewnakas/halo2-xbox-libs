"""Which retail address each library name of the game's sources stands for. The game (all of its functions match) is linked with a
stand-in for every name it leaves open; a call at the same place of a matched function then gives the address of the name.
Writes config/game_names.csv. usage: gamemap.py UPSTREAM_TREE_WITH_BUILD OUT_DIR"""
import collections, json, os, re, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import image as xbe, cc, ltcg, listing
TREE, OUT = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
objs = [l.strip().strip('"') for l in open(os.path.join(TREE, 'build', 'link_objects.rsp')) if l.strip()]
rsp = os.path.join(OUT, 'objects.rsp')
open(rsp, 'w').write('\n'.join(f'"{o}"' for o in objs) + '\n')
exe, mp = os.path.join(OUT, 'map.exe'), os.path.join(OUT, 'map.map')
base = ['/LTCG', '/NODEFAULTLIB', '/ENTRY:entry', '/SUBSYSTEM:CONSOLE', '/MAP:' + cc.win(mp), '/FIXED:NO', '/FORCE', '/OUT:' + cc.win(exe), '@' + cc.win(rsp)]
XDK = os.path.join(cc.W, 'h2m_out/lab/s11/standin_live')
libs = [cc.win(os.path.join(XDK, 'lib', l)) for l in ('libcmt.lib', 'libcpmt.lib')]
funcs, datas = [], []
import subprocess


def link(args):
    log = os.path.join(OUT, 'link.log')
    with open(log, 'w+b') as f:
        subprocess.run(['wine', os.path.join(cc.BIN, 'link.exe'), '/nologo', *args], env=cc.env(), stdout=f, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, cwd=OUT)
        f.seek(0)
        return f.read().decode('latin1').replace('\r', '')


for k in range(2):
    st = os.path.join(OUT, 'stub.obj')
    if funcs or datas:
        open(st, 'wb').write(ltcg.stub_obj(funcs, datas, []))
    out = link(base + ([cc.win(st)] if funcs or datas else []) + libs)
    miss = {a or b for a, b in ltcg.UNRES.findall(out)}
    print('open names', len(miss), out[-300:] if not miss and k == 0 else '')
    if not miss:
        break
    for n in sorted(miss):
        data = '@@3' in n or '@@2' in n or n.startswith('__imp_') or not (n.startswith(('?', '@')) or re.search(r'@\d+$', n)) and 'D3D' in n and '@' not in n and not re.match(r'_D3D[A-Z]\w+_[A-Z]', n)
        (datas if data else funcs).append(n)
json.dump([funcs, datas], open(os.path.join(OUT, 'stubs.json'), 'w'))
print(len(funcs), 'functions', len(datas), 'data; image', os.path.exists(exe))
