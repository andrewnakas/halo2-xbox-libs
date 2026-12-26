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
- /O2 ltcg: `// @taken` in the main source = only functions whose address retail takes keep their declared convention (the d3d8 render-state table); all others get registers. d3d8 = `/O2 /Ob1 /Gz` (nothing is inlined that is not marked), helpers `__forceinline`.
- /O2 ltcg: a loop on a hardware register: read it into a named local (`do value = r->x; while (value & 0x10000);`), otherwise registers and shared constants differ (3fade0, 3fa900).
- /O2 ltcg: push-buffer stores in strict source order = the pointer is `volatile dword *`; an argument with a branch (`a && b ? 1 : 0`) computed before the method store = a `__forceinline push_1(push, method, value)` helper (3f54f0, 3f5590).
- /O2 ltcg: retail keeps a store to a global before a load through a pointer, ours hoists the load: the global is an element of an array that somebody indexes with a variable (3f5a60: make the render states one array).
- /O2 ltcg: a float parameter copied `mov [esp+c],ebx; fld [esp+c]` = `as_float(value)`, a forced inline helper around `*(float *)&value` (3f5730).
- Retail inlines nothing that is not marked, yet calls tiny functions of the same file: add `/Ob1` to the flags (all of dsound). Better than `#pragma auto_inline(off)`,
  which also stops `inline`/`__forceinline` functions DEFINED behind it, template instances and the constructors/destructors the compiler generates.
- A guard object (constructor takes a lock, destructor releases it) gives the release block again before every early `return` (37b198, all of dsound).
  An empty guard object whose methods are visible and ignore `this` gets its address from a parameter's slot: `lea ecx,[ebp+8]; call` (379f7a, 37b138).
- A stubborn function that ignores every respelling: look at its CALLEES. One that stands earlier in the same retail source changes registers, constants and reloads
  in the caller when its body is visible (it shows whether a passed pointer escapes). Quick test: paste the neighbour files in front into one scratch source (37c825:
  about 1900 generated respellings gave nothing, the body of 37bc89 in the file gave the match at once).
- A register that stays alive over a call (`lea edx,[..]; call f; mov [edx],eax`) or a global not read again after a call = the callee stands in the same
  file: define it there too, `static` or `__declspec(noinline)` in the class (37c825, 37ba6f).
- `mov [x],K` behind `test byte [guard],1; jne; or [guard],1` = a local `static` whose initial value comes from an inline function returning the constant (37ba6f).
- A loop that sets bytes to one value becomes `lea edi; mov eax,0x01010101; rep stosd; stosw; stosb`; `memset` has the `mov eax` before the `lea edi` (37cc6a).
- `mov eax,[esi]; push arg; push eax; call` where a plain call gives `push arg; push [esi]` = the call sits in an inline member function of the pointed-to class (37c70f, 37d5f1).
- Outer loop counting 0,8,16.. with a pointer moving along = `i * 8` and `array[i]` with one index `i`; writing both variables by hand swaps `lea [ecx+eax]` (37d5f1).
- `sub ecx,esi; add [eax+K],ecx; mov [eax+K2],esi`: keep the old value in a local, store the new one, then use the difference (37a629).
- Wrong home of a small local ([ebp+8] instead of [ebp-4]): declare it one scope further out (37c70f).
- `call [eax+4]` with `sub [esp+4],K; jmp` thunks = stdcall virtual methods of a class with two bases; name the method the same in both bases (37b184).
- A derived class with nothing but a generated destructor shares the vtable of its base (the linker folds equal functions and tables): give both names the same address (37cc6a).
- A shared block with a `jne` BACKWARDS into it (first test falls into it, second jumps up) = the block written twice, the second time inside `else`: `if (a) { X } else { if (b) { X } return y; }`; `if (a) {X} if (b) {X}` merges into one `||` (320fc6).
- `and r, K; je` in front of a compare chain that skips everything = the switch has a `case 0:` with a statement without effect (`result |= 0;`); an empty `case 0: break;` disappears (32116c).
- A call that never returns stands at the end of the code, behind the returns = `switch (x) { case K: stop(); default: return 0; }`; with `if` it stays in line (322ca3).
- A derived destructor called instead of inlined, though it is one store and a jump: the file has `/GX`; constructors declared `throw()` then keep functions free of an EH frame (3202df, 32031e).
- `call f` followed by more code where ours ends in `jmp f`: f only throws, and our compiler saw it in the same file; use a second file (3202bb).
- Every parameter reloaded before each use (`mov eax,[ebp+8]; mov eax,[eax+4]`), but short `/Os` forms = `#pragma optimize("g", off)` around the function (3221cb, 322104).
- A filter in `__except` that copies `[ebp-14]` from local to local = a `__forceinline` filter function (322cd2).
- A callback called with ecx = object: a pointer to member of a `struct __single_inheritance x;`, `((x *)p->*callback)()` (322d01).
- `mov eax, 0xffff; cmp si, ax; je` to a plain return = `if (c == WEOF) return WEOF;`, the constant serves both (321846).
- `movsx` of a vararg passed to an unsigned short parameter = a named `short` local between them; a cast alone gives `movzx` (323158).
- Two 8-byte stack slots swapped: a local `char[5]` sorts behind a double, `char[6]` before it (323158).
- Inline assembly: `align 4` pads like the assembler (`lea ecx,[ecx+0]`), but from ten bytes on it writes a jump; `cmp al, dl` is `3A /r` there, `38 /r` from ml.exe (3217c0, 3238e0).
- /O2 ltcg: two equal tails that retail does NOT merge: write their two stores in opposite order (tails are merged before the scheduler sorts them) (3fa880).
- /O2 ltcg: ring searches and the like: give `segments`, `mask`, `end` names before the loop; the spill slots then come out (3fa780). A call result passed on: nest the calls, `f(a, g(b))`, and put the computed parameter last (3fa970).
- /O2 ltcg: the linker compiles callees before callers, starting from the LAST function of the LAST object. In a call cycle the function that is entered first keeps its stack convention for the calls that are compiled before it: keep the `@with` files in address order; while the end of the library is missing, end the last file with a small stand-in caller of the function that retail entered first (3fa970 -> 3fa680 -> 3faae0 -> 3fa970).
- `mov [m],0` (7 bytes) or `mov [m],eax` where ours has `and [m],0` / `and [m],eax`: the member is `volatile` (334c25, 3335e0).
- 64-bit test against 0 as `cmp [m],r; jne; cmp [m+4],r` also comes from the constant on the left, `0 == time` / `0 != time`; `0.0 == x` likewise loads x first (336236, 3365bb, 336326).
- `mov dx,[eax+2]; add eax,4` in a copy loop, without a pointer moved by 2 before it = `(word)(*from++ >> 16)` with a dword pointer (334d1f).
- `x ? 0 : K` as `neg; sbb; and; add` where retail branches (`jne; mov eax,K; jmp; xor eax,eax`): one more condition whose arms are equal keeps the branch (3348d4).
- A result that lives on the stack in ours but in a register in retail (or a constant shared in one): fill arrays with a `for` loop instead of `memset`; the bytes of the fill stay the same, the registers of the whole function change (335ef0).
- `test eax,eax; jne; ret` returning the null itself, and `mov eax,[m]; test; je end; ...; end: ret` = `if (p == 0) return 0;` with the null test first, or one variable for pointer and result (3348c8, 332706).
- Success code behind the `ret`, jumping back to the epilogue = `goto done; ... done: if (FAILED(result)) clean_up(); return result;`: the compiler threads the jump past the test (335ef0, 336116, 3374b0).
- `(x + 0x1000 - w) & 0xfff` loses the 0x1000; retail keeps `lea r,[x+0x1000]` when the sum has a name of its own (336384).
- Constructor stores out of declaration order: the first group is the initialiser list (always in declaration order), the rest are assignments in the body (334ac9).
- A copy of doubles by integer moves (`mov edx,[m]; mov [n],edx` twice) = `*(qword *)&a = *(qword *)&b`; a plain assignment gives `fld; fstp` (3369eb).
- The vector helpers `??_H` (020670) and `??_I` (0318d0) that /O1 files emit for `new[]`/`delete[]` differ from retail's /O2 copies; map them with `// @symbol`, their "near" rows mean nothing.
- Two constants in swapped registers early in a function with a loop later: declare the loop's variables inside the block of the loop, not at the top of the function (3271ca).
- Stack slots of locals are sorted by how often the SOURCE names them, before equal tails are merged: a slot out of order = a block that is written twice in the source (3252d4: `case 'c'` and `case 's'` each test the flag).
- A double copied by two `mov` pairs instead of `fld/fstp` = copied as `*(__int64 *)&to = *(__int64 *)&from` (3248f7).
- `add r, -K` where ours has `sub r, K` = the difference goes into a second variable: `y = x - K;` (3246b5).
- `push 5; jmp L; push 2; jmp L; .. L: pop eax; ret` = an else-if chain that sets a result variable, with one `return` at the end; several returns give `pop eax; ret` each (3248ca).
- `add ecx, eax; mov byte [ecx+4], 0xc1` where ours has one `mov byte [eax+ecx+4]` = two statements, `p->flags = 0x81; p->flags |= 0x40;`, folded (32632c).
- `mov word [ebp+c], bx` before the address is passed, where ours stores the whole register = the local is an array (`wchar_t text[2]`), not a plain `wchar_t` (326391).
- A filter of `__except` that writes 1 or 0 into a local = a `__forceinline` function with `if (..) return 1; else return 0;`; `return a && b;` leaves the value in eax (326d82).
- The code of `__finally` stands before the epilogue instead of behind `ret` = the last call was declared `__declspec(noreturn)`; retail declared it without (3242e8, KeBugCheck).
- `mov ecx, fs:[4]; mov r, [ecx+index*4]; add r, 0xc` = the address of a `__declspec(thread)` variable; give `__tls_array` 0x4 and `__tls_index` with `@symbol` (326079).
