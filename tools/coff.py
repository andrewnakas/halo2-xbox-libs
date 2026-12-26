"""Minimal COFF object reader."""
import struct


class Obj:
    def __init__(self, data):
        self.data = data
        _, nsec, _, symptr, nsym, opt, _ = struct.unpack_from('<HHIIIHH', data, 0)
        self.secs = []
        for i in range(nsec):
            o = 20 + opt + 40 * i
            name = data[o:o + 8].rstrip(b'\0').decode('latin1')
            vsize, va, rsize, rptr, relptr, _, nrel, _, ch = struct.unpack_from('<IIIIIIHHI', data, o + 8)
            rel = [struct.unpack_from('<IIH', data, relptr + 10 * r) for r in range(nrel)]
            self.secs.append(dict(i=i + 1, name=name, size=rsize, data=data[rptr:rptr + rsize] if rptr else b'\0' * rsize,
                                  bss=not rptr, rel=rel, ch=ch, syms=[]))
        strtab = symptr + 18 * nsym
        self.syms = {}
        i = 0
        while i < nsym:
            o = symptr + 18 * i
            raw = data[o:o + 8]
            if raw[:4] == b'\0\0\0\0':
                so = strtab + struct.unpack_from('<I', raw, 4)[0]
                name = data[so:data.index(b'\0', so)].decode('latin1')
            else:
                name = raw.rstrip(b'\0').decode('latin1')
            value, sec, typ, cls, naux = struct.unpack_from('<IhHBB', data, o + 8)
            s = dict(name=name, value=value, sec=sec, typ=typ, cls=cls, i=i)
            self.syms[i] = s
            if sec > 0 and not (cls == 3 and naux and value == 0 and name.startswith('.')):
                self.secs[sec - 1]['syms'].append(s)
            i += 1 + naux
        for s in self.secs:
            s['syms'].sort(key=lambda x: x['value'])

    def functions(self):
        """(symbol, section) of each function; sections hold one function each under /Gy"""
        out = []
        for s in self.secs:
            if s['ch'] & 0x20:
                for y in s['syms']:
                    if (y['typ'] >> 4) == 2:
                        out.append((y, s))
        return out
