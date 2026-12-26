# Measured idioms, /O1 unless said otherwise
- `push K; pop reg` = small constant; `and [m], 0` = store 0; `or reg, -1` = -1; `xor r,r; inc r` = 1. All normal, just write the value.
- A forwarding function becomes `jmp callee` when the arguments stay where they are. If retail pushes them again and calls, one parameter is
  8 bytes wide (`__int64` or an 8-byte struct by value) (3a06f2, 3a06b7), or the types of the results differ.
- By-value xuid (12 bytes): `sub esp,0xc; mov edi,esp; ...; movsd x3`. The pushes AFTER the `sub esp` are the parameters BEFORE it (3a084c).
- `GetLastError()` called three times with `& 0xffff | 0x80070000` = `HRESULT_FROM_WIN32(GetLastError())`; two leftover tests after it
  (`test edi,edi; jl; mov edi,0x80004005`) = a wrapper that turns success into E_FAIL.
- `mov eax,0; mov ecx,offset; mov edx,1; cmpxchg [ecx],edx` = `try_lock(&data)` in `while (try_lock(&x)) sleep(0);` (3a0d36).
- `neg ecx; sbb ecx,ecx; and ecx,eax` with eax = p - K = a cast to a base class at another offset, null stays null (dsound 37c6e5).
- Product order in float sums follows the source: write `b->z * a->y`, not `a->y * b->z`, if retail loads b->z first.
- `((s_user *)base)[i].a` with a 0x70-byte struct compiles to `imul edx,i,0x70; mov r,[edx+eax]`, the retail addressing of a per-user table (3a6374).
- A function whose last act is a call and that returns nothing in retail: `return callee(...);` with the callee returning HRESULT leaves eax alone; `callee(...); return 0;` adds `xor eax,eax` (3a67ab).
