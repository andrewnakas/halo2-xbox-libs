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
- Dead parameter slots are reused by the compiler for spilled temporaries/unused out-variables ([ebp+8] holds a result or a base pointer after the parameter is dead); to keep unused out-variables off the param slot, put them in one local struct (3a85d4, 3a87b3).
- Functions defined later in the same file get inlined into earlier callers at /O1: the callee was in another source file (3a88e3, 3a89dd): use a second file.
- `switch` with explicit `case 1: break; case 2: break;` keeps the `dec eax; je` chain; merged `case 1: case 2: case 3:` becomes a compare tree (3a88e3).
- Wrapper that re-pushes all its arguments instead of `jmp` = one parameter is `qword`; any position gives the same bytes (3a8321).
- Member function pointers stored or pushed as 4 bytes: declare the class first as `struct __single_inheritance c_x;`, otherwise they take 16 (3a5aea).
- `repe cmpsb` followed by `sbb r,r; sbb r,-1; test r,r` = an inline helper with a named result: `int d = memcmp(a, b, 8); return d;`.
  Returning memcmp directly gives `repe cmpsd` + `jne` (3a5fa9). Needs `/Oi`, as do inline `rep movsd/stosd` from memcpy/memset.
- A loop keeps `[base + i*8 + K]` when the array pointer is a local (`qword *ids = body->ids; ids[i] = ...`); `body->ids[i]` gets its own moving pointer (3a6281).
- `if (r == 0) return 0;` and `if (r == 0) return r;`/`break` give the same code but save registers at different places (3a5a13: early `push edi` = return 0).
- A cleanup block at the end that failures jump into past its test = `goto done; ... done: if (FAILED(result)) {...} return result;`, not a label inside the block (3a4fd5, 3a55d3).
- One error block reached from two tests = the block written twice in the source; the compiler merges them (3a4fd5 socket/bind).
- `mov eax,[m]; push ecx; push eax` after filling a struct = the call sits in a small `__forceinline` helper that takes the value as a parameter (3a55d3).
- Wrong temporaries late in a function with several i/j loops: swap the roles of i and j in an EARLIER loop, or let a loop declare its own (3a4fd5: 5 rows fixed).
- `test r,r` + `and [m],0` where ours has `cmp r,zero` + `mov [m],zero`: assign the result first (`result = p; head = p->next; p->next = 0;`) (3a5d78).
- 64-bit test against 0: `mov; or; jne` = `id == 0` on a qword; `cmp [m],r; jne; cmp [m+4],r` = the two halves tested apart (3a5e69).
- /O2 ltcg: `// @taken` in the main source = only functions whose address retail takes keep their declared convention (the d3d8 render-state table); all others get registers. `/d2inlT40`: `inline` helpers stay calls, use `__forceinline`.
- /O2 ltcg: push-buffer stores in strict source order = the pointer is `volatile dword *`; an argument with a branch (`a && b ? 1 : 0`) computed before the method store = a `__forceinline push_1(push, method, value)` helper (3f54f0, 3f5590).
- /O2 ltcg: retail keeps a store to a global before a load through a pointer, ours hoists the load: the global is an element of an array that somebody indexes with a variable (3f5a60: make the render states one array).
- /O2 ltcg: a float parameter copied `mov [esp+c],ebx; fld [esp+c]` = `as_float(value)`, a forced inline helper around `*(float *)&value` (3f5730).
