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
- /O2 ltcg: compile order decides conventions. The linker walks the call graph depth first from the external functions, LAST function of the LAST object first, and visits the callees of a function in the order in which the caller's source DECLARES them first (so the order of the declarations in a header counts; not the call frequency). A function that some function compiled before it calls (call cycles) keeps its declared convention, all others may get registers. `tools/lttrace.py MAIN order` prints the true order. d3d8: a public function that calls 3fa970 stands last in the link (palette.cpp), which gives the push buffer cycle retail's conventions without any stand-in caller.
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
- Early exits that stay in place with their own `or eax,-1; jmp` and a `push esi` that comes after the first test = the test is an inline `bool` method, `if (!started()) {...}`; the same `a == 0 || b == 0` written in the function itself merges the exits at the end and saves esi first (3ceb6f, 3cd893).
- The same failure block standing one jump further down = the code goes through a variable: `long error = bad ? K : 0; if (report_error(error)) return -1;` (3cda55, 3ce35a, 3ce595).
- `push e; call SetLastError; jmp <the first or eax,-1>` at the end = `if (report_error(error)) return -1; return 0;` with a `__forceinline bool`; the whole ending inside a helper that returns -1/0 does not give it (3cd893).
- A byte kept at `[ebp-4]` where ours uses `[ebp-1]` = a structure with that one member (3cdf52; the old irql).
- `mov ch,al; mov cl,ah; mov ax,cx` = `_byteswap_ushort`, `bswap` = `_byteswap_ulong`: both are intrinsics with `/Oi` + `#pragma intrinsic` (3ce184, 3ce17b).
- `cmpxchg` with big constants loaded directly (`mov eax,0x2b434f53`) = literals inside the `__asm`; passed as parameters they go through stack slots, only 0 and 1 of a `long` are put in (3cd748).
- Of two equal tails the compiler keeps the FIRST when both leave by `break`, the later one when the earlier leaves by `goto` to a label after the switch. Tails with different targets (`done:`, a label before the closing brace) also sort the blocks (3cda55, 3ce35a).
- `a |= x ? K : 0;` lines are re-sorted into one sum; a condition with equal arms around the last one keeps them apart (3cddd8). A test without effect that names a variable also keeps its register to the end: `pop esi` at the exit instead of in the middle (3cd9f9).
- `or cx, dx; cmp cx, K` where ours has `or ecx, edx` = `if ((word)(x | y) < K) return 1; return 2;`, not `? 1 : 2` (3d04b9).
- `mov [m],-8; sub [m],base; ... lea ecx,[ecx+esi]` beside a moving pointer = the index is computed in the loop, `long n = count + i;`, instead of a counter of its own (3cdcfa).
- Variables that stay in memory although a register is free: the order of the declarations, and `a = b = c = 0;` in place of three initialisers; try 100-200 random orders with a script (3cfd9b).
- `neg edi` before a loop and `[edi+esi+K]` in it = several pointers moved together (`out`, two or three tables); one more pointer that stays apart in memory was set from the structure member again, not from a local copy (3d087b).
- `cmp eax,0; mov [slot],eax` and the last stack slot for a value passed by address = it is copied into a one-element array first (3cd2a6).
- `push ctor; push n; ...; rep stosd; ...; call 020670` = `operator new` with `memset` inside, a `__forceinline` constructor, and array members whose class has an empty `noinline` constructor (3cd370).
- `return SUCCEEDED(s) ? 0 : convert(s);` gives `jl; xor eax,eax; jmp; push eax; call`, `FAILED(s) ? convert(s) : 0` the other order (3cd893).
- Our compiler knows which registers a function of the same file leaves alone and keeps values in ecx/edx over the call; retail's libraries never do. A value in esi/edi/ebx (or reloaded) in retail and in ecx/edx in ours = put the callee into a second file (`<start>_b.cpp`); no flag switches it off (40b329, 40b395, 40b783).
- A field re-read after a store to another field of the same structure = the store went through a pointer: a `__forceinline` helper with a pointer parameter (`raise(&most, value)`, 408f92), or a local `s_transfer *transfer = &unit->transfer;` declared in the block that uses it (40bab8, 40be76). Declared at the top of a function with branches the pointer takes a register instead.
- `and eax, 6; cmp al, 2` = constant on the left, `if (2 == (x & 6))`; `(x & 6) == 2` gives `and al, 6` (40b9ea).
- `jne L1; ..; je L2; L1: failure; jmp end; L2:` where ours moves the failure to the end = the condition is a `__forceinline` function returning `a && b`, `if (!is_ready(p)) ...` (40b5c9).
- `lea r, [r + symbol]` where ours has `add r, symbol` = the address expression `&table[i]` is written out at both uses, not kept in a named pointer (4091cc).
- `path[i]` with an index register instead of a moving pointer: write `i--; path[i] = f(path[i + 1]);`, not `path[i - 1] = f(path[i]); i--;` (40b60b).
- Filling request structures: direct assignments (a macro), not a `__forceinline` function, if retail evaluates each argument at its own store; the store order in the source is mostly the order in retail (40a353, 40a689, 409e96).
- High half of a flag byte counted with `and al,0xf0; add al,0x10; and cl,0xf; xor al,cl` = a 4-bit bit-field, `errors++` (40a297). A top bit flipped by `mov ecx,eax; not ecx; xor ecx,eax; and ecx,0x7fffffff; not eax; xor ecx,eax` = `field ^= 1` on a 1-bit field (4091cc).
- `mul` of two dwords into a qword where ours calls `__allmul` with `cdq`: the factor made from a `word` must come out of an inline function into a `dword` variable first (40b783).
- `xor ecx,ecx; cmp [m],ecx` in the middle of a function where ours has `cmp [m],0` = nested `if (alive) { if (ok) .. else .. } else ..`, not `goto` to shared error code (409994).
- `mov ecx, node; jne L2; ..; je L1; .. L1: mov ecx, node; L2: push K; call fail` = the tests behind `jne` have their own `{ node->fail(K); return; }`, the null tests are nested `if (p) {..}` that fall to one `fail(K)` at the end (409c55; same shape in 4104a8).
- `movzx edi, [field]` long before its store = `n = field; ..; to = n;` with other statements in between; a size that comes back from edx after an inline memset = the size has a second variable, `dword bytes = size; memset(p, 0, bytes); end = p + bytes;` (409463).
- A sum of fields keeps one order whatever the source order is; reading the fields through a local pointer (`list[0].x + list[5].x + list[10].x`) changes it (408f92).
- The source order of `case` blocks does not move them in retail's layout, but it decides which of two equal tails stays (40bab8: `case 4` had to stand before `case 5`).
- /O2: a load of a global moved over a store through a pointer, `x++` as `mov r,[m]; inc r; mov [m],r`, no reload of a global inside a loop: the global is `static` in this file, `static u32 data_56cfac;` (a static whose address is never taken cannot alias); `extern` pins the order (3e2e50, 3e0af0).
- /O2: `cmp [m],0; mov [m],1; jne` = the store is written in both branches, `if (m == 0) { m = 1; .. } else { m = 1; .. }` (3e40d0, 3e3380).
- /O2: `rep stos`/`rep movs` tail shared by two paths, entered with edi already set on one of them = memset/memcpy written in both branches (3e04a0).
- /O2: arguments of an inlined helper are evaluated right to left and stay in that order: the parameter order can be read from the order of the loads (3e0530, 3e0af0).
- /O2: `if (a || b) A else B` puts B first; `whole = a || b; if (whole) A else B` puts A first (3e1a10: 400 rows).
- /O2: `return 0` in place behind the first tests, where ours jumps to the end of the function = the null test stands alone: `if (p == 0) return 0; if (..) return 0;` (3e2330, 3e2870).
- /O2: `x & ~1` computed twice = the bit has a name, `key = x & 1; return x ^ key;`: folded only after common subexpressions were merged (3e0820).
- /O2: `(((t >> 30) & 1) + 1) << 3) == 8` folds to `shr 0x1b; and 8; neg; sbb; inc`; the same with `* 8` does not fold (3e0af0).
- /O2: `fmul dword [K]` after a `double` function (log10) = the result goes through a `float` variable; a cast or a constant expression gives `fmul qword` (3e3120).
- /O2: store, then load of another member, never swapped = the store is the last statement of an inline helper (3e39a0).
- /O2: scratch slots of inline-assembly helpers land on an address-taken local when that local is declared inside the loop body, not at the top (3e2870).
- Tail merging keeps the copy that stands LAST among branches that run into the same join, the FIRST among explicit jumps to it. Retail keeps another copy than ours =
  some exits are `goto done` (label after the switch/loop), others `break` or plain fall-through (3a1e60, 3a2c1d: all failures `goto done`, the last `else` of a chain falls out of it).
- Failure blocks collected behind the loop, after blocks that end in `break` = they leave by `goto done`; `break` still belongs to the loop (its test is threaded away) (3a23e4, 3a2c1d).
- `again = 1; break;` in `do { again = 0; switch ... } while (again);` compiles to direct jumps to the loop head, the flag shows up in one or two places only (3a23e4).
- A block that continues right after the first of two alternatives while the second one jumps back to it = a flag tested twice: `if (!bad) { if (x) bad = 1; else {A} } if (bad) {B} C` (3a1bcb).
- `if (p == 0) { ...; result = E; goto done; } ...; done: if (FAILED(result)) *out = 0; return result;` puts the epilogue into the failure block, success jumps back to it (3a2a72, 3a346d).
- Bytes of two locals written without interleaving with a string move into the other one, and a hole between them = members of one local struct (3a1bcb: serial and key).
- A loop counter that lives in memory and is multiplied out every time (`mov eax,[i]; imul eax,eax,0x70`) = its address is taken somewhere in the function, e.g. it also serves as a size argument (3a3a80).
- `(result & 0xffff) == K` written out each time and a named `code` variable choose different registers (3a1e60: expression, 3a174c: variable).
- A call whose arguments are pushed between the stores that fill its structures (WSASendTo style) = a `__forceinline` wrapper with all arguments as parameters (3a1630).
- A store to a field of a nested structure that retail does before the next pushes and ours after them, or an equal load that retail repeats and ours shares: the nested structure is reached through a local pointer (`header = &stream->header;`). It folds to the same `[reg+disp]`, but no store or load is moved across it (3899c3, 38aaef).
- Of several equal tails, which copy stays depends on the source: the order of the `case`s (387e3a), separate `if (a) X; else if (b) X;` instead of `||` (388463), and `error = f(); if (error != 0) return error;` written out in every branch instead of one test behind the chain (38985a).
- The compiler knows which registers a callee of the same file leaves alone and keeps values in ecx/edx over the call (387710). If retail saves esi/edi instead, the callee is defined inside its class (the linker may replace it) (387bff).
- An unused `push ecx` slot in a function with `fild` of a parameter = the parameters are one 8-byte structure or `qword` by value (388b7d).
- A call result computed before the arguments of the next call are pushed, where ours pushes some first and calls in between: the variable that receives it has its address taken (38ae77).
- Result variable at [ebp-4] and loop values in the parameter's slot, ours the other way round: declare `long result = 0;` before the locals that are loaded from the parameters (38a886, 38abac).
- A pointer member tested as `cmp [m],0` and loaded again for the store = the member is a `volatile` pointer (387503).
- /O2 ltcg: a parameter whose register inside the function is ebp is passed on the stack; one in eax/ecx/edx/ebx/esi/edi is passed in a register. Fix the register allocation first, the convention follows.
- /O2 ltcg: `lea edx,[eax+0x14]` after the first pushes, eax and edx both used = two variables: `start = begin_push(); ...; push = start + 5;` (3f98f0, 3f8760).
- Blocks out of order in a function whose body is an endless loop: a `return 0;` behind the loop, though never reached, changes which copies of equal tails stay (388777).
- The end of a block sits in the middle of the function, far from the block it belongs to = the whole block was written twice, once per branch; the front half was merged into one copy, the rest into the other (388777: the read behind both the plain and the packed payloads).
- Block reached by a backward `jmp` that begins with `mov r,K` in the first copy and `xor r,r` in the second: `if (a) { r = K; unlock(); } else { ...; unlock(); return 0; } return r;` (387a4b).
- Which of two constants gets a register at the TOP of a large function (`xor edi,edi; inc edi` = 1 or `push 3; pop edi`) can hang on a `break`/`goto done` at the end of a case far below: fix the order of the exits first (3a3a80).
- Frame smaller than retail by the size of one local = locals of inner scopes share a slot; declare the one that must not share at the top of the function (3a3a80).
- An `else if` test repeated behind the inlined search (`cmp eax,-1` after `or eax,-1` and also after the hit) = the search is a `__forceinline` helper returning -1 (3a38b7).
- Two different `push`es of one argument with a `jmp` between them = the whole call stands in both branches of an if/else (3a0904 HeapCreate; 3a105a memcpy).
- /O2 and /O1 ltcg: functions of a call cycle that keep `this` in ecx (3feff0, 4022b8) are C++ members: write them as members, so that their fallback convention is thiscall, not stdcall.
- Order of reloads at the top of a loop (`mov esi,[a]; mov edi,[b]` swapped), far from the cause: `p = s->list = malloc(..);` in one statement instead of two (389427).
- The house style of the online library: `HRESULT result; T *made = 0; ... { result = E; goto done; }` written out at every failure, `done: if (FAILED(result)) { if (made != 0) free(made); } return result;`,
  only `if (this == 0) return E;` returns directly. Shared `goto no_memory` labels and returns in the middle change zero registers, spills and even the frame (3a71e3, 3a88e3, 3a87b3, 3a69a3, 3a9f0c).
- ebp frame or not: in 3a0620..3c5000 every function with 5 or more remaining stack operands has a frame, with 4 or fewer (and no locals) none. Ours without a frame and with ebp holding a parameter or a constant =
  constants shared too eagerly; write the failures out one by one as above (3a71e3).
- `dec eax; je A; dec eax; je A; dec eax; je A` = every `case` has a statement of its own that is merged later (`case 1: result = 0; break; case 2: result = 0; break;`, 3a88e3; the same check and assignment in two cases, 3a680e).
  Empty or stacked cases become `sub eax, 4` or a range compare.
- Argument pushes that begin before (or after) a size is computed, ours the other way round: the sum has its own variable, `total = a->length + (word)length + 0x58;` (3a7da3, 3a7fa5).
- A `call` without `mov ecx,this` inside a member function whose other calls all have it = the callee is a plain `__stdcall` function, not a member (3b46fc, 3b4722 in 3a71e3).
- `lea edi,[ecx+eax]` once behind a join, where ours has `add edx,eax`: the pointer is assigned at the end of BOTH branches (3a94b5: 60 rows).
- Two locals share a stack slot only if they are declared in blocks that do not contain each other: `if (x) { qword time; ... } { long method; ... }` (3a94b5).
- A moving pointer with another base than ours (`[esi]` = second field): a field used twice gets a local, `callback = list[i].add; if (callback != 0 ...) callback(...)` (3a9c60, 3aa003). `p++, i++` in the `for` header come out in that order (3a8cfa).
- An expression that appears in both arms of `c ? f(a + b, k) : g(a + b, k)` instead of a variable in front of it changes the registers of the whole function (3a9299).
- `add [m],eax; mov eax,[global]; adc [m+4],edx` at /O1 too: the global is `static` in this file, not `extern` (3a84d8).
- One address for two functions: the linker folded equal bodies (3a9208 returns the user of a message task and the flags of an attribute buffer; 3a9044's callers keep the full register of its `word` result).
- Two operands loaded in swapped registers (`movzx cx,[a]; movzx ax,[b]`) that no respelling of the sum changes: an EARLIER statement stored one of them; store it from a named local (`value = *data; ...; p->b = value;`) and test the local (389dcb).
- An `inline` function is called, not inlined, from inside a `__try` block: use a macro there (file handles: 3276e3) or a `__forceinline` function (328813).
- `movsx edx,dl; jmp; push 0x30; pop edx; mov [eax],dl` = both arms of `?:` are `int`: in C a character constant is one, in C++ write `*digits ? *digits++ : (int)'0'` (329249).
- A loop value that is stored to the stack and loaded again at once, while a less used value has a register = a `volatile` local (328b2c); a sum passed as pointer and read through it with the
  product already in eax = the read is `*(volatile unsigned long *)` (329798).
- Callees of the same file come first: only when `328b2c` matched did its caller 328ba7 get retail's registers (31 rows at once), because the compiler knows what the callee overwrites.
- All callee-saved registers rotated in a large function: priority = uses x values used in that block, minus the blocks a value only lives through. One more NAMED value in a small block is enough,
  also in an error branch (`unsigned long error = GetLastError(); _dosmaperr(error);`, 328354: 43 rows to 2).
- `[esi + ecx]` for `[ecx + esi]`, or two factors swapped, and no spelling at that place helps: the order depends on how many different expressions stand BEFORE it. Name a condition far in front: `bool text = a || b; if (text)` (328354, 329798).
- `add eax,eax` before the test of an inner loop, a multiplication by 2 that does not become a moving pointer = `int x = i << 1;`, not `i * 2` (329798).
- `lea edi,[eax + ebx*4]` straight into `rep stosd` = the clearing loop has an index of its own, `for (int i = index + 1; ...)` (328a86).
- Several endings that retail keeps in the order "ordinary, third error, first, second" = flags: `if (x > max) overflow = 1; else if (..) underflow = 1; else {..}` and `if (overflow) .. else if (underflow) ..` at the end; nothing is left of the flags (328d85).
- A test that ours skips by a direct jump (its result is known from the test before): read the value once into the variable, then mask it there: `e = v.exponent; sign = e & 0x8000; e &= 0x7fff;` (329a30).
- `.asm` files: `test` puts its FIRST operand into the r/m field's partner: for a listed `test ch, cl` write `test cl, ch`. A function row needs `proc near`; an entry inside it is a `name::` label.
- d3d8 ltcg: reads of a hardware register go through a forced inline function that returns the value (`READ(base, offset)` in d3d8_miniport.h); a direct volatile read gives `cmp [m],0`, shared constants and other registers. In a retail row with `cmp [m],0` or `test [m],imm` read directly.
- `xor eax,eax; mov ax,word [m]; push eax` where ours has `movzx eax,word [m]; push eax` = the parameter of the callee is declared `word` (3b2024, 3b2a0a); a `byte` parameter likewise.
- `xor r,r; push r; push [low]` for a 64-bit argument, where ours has `push 0` = the parameter is a union/structure of 8 bytes by value, filled in a local (`at.value = low;`) or an inline function (3b2024, 3b2cbb).
- `mov eax,[m]; lea ecx,[..]; push ecx; push eax` where ours pushes `[m]` directly, only for some of the arguments = the call sits in a `__forceinline` member with exactly these as parameters; constants are written inside it (3b260d, 3b22c5).
- Two parameter slots swapped between a result variable and an inlined helper's operand: the slots go by the number of times the source names a variable; `goto done` with one `return result;` instead of several returns (3b2e89).
- `lea ebp,[esp - 0x68]; sub esp,N` (biased frame) where ours has `mov ebp,esp`: a work buffer passed to functions is declared as a plain array (`byte context[0x74];`), not as a structure (2d2938, 2d2afe).
- Equal tails, retail keeps the FIRST copy and later errors jump back to it, ours keeps the last: mix the two styles, `return 0;` at one end and `result = 0; goto done; ... done: return result;` at the other
  (either way round: 2d2a1d, 2d3115), or close the function with an if/else instead of a plain last statement (2d2488).
- A variable needs a higher register priority: write a statement that names it into both arms of an if/else (or the same failure call at every exit instead of one shared `goto fail`); the copies are merged again
  (2d1404 `*target = 0;`, 2d3fc2 the final call at three exits: 60 rows).
- A variable needs a LOWER priority: `if (a) return 0; if (b) return 0;` instead of `a || b`, or following checks written into both arms, in the region where it only lives (2d426c, 1060 bytes); or use two variables,
  one for the search and one for the found item (2d32e9: 73 rows to 1).
- `dec eax; je A; dec eax; jne A` in a switch: `case 1: goto current; default: current: ...` (2d2488, 2d2582).
- `mov eax,fs:[0x28]` whose value is not used = `if (current_irql() < 2) current_thread();` with inline functions that are one `__asm mov` each (2d1d3e).
- `cmp [g],0; jne; ...; mov eax,[g]; test eax,eax` where ours tests a register once = the first test reads the global through a volatile pointer (2d0834).
- A constant string copied byte by byte (`mov dl,[ecx]; mov [eax+ecx],dl`) and not with `movsd` = the source is a named `extern const char x[]`, not a literal (2d28db).
- `shr ecx,16; and ecx,15; shl ecx,16` not folded: the bit field gets `(word)(limit >> 16)` (2d1e10). The order of the stores into a structure passed by value follows the source.
- `test dword [m], 0x18`, a small mask that is NOT narrowed to `test byte` = the comparison has the constant in front: `0 != (x & 0x18)`, `0 == (x & 0x10)` (384a36; the same shape stands in 330c15).
- `shr eax,12; shl eax,12` kept = `x / 0x1000 * 0x1000`; `x >> 12 << 12` becomes one `and`, also with a sum in between (3848b6).
- `and [ebp-4],0` for a local that is only passed by address, missing in ours = our compiler saw that the callee never reads it: the callee stands in another source file (383c74).
- A `mov ecx,esi` in front of a call to a function that never reads ecx = that function is a member; its own callers keep ecx free for `this` (3835e0, 383436).
- `fld [parameter]; fmul [global]` where ours loads the global first = the global is a `const float x = 8388608.0f;` defined in the file, not `extern float` (383243, 38329a). It stays a named variable in .data.
- `or [ecx],4` on the variable just stored, where ours keeps the value in a register = `if (a) *p = 2; else *p = 1;` instead of `*p = a ? 2 : 1;` (3828d6).
- Two constants for the compares of a `switch` loaded in swapped order (`mov edi,0x100; mov ebx,0x200`) = the order of the `case`s in the source (3321d5: ascending, though the blocks come out descending).
- `[ecx + eax]` in a whole loop where ours has `[eax + ecx]` (index and base swapped) hangs on how often the source names the array in the loop: `dword *p = &a[i].x[j]; *p = ...;` instead of twice `a[i].x[j]` (3838a4).
- Of two neighbouring members of one structure, retail stores the first before it changes the second (`mov [m+2],ax; inc [m]`), or loads a member again after a store to another one, where ours swaps or shares them:
  one of them is used through a local pointer to the member itself, `short *index = &decoder->field_26;` ... `(*index)++` (38f70e, 38f83c, 38f5c2). It folds to `[reg+disp]`, but nothing is moved across it.
- `rep stosw` alone = `memset(p, 0, count * 2)` with a signed `long count` and /O1; with an unsigned count (or a loop) it becomes `rep stosd` and a tail (38fb92).
- /O2 ltcg: `xor ecx,eax; test ecx,0xfffffff` in front of a loop whose own test is `and eax,0xfffffff; cmp eax,ecx` = one `while ((a & M) != (b & M))`; the compiler rewrites only the first copy of the test (3fc530).
- /O2 ltcg: which of two scratch registers a parameter gets can change when another caller joins the link (3fae60 lost ecx/edx when 400d90 was added), so judge a leaf function only with all of its callers present.
- `test esi, 1` (6 bytes) where ours has the variable in ebx and `test bl, 1`, all registers of the function rotated = constant on the left, `if (0 == (state & 1))`; the other form is narrowed to a byte before registers are chosen (3b594b, the only one in the online library).
- `cmp eax, <zero register>; jl` to the cleanup with nothing stored, where ours has `test eax,eax` = the call goes to the result variable and leaves by `break`; the test behind the switch is threaded away (3b3f83).
- `lea r,[eax+esi+K]` against `[esi+eax+K]` (base and index swapped) can hang on any other statement of a large function: how an unrelated comparison is written (`2 > x`), or an exit changed from `goto` to `break` (3b3f83); let `./xl search` find it.
- Return blocks in the wrong order (`return 0` behind `ret`, jumping back) = the first test is split, `if (p == 0) return 0; if (p->count > K) return 0; for (..) if (..) return 0; return 1;`, instead of one `||` (3b572c, 3b56b7).
- `mov edi,[m]; add esi,edi; lea edx,[edi+0xc]` where ours reuses one register: the pointer behind the header is set before the end pointer that is made from the same value (3b317e).
- Registers of a whole function shifted by one after a `memset` of its object: the pointer to an inner structure is taken after the `memset`, not in the declarations (3b2e89).
- /O2: two callee-saved registers swapped in a loop, nothing else wrong = an assignment that changes nothing (`moved = 0;` once more in the restart block of the loop) stands in the source: it vanishes, but counts when registers are given out (3e35c0).
- /O2: a block of a loop that stands behind the `ret` and jumps back = the loop body calls an inlined helper that returns a value, `if (helper(..)) { .. }`: its failing path skips the caller's block (3e26e0: split call, both arms and result between helper and caller in all ways, one of them fits).
- Two locals side by side that retail only uses in memory, while ours keeps one in the slot of a dead parameter = both are fields of one local structure (`struct { dword count, left; } copy;`, 2d2ce1).
- The shared failure block with its `call` and the function's exit stand in the middle, and everything after it jumps back to them = the checks are a `__forceinline` function returning FALSE, `if (prepare(..)) {..} else fail(..);` (2d1b4e).
- A constant (2) has the register that retail gives to another one (0): priorities of constants hang on named values too; one more local (`const wchar *title = x->y->title;`) was enough (2d1b4e).
- `f(.., &body)` followed by stores through `body` that retail loads only once (ours reloads it before each store), or a load moved in front of a store to a local whose address goes to a function later in the loop =
  the body of that callee stands in front in the same file and does not keep the pointer (3b5bd8, 3b6d0e need 3b4bc3; the last rows of 3b7462 needed 3b552e).
- A member read before a call and used after it without a new load = the callee is visible and writes no memory (3b7b95 needs 3b53e3; 3b5b90 keeps `this` in ecx over 3b53cb). Look at the small functions of the chunk before yours first.
- `test eax,eax` directly in front of `xor ebx,ebx; mov [eax],ebx`, where ours compares with the zero register already = `if (p == 0) return E;` written in both branches that set p, merged later (3b5cf4).
- `lea edx,[ebx+K]; mov esi,ebx; mov ebx,edx` and members read through the copy, not through `lea r,[ebx+n]` = `name = data + K; data += K;`, both from the old value; `data = name;` or `name = data;` give other code (3b7b95).
- No `cmp i,4` behind a search loop, the found item handled behind the not-found part = the work is done inside the loop and leaves by `goto next` (3b8568).
- Common tail of a state machine where our compiler threads a known result past the test: `result = 0; finish: if (SUCCEEDED(result)) ..` with `goto finish` at the waiting exits and `break` at the others (3b5fd4);
  `break` for the finished steps, one `goto finish` in front of `if (SUCCEEDED(result) && !done) result = 0; else failed: clean_up();` (3b5e30).
- `mov ebx,[ebp-4]` (this) loaded again although ebx still has it, and the cleanup block standing behind the out-of-memory exit = `finish: if (SUCCEEDED(result)) zero: result = 0; else failed: clean_up();` where the finished
  steps `goto zero` and the out-of-memory exit goes to `finish`, not to `failed` (3b7462: 208 rows to 6).
- All stack slots of a large function shifted by one: a loop counter shared by all loops is named more often and sorts first; give one loop its own (3b7462).
- /O2: `test r,r; setne al` without `xor eax,eax` in front, or `neg ecx; sbb cl,cl; inc cl`, in a function that returns bool = `return x ? true : false;`; `return x != 0;` widens to eax (32aec0, 32ee00, 329e40).
- /O2 /GX: stores of a constructor that stand before the store of the exception state (`mov [esp+0x14],edi` in the middle of the zeroing), where ours has the state first = these members are `volatile` (32fea0).
- /O2 /GX: `inc` of a member before `mov [esp+4],esi` (the spill of `this`) in a destructor = the objects destroyed after it belong to a base class: put an intermediate class between (32f6e0).
- /O2: a bool at offset 1 behind a base with a constructor = the class has two empty bases (one with static functions only); members of a class with one empty base start at 0 (32f740, 32c490).
- /O2: `lea r,[esi+0x3c]` inside the branch behind `if (locked && id != owner)` = `if (must_lock()) lock.claim();` in the owner; passing `&lock` to a helper that tests computes the address before the test (32b850).
- /O2: where a loop pointer is set tells what it is. Behind the guard (`test n,n; jle; mov ecx,[p]`) = no variable, the compiler made it: `a[k]` with `k++` in an `if`, `(i + 1) * step`, `start + i`; before the guard = a variable of its own, `next = block; ... next += bytes;` (32c490, 32f5d0, 32b4c0).
- /O2: expressions are folded through one name, not two: `lea a,[n*4+0x40]; lea b,[a+0x1f]` = every step has a name; `shl a,3; lea r,[a+b*8]` instead of `(a+b)<<3` = both products have names (32b4c0, 32d600, 32da70).
- /O2: scratch registers shifted by one at the end of a function (`mov ecx,[..]; mov eax,[..]` swapped) = the last call goes through a small inline accessor, `cache->get_parent()->f(x)` (32b2c0, 32f5d0).
- /O2: `test edx,eax` with the mask first, in a bit search = the word is read through a reference, `dword &bits = v[i]; for (; bits & mask; mask >>= 2)`, and written as `v[i] |= ...` (32f500, 32f3b0).
- /O2: `test eax,eax; je A; add eax,-8; jmp B; A: xor eax,eax; B: test eax,eax` not threaded = an inline helper `T *p; if (link) p = (T *)(link - 8); else p = 0; return p;` (32d9c0).
- /O2: `mov [m],0` where ours stores a register that is known to be zero = a flag declared before the store (`bool passed = false; p->address = 0;`) (32bbb0).
- /O2: a value loaded before a call it is compared with (`mov ebx,[g]; call f; cmp eax,ebx`) = `f() >= limit()` with an inline accessor for the global (32c490).
- /O2: identical `return` blocks behind both branches, each `je` to its own copy = the return statement stands in both branches (32cb20).
- /O2: `cmovge` appears only with /arch:SSE (32e360).
- /O2 /GX: the unwind block of `new (&a[i + n]) T` computes the address again with the operands in source order, `i + n` is not `n + i` (32a850). The guard word of a static local is `?$S1@?BD@???0c_x@@...@4IA`; the letters behind `@?` count the scopes, read the name from the object and map it with `// @symbol`.
- /O2: a function of 60 blocks with all callee-saved registers rotated: `./xl trace` shows the priorities. A returned variable that lives through the whole function loses its register: give the inner block its own pointer (`fresh = ..; page = fresh;`). A name for the loaded value (`alignment = p->size; mask = alignment - 1;`) lowers the priority of `mask` (32b4c0: 114 rows to 0).
- Order of two commutative operands (`[edx+eax+5]`, `movzx [a]; imul [b]`), wrong in the whole function and deaf to every respelling = the NUMBER of distinct variables and members in it. One more local flips it: an entry point
  that takes `void *handle` / `const void *in` and copies it to a typed local (339e42, 339a62), a loop with an index of its own (337f67), a member read through a local (33ac36). Test: add or delete any one store and see if the pair turns.
- A member is loaded again though nothing was stored, or its address is not shared, or an out variable gets the slot of the other dead parameter = the source has a local pointer to a member: `word *count = &x->count;` (33975f), `dword *used = &x->bits_used;` (33b6a4, 33b7a7).
- Zeros stored in descending or mixed order, sharing one register = a chained assignment, `a = b = c = d = 0;` stores d first (337f67).
- `fld qword [0.0185]; fmul; fadd dword [0.2f]` = the product is cast, `(float)(x * 0.0185) + 0.2f`; without the cast both constants are doubles (337f67, 33ac36).
- `array[i].member` written out twice instead of a pointer `p = &array[i]` can turn the registers of a whole function (3391ea); the other way round, an element used in several blocks wants `int *p = &a[i];` (3393a2).
- The failure block stands at the very end = `fail:` label at the end AND the last test written `if (ok) { .. } else goto fail;` (33a289, 33b3e8). A block in the middle that ours has at the end = one `if (..) return X;` for each test instead of `||` (3393a2).
- `*stop = 1;` merged from several exits, registers different from ours = every exit has its own `{ *stop = 1; return x; }` (33b6a4).
- `min` as `cmp a,b; jae; mov b,a` in one register, stored once = a temporary for the inner minimum: `t = MIN(a, b); r = MIN(c, t);` (339e42).
- Slots of dead parameters go to the outermost variables that are declared first; variables of two disjoint blocks share one slot, so a 2-byte local over the upper half of an `int` = two blocks (33bb13).
- /O2: a loop of 12 float copies that is unrolled completely = `*out++ = *from++`, or `out[i + 1] = *from++`; `out[i + 1] = b[i]` is unrolled by six only (337950).
- /O2: `cmp [flag],0` between `fld` and the store of the same statement = the statement stands in both branches of the `if` (33c6e0).
- /O2: `mov eax, K` (not `mov ax, K`) and a last `mov ax, si` in a function that returns a word = one exit, `return result;` behind if/else; separate `return K;` give `mov ax, K` (33bf10).
- /O2: `[ebp]`, `[ebp+4]` for members at +28, +2c = a pointer to the inner structure (33c050, 33c750).
- /O2: `movzx eax, al` after another load, where ours converts first = the byte result goes to an `int` local (337950); `xor r,r; mov rx,[m]` where retail has `movzx` = the parameter is an `int`, not a `word` (337670).
- `call _memcpy` in a file whose other copies are inline (`rep movsd`) = `memmove`; both names stand at one address (`// @symbol _memmove 0x320890`) (3aa39b, 3ab2b5).
- Two dwords copied `mov edx,[r+i*8+K]; mov [m],edx; mov ecx,[r+i*8+K+4]; mov [m+4],ecx` where ours first makes `lea r,[r+i*8]` = one `qword` member assigned, not two halves (3aa93a, 3ab112).
- Errors that jump back to the first copy of an equal block, whose `jg` part stands elsewhere: give the exits two labels at the same place, `goto close;` for some and `goto done;` for the others, `done: close: if (file != ..)` (3ac130: 27 rows).
- An error block that stands in the middle and is entered from before and behind it: the copy that shall stay sets `result = K;` without a `goto` and falls through an else-if chain into `if (FAILED(result)) goto done;`; all other copies end in `goto done` (3ac879).
- `s_part *p = &task->part;` emits nothing, but WHERE it stands (before or behind a call or the first store) decides the order of later loads and sums: move it one statement up or down (3ad1b1: 8 rows, 3ad01c: 9 rows). Stores through such a
  pointer also stop the reuse of other members' values, as retail's reloads show (3ad1b1).
- A member callback that gets `each`, a part of two enclosing structures: compute both outer pointers from the parameter (`(s_task *)((byte *)each - 0x1424)`, `(s_find *)((byte *)each - 0x378)`); with one derived from the other, loads are shared (3ab9f4).
- `lea eax,[ecx+9]; mov dl,[eax]` where ours has `mov dl,[ecx+9]` = the source names the member several times (`entry->count` in the test, the size check and the loop) instead of a local (3ad7c0).
- `*reply = (byte *)*body + size;` read back through the out-parameter just stored gives `lea eax,[esi+K]; mov [ecx],eax; add eax,ebx`; a local gives `add esi,K` (3adbb2).
- A task state machine whose saved registers come out too late: in the working case leave with `break;` when nothing happened, but end the case itself with `return result;` (3ad8da, 3ad95a); or the other way round, `return 0;` and `break;` (3ad7c0).
- An out-variable that shares its stack slot with a spilled pointer: one variable for all calls, declared outside the loops; one per loop (or an inlined helper's local) lands in a slot of its own (3aaa12: 28 rows).
- A union of two halves and a qword (`s_large`) for file positions: retail reads the halves (`mov eax,[m+4]; mov [o+c],eax`) for an overlapped structure and adds 64 bits elsewhere; `>> 32` gives a call of `__aullshr` (3ab708, 3ab7ff).
- A retry loop whose exit stands in the middle and whose end jumps back to the very top = `do { again = 0; ...; if (..) again = 1; else ..; } while (again);`; with `goto again` or `for (;;)` ours copies the start of the loop in front of it and gives `this` a register (3bfa36: 94 rows).
- Two `case`s that call the same address and are not merged = two functions with equal bodies, folded by the linker: define both, each with the address as suffix (3c0d98, 3bf751).
- A 64-bit argument of zero as `xor eax,eax; push eax; push eax` (one register), or a spare 4-byte slot beside its low half = a union in a local with both halves stored apart, `position.low = x; position.high = 0;`; `position.value = low;` gives two registers (3bf6d2, 3c0864).
- A size computed once in retail and changed by a constant later (`lea edi,[sum]; lea esi,[edi+6]; .. lea edi,[edi+esi+5]`) = the whole expression (or a `__forceinline` function for it) written at both uses, not a named size (3beed3, 3bf00a).
- A member copied to a stack slot at the top (`mov eax,[ecx+K]; mov [ebp-4],eax`) and all other registers different = the member is named at every use; the compiler makes the copy itself, a local of our own changes the whole function (3bf00a: 29 rows).
- The registers of the constants 0 and 1 swapped in a whole function: one more `state = 1;` in the source, e.g. `if (a) { if (b) .. else state = 1; } else state = 1;` in place of `if (a && b) .. else state = 1;` (3c0af3).
- `mov ecx,[m]; cmp edi,ecx` at the head and foot of a loop, with ecx used again in the body, where ours has `cmp edi,[m]` and loads inside = the loop is turned by hand: `if (i < p->last) do { ... } while (i < p->last);` (332368: 61 rows to 16).
- Locals set to 0 at the top of a function: their place among the loads of the other locals decides which zero register each gets and with that the registers of the whole function; try the permutations by script (332368: 117 rows to 61).
- The slot of a limit that several loops use: one variable for all of them has one slot, separate variables get slots of their own (332368).
- A callee that never reads ecx, called where ecx still holds `this` from the function's start, looks like a free function in the listing but may be a member: declare it as one. The extra use of `this` in that block changed the
  priorities of the whole function (`limit = function_3cf9a6() - 0x100` in 3adf1f: 29 rows to 0, found with `./xl trace -v`).
- `cmp [p],0; je L; mov r,..; jmp M; L: mov r,[p]` = the variable gets no value in the other branch (`dword x; if (p) x = ..;`), its home is the slot of the tested parameter; with `else x = 0` ours has `xor` (3bb89b).
- `xor eax,eax; mov al,[m]; push eax` (or `mov ax,[m]`) where ours has `movzx` = the parameter itself is declared `byte` / `word`, in a prototype or in an inline helper that takes the value (3bc8a6).
- `static __stdcall` functions whose callers are all in the file get arguments in eax/ecx/edx/edi at /O1 too (the rest is popped by the callee); the caller, or a small stand-in for it, must be in the file (3bbd6c, 3bbe52, 3bceaa).
- `return result;` in the middle of a function changes which value lives in esi for the whole function; `goto done; .. done: return result;` gave a parameter its register back (3ba40f: 13 rows).
- `[ecx+esi+4]` where ours has `[esi+ecx+4]`, nothing else wrong: the order of base and index hangs on the variables declared in the whole function; give an EARLIER loop its own counters, or a moving row pointer (3bb567).
- A block that a loop reaches by a forward jump behind the loop's own end, and that jumps back = `if (..) goto found; .. continue; found: ..` inside the outer loop (3bbacf).
- `inc [m]; cmp [m],8; jb; mov [m],0` where ours keeps the index in a register = the wrap is an inline helper with a pointer parameter (3bb9e2).
- One instruction of a store block sits a place earlier or later (`mov eax,[p]; push 8; mov [m],eax; pop eax`, ours `mov [m],eax; push 8; pop eax`), whatever the order in the source: a function without arguments called at the end of the block is declared `__fastcall` (40cc94, 40ce4d).
- `and ecx, 0xffffff7f` after `xor ecx,ecx; mov cl,[m]` = `x & ~0x80` passed to a `byte` parameter; with a `dword` parameter it is `movzx` (40c47f).
- `mov ecx, obj` before the call of a function that does not read ecx = a non-static member function, called through that object (40c7e0, 40dd56).
- A flag instead of returns (`adjust = 1; ... if (adjust) {..}`) keeps the FIRST of two equal blocks, with jumps back to it; `goto` and two returns keep the later one (40f136).
- `xor eax,eax; test; setne al` in a function that returns a byte = `return x != 0 ? 1 : 0;`; `xor eax,eax; jmp; ...; xor eax,eax; inc eax` = `long result; ..; return (byte)result;` (40f497, 40fee2).
- A local expression computed before a call although it is used once, after it = it is used twice (the common subexpression of the two uses is what lives in the stack slot) (41136f).
- `movzx` of a value that was just read, a second time from memory, in one straight piece of code = the array is `volatile` and the first value a local copy (410c10).
- A local at the slot of a parameter in ours, at its own slot in retail: it is assigned earlier in the source, while the parameter is still needed (40abf2).
- `lea r,[i*16+p]; [r+0x10]` with `inc i; shl i,4` in ours = the compiler folds an offset equal to the element size into the index; a local pointer to the array, used twice, stops that (40ed27).
- `mov r, [m]` as a word, not as a dword, when a word is compared and widened afterwards: write the member out at each use, no local copy (40e805).
- Dynamic initialisers of global objects are `_$E1`, `_$E3`, ... in the object file; map them with `// @symbol _$E1 0x41130f`.
- `lea r,[a+b+1]` with a and b swapped: the first register is the variable that the sum goes back into: `next = next + delay + 1;`, not `next = last + delay + 1;` with a new variable (3d2100, 3d1cef).
- The same masked value tested twice in a row (`jbe L; ..; L: cmp [stamp],0; jbe`) where ours jumps past the second test = the first condition writes the expression, `(own & 0xffffff00) > 0`, the second the variable (3d19ad).
- Loads and their stores stay together in retail (`mov eax,[a]; mov [b],eax; push 0x18`) where ours moves the next instruction between them = the parts of a buffer have pointers of different structure types:
  `ethernet->type = ..; ppp->version = ..` with `ppp = (s_ppp *)(ethernet + 1)`, `number = &request->number_header`; the pointer must be a variable (a cast in the expression changes nothing) and costs no register (3d1db3, 3d25bb, 3d37e6, 3d480f).
- A frame too large by the size of a local whose address is passed: retail's local shares its slot with a spilled register = declare it in an inner block that starts where it is used (3d23ec, 3d25bb).
- `push ecx; mov eax,esp; mov [eax],x` for a one-dword structure by value = the plain dword is passed and the constructor converts; an explicit `s_address(x)` gives a plain push (3d27a0, 3d1db3).
- `xor edx,edx; mov dl,[p]; shr dl,2; and edx,1; je` = `if (p->bit)` with a 1-bit field of a word; `test dx,dx` later = a word variable that holds it (3d298f, 3d3286).
- `lea edx,[a]; cmp [edx],0; je L; test [flag],1; jne M; L: lea edx,[b]; M: mov cx,[edx]` = `*(a != 0 && flag ? &a : &b)`; written with an `if` the registers of the function differ (3d3286).
- `mov cx,[m]; ...; movzx ecx,cx` where ours has `movzx ecx,[m]` = a named `word` with a store to memory between its load and its use (3d40d3).
- `mov ebx,[m]; and bl,7; cmp bl,4` = `(flags & 7) >= 4` on the dword; a `byte` variable loads the byte only (3d3ff7).
- `return` value known from a comparison: `if (p->size != 0x18) return; if (offset + p->size != size)` compiles to `add ecx,0x18` with its own copy of the offset; `offset + 0x18` shares it with later uses (3d430a).
- Search loop for a free or the oldest entry: the loop variable of the second loop is the one of the first, the best entry a new variable (3d40d3).
- `fild a; ..; fild b; fdivp` where ours has `fidiv` = both integers are cast by hand, `(float)a * x / (float)b` (38bdfe); `fstp [w]; fild n; fmul [w]` where ours has `fst [w]; fimul` = `(float)((double)n * w)` (38c180).
- The operand order of a product of two floats loaded through local pointers follows the order in which the POINTERS are declared, not the order in the expression (38d3c3: 170 rows).
- A float expression whose first instructions stand one or two rows earlier than ours between the integer code = one more float/double conversion in it; `wide = value; value = (float)wide;` with a `double wide` costs no instruction but moves it (38d3c3: 230 rows).
- `fistp [m]; mov eax,[m]` with an 8-byte slot, the value then always in eax = a forced inline helper with `__int64 result` whose assembly ends in `mov eax, dword ptr result` and that has no `return` (38caf0, 38d3c3).
- `mov ecx,edx; shl bl,cl; mov cl,dl; shr eax,cl` = `(byte)(x << n) >> n`; `x <<= n; x >> n` gives one `mov cl,dl` (38cffa). `xor ecx,ecx; mov cl,[a]; sub cl,dl; shr r,cl` = `r >> (byte)((byte)a - (byte)b)` (38d059).
- A short function that is called although its callers keep values in ecx/edx over the call: a static function of a header, every source file has its own copy; define it there again (3901a2 in 38b555).
- The order of a group of plain stores (`x->a = n; x->b = n * 2; ...`) in the source moves only a few of them, but it decides which constant or value gets the callee-saved register for the rest of the function (38caf0: 60 rows).
- The operands of a sum, `sub eax,[a]; add eax,esi` or `sub esi,[a]; add esi,eax`, follow the order in which the variables get their FIRST value in the function, not the expression: `char *text = out;` at the top instead of at its first use, or a new variable for the last length (3c1515).
- `mov eax,[p+10]; lea ecx,[..]; push ecx; push K; push eax; call f` where ours has `push [p+10]` = f is called through a `__forceinline` wrapper with the same parameters (3c235c, 3c2429, 3c248a).
- A flag test `mov eax,[flags]; mov [ebp-4],eax; and [ebp-4],K; jne`, tested again later from the slot = the expression `!(flags & K)` written twice, not a named variable (3c133c, 3c1515). `this->state` compared again and again, with a copy only for the last test, gives other registers than the copy used everywhere (3c1dd5).
- A section that is closed after a failure begins with `mov ecx,[p+8]` before `dec [p+14]`, after success behind it = the failure path reads the member through a pointer to it (`byte **next = &p->next; end = *next; p->depth--; ...`) (3c2e3f, 3c3558).
- `jb L1; xor edx,edx; jmp L2; L1: _alloca; L2: test edx,edx` not threaded = the choice between 0 and `_alloca` is made in a `dword`, then cast to the pointer: `dword b = limit >= size ? 0 : (dword)_alloca(size); p = (byte *)b;` (3c3558).
- `lea edx,[esi+0x34]; ...; push edx` where ours adds to the dying register (`add esi,0x34; push esi`), with the stores before the call shifted too = the address was computed before the pushes: bind it to a constant reference,
  `void *const &answer = body->reply;` (from an array or a pointer sum). Named locals, inline helpers and pointers to locals are all folded back into the argument (3aaa12, 3aae77, 3ab2b5). `const dword &total = a + b;` does the same for sums
  that ours merges with a later constant (3ab2b5).
- A local that retail stores to its slot and ours recomputes at the use (`mov [ebp-18],eax; add eax,0x1000` against `lea eax,[esi+0x117c]`): `byte *volatile body; next = task->body; body = next; file = next + 0x1000;` (3acd01).
- `add [m],1` / `sub [m],1` instead of `inc` / `dec`, or `mov ax,[m]; or ax,K; mov [m],ax` beside `and [m],K`, or a load whose value nobody uses = the member is `volatile` (37e6d4, 37f51f, 382303).
- `or word [ecx],dx; ret` = `void __fastcall set(word *flags, word bits) { *flags |= bits; }` on a plain pointer (3808be). A caller keeps ecx over such a call only if the callee is a plain function
  defined in front of it in the same file; `inline` / `__declspec(noinline)` copies from a header do not count (3811fa).
- A loop with its test at the top (`je` out, `jmp` back at the end, no constant kept in a register), where ours enters by a jump to the test = the condition is a `__forceinline bool take(list, T **out)`
  with `return false;` and `return true;` (37e898).
- A start-up function `mov [p],offset x; ret` (11 bytes) = `dword &p = x;` behind a file-scope object whose constructor comes to nothing, `static s_setup setup;` with `s_setup() { if (inline_zero()) f(); }`;
  without that object the reference is initialised data (37daca, 3808a8). Such functions stand behind the last function of their retail source: they show where a source ends.
- A parameter that is only read is loaded at its first use; `mov ebx,[ebp+8]` in the prologue, before calls that do not use it = the function assigns the parameter: `data = (void *)((dword)data & ~0xfff);` (3806be).
- A local's value loaded in front of `mov [register],1` and stored behind it = the local's address went to functions whose bodies the compiler saw (nothing keeps it), so put these in front in the same file
  (381ce4, 381c23, 3820b7); not moved = the callee stands in another file (3826e4).
- Sums and products of vector components that load in the wrong order: give a pointer parameter a second name, `const s_vector *v = b;`, and use it in some of the terms; generate the mixes, there are few (37db87, 37def9).
- `fmul 45.0; fmul 4.0` that ours folds into one constant = a cast between them: `(float)(x * 45.0f) * 4.0f` (37dbc4).
- A loop over records that starts at `&entries[0]` where ours starts at one of the fields: `layout->entries[i].x` written out at each use instead of a pointer to the entry (37e229).
  `(K - x) << 2` with K = address / 4 and its sign = arithmetic on a `dword *` member, not on a dword (37e229).
- `mov ebx,[parameter]` in front of an inline `memset` and `this` spilled to the stack = a pointer into the parameter's record is made before the `memset` (37e496).
- `xor ecx,[m]; and ecx,K; xor [m],ecx` = a bit field; a field of one bit set by `or` and `and` in two arms = `if (a) x.bit = 1; else x.bit = 0;` (37feb7, 38094b). Two halves put together where the first store
  survives in one arm only = `m = a & 0xffff; m |= b << 16;` (381710).
- 0 and 1 stored in two arms where ours makes `setne` = each arm has one more store (380e6d: `*after = 0;` written in all three).
- Registers wrong in a whole function (380ee1: 64 rows, 37f618: 53): temporaries of two similar statements as ONE pair of variables of the function (`link = ..; value = *link & M | n; *link = value;`), masks as own
  statements (`x = *p; x &= 0xffff;`), and a last value that goes into another variable than the one it is made from. Such variants move the priorities; a count of wrong rows that does not fall may still be a step.
- `while (count) { ..; count--; }` gives `test; je`, `for (i = 0; i < count; i++)` gives `jbe` with the same loop (380419).
- One pair of operands `[eax + ebx]` that stays swapped whatever its own statement looks like: the order also follows the number of temporaries made BEFORE it; one more nested inline helper or one more named value in an earlier loop flips it (332368).
- The loop end (`i++; test`) and the epilogue stand in the MIDDLE of a loop body, one arm of the chain behind the `ret` = the arm that is written twice (and merged) stood last in the source:
  `if (p == 0) {A; X} else if (p->valid) {B} else {X}`. Written as `else if (!p->valid) {X} else {B}`, B falls into the loop end and stays in front of it (3ae9ae: 29 rows).
- `cmp r,zero` with a fresh `xor zero,zero` in front of the last test, `test r,r` in retail = all exits go to ONE label in front of `if (result != 0) {...}`; a second label inside the block gives the `cmp` (3b0ca0).
- Two temporaries in swapped registers late in a function: `if (p == 0) return K; { ... }` instead of `if (p != 0) { ... } return K;` (3af833), and `{ result = E; goto done; }` written out at every
  exit instead of `goto no_memory` (3aebbb). Retail has both forms side by side (3aefe2 needs the `goto no_memory`): try both before touching registers.
- `je L; mov K; ...` with an error in the middle of a `switch`, other failures jumping back to it = the failure written once with `||` (`if (a || !f() || b != c) { result = K; goto done; }`) and again in `default:` (3b17f6).
- `cmp n,i; jbe; ...; sub n,i` before a loop that moves elements up, everything with moving pointers = `for (j = n; j > i; j--) { k = j - i; a[i + k] = a[i + k - 1]; }`; plain `a[j] = a[j - 1]` keeps an index (3b094c).
- `lea r,[p+K]; mov [r],v` where the same address is passed to a call later, stores before it in source order = `dword *used = &p->used; p->used = v; f(.., used, ..)`: pointer made first, store by name (3b14d3).
- A push of a member moved behind stores of other members = the last store goes through a pointer to the member, `qword *to = &body->owner; *to = id;` (3af467).
- `x == K ? A : B` and `x != K ? B : A` differ: `sete; dec; and; add` belongs to the constant that is NOT chosen by the `sete` (3b1c78).
- A 2-bit flag read by `mov al,[m]` instead of `mov eax,[m]` = the bit field has type `byte` (3b177c).
- `fld a; fmul b; fld c; fmul d; faddp` in an order that no order of the sum in the source gives = parentheses around the product that comes first: `(s * a) + c * b`; without them float sums are sorted by the compiler (33dc2e, 33ffbb). `(1.0f / a) * b` keeps the division that `1.0f / a * b` folds into `b / a` (33f70f).
- Two divisions by one float variable become one `fld1; fdiv` and two `fmul`; retail with `fdiv [m]` twice = the divisor is an int (`x / n`, `y / n`), or each quotient is cast: `(float)((float)a / total)` (33e311, 3409e7).
- An x87 value that is copied instead of used up (`fld st(0); fmul st(1); fstp st(1)`, `fdiv st(1); fstp st(1)`) = the result is cast, `(float)(x * x)` (33e163, 33f1f3), or the expression stands in the source twice and has no variable: `1.0f / count` written at both places (33f5bb), `(left >> 3)` as `mov [t],r; sar [t],3; fild [t]` (33fe5c).
- `push N; pop ecx; ..; dec ecx; jne` with moving pointers where ours counts up and compares = the loop index is `short` (340de2, 34193a).
- /O2: a loop of two turns over a two-element array is unrolled. `movzx a; movzx c; movzx b; add; lea` = `for (i = 0; i < 2; i++) sum += v[i];`, which no order of a written sum gives (33cad0, 33cb70); the same for copying and clearing two fields (33cfb0).
- A search loop that jumps past the block behind it without comparing the index again = a flag, `all = 1; for (..) if (..) { all = 0; break; } if (all) ..` (33f910, 33ffbb).
- The body of a test placed between `je body` of one condition and the inverted jump of the next = not `if (a || b) X else if (c) Y` but X written twice: `if (a) X else if (b) X else if (c) Y` (33ffbb).
- Ours keeps a float constant on the x87 stack and spills variables, retail loads the constant each time and keeps the variables = the code behind an if/else chain is written in every branch (33e9a1: the names of the variables count four times).
- A bool as `cmp; sete` whose operands are computed in the other order = `if (a == b) ok = 1; else ok = 0;` instead of `ok = a == b;` (33d5a1).
- A counter that retail reads from its slot at every use although registers are free, `or [m],-1` at the start = it is used through `volatile int *slot = &counter;` in the loop only (33f2e8).
- `mov eax,[p]; ..; mov [p],eax` that stores a parameter to its own slot = `int current = p;`, a variable of its own for the rest of the function; the order of the start values is the order of the declarations (33fab3).
- C with `__asm` blocks: variables named in a block live in memory, x87 constants are loaded again behind it; a loop without a test in front (`fldz; mov ecx,[n]; fld; fmul; add; add; faddp; dec; jne`) is such a block (33e42e).
- A value of `a[n]` that retail loads before the index of the store, `mov edx,[ebp+eax*4-5c]; mov ecx,[esi+c]; mov [esi+ecx*4+10],edx`, ours after it: `const long *const &number = &added.numbers[n]; list[count] = *number;` (3ab2b5).
- Two loops in different blocks whose `word` counters share a slot in retail = one counter declared at the top of the function (3ab2b5: 10 rows).
- `push K; pop eax; ...; push <zero register>; push eax` for a constant used once = the low half of a 64-bit argument that a `__forceinline` helper builds from two halves, `large(0x1a, 0)`; `(qword)0x1a` pushes the constant itself. The caller's file had this parameter as a `dword` and a zero:
  look at the callee's own source for its real parameter types before anything else (3adde5).
- `lea ecx,[this+K]` in a loop test and `[this+j+K]` later, where ours keeps this+K in a register for both: read one of the two through a pointer variable to a structure that starts elsewhere (3d3c01).
- `add eax,-4; test al,7; ..; push eax` where ours has `sub eax,4` or `lea ecx,[eax-4]` = the check is an inline function called with `size - 4`, and `size - 4` is written again below (3d480f).
- `mov eax,[p]; add eax,0x60; push eax; push [p]` where ours loads p once = one of the two reads goes through a `volatile` view of the pointer (3d480f; the natural spelling is not known).
- `mov dl,[eax]; and dl,0xe0` with the pointer in eax where ours swaps them = the masked value is written out in the first condition although it has a name, too (3d430a).
- Stores into locals stand before loads of a structure's members (`mov [ebp-4],0; mov eax,[p+14]; mov ecx,[p+8]`), ours moves the loads up (loads have priority) = the members are read through an inline function with the offset (or index) as a parameter, `*(dword *)((byte *)p + offset)`: such loads pass no store (3c32e0, 3c33c9).
- A callee-saved register pushed in front of the first test although only the guarded part uses it = an early `return result;` inside that part, `if (!p) return result; free(p);` instead of `if (p) free(p);` (37ed47).
- `inc eax; pop ebx; mov [counter],eax` where ours stores before the `pop` = the counter is a `static` of the file: a store through a pointer cannot touch it, which changes the scheduler's priorities (37e835).
- The reverse of "a callee in the same file": 28 rows of swapped registers and frame slots vanished when a small member function that the loop calls (37f43e) moved to another file (37f618). For every stubborn
  function measure both: alone in a file, and with each callee's body present.
- /O2 without `/QIf`: the stack is aligned (`and esp,-8`) by weight: a constant `rep stos`/`rep movs` on a local above 64 bytes counts size of that local / 8, each `double` in memory 1, times 10 per loop level; above 15 it is
  aligned, in functions that read parameters from memory from 250 on, or from 15 on if few values compete for registers. `/QIf` turns all of it off (c2.dll 0x80353), so a file that never aligns in retail needs the switch.
- /O2: `fstp qword [t]; fld qword [t]; call __CIasin` (and an aligned stack) = `asin(*in++)`; `asin(in[i])` passes the value on the FPU stack directly (34a2e0).
- /O2: `push ebp; mov ebp,esp; and esp,-8` in ours, a plain `sub esp,N` in retail = the retail file was compiled with `/QIf` (an undocumented switch cl.exe passes on; all of Nelly: 34a740, 3581f0, 33c400).
- /O2: `add eax,-2; js; lea edx,[eax+2]; shr edx,1` in front of a loop where ours has `sub eax,2` = the parameter is copied first, `long left = count; while ((left -= 2) >= 0)` (3f33c0, eight functions like it).
- /O2: a spilled counter whose home is the slot of the OTHER parameter = both parameters are copied, in this order: `at = x; left = count;`; one copy, or the other order, takes the counter's own slot (3ed580, 3ed790).
- /O2: `xor ecx,ecx; mov ch,[v]; mov cl,[y]` where ours has `movzx ecx,[y]; mov ch,[v]` = the operands of the `|` the other way round, `y | v << 8` (3f3be0); `a[*p++] | b[*q++]` likewise loads the LAST operand first (3f0820).
- /O2: `mov [b],0; mov [b+4],0; mov ecx,0xe; rep stosd` for a buffer of 64 bytes = an initialiser with 8-byte elements, `__int64 block[8] = { 0 };` (3ecc50).
- /O2: one argument in a register, the others on the stack, and `add esp` in the caller = a call of a `static` function of the same source file, even when caller and callee stand in different sections of the executable (`#pragma code_seg`; 3edb70 calls 3e9c70).
- ml.exe fills `align 16` with `lea esp,[esp+0]` (twice for 14 bytes), VC's inline assembler with a jump from ten bytes on: such a gap before a loop of hand-written code tells `.asm` source (3f02e0). `include x.inc` works in `.asm` files, looked for beside the source.
- `.asm` files: ml.exe takes `[a + b]` as index a, base b (`[edx + eax]` for a listed `[eax + edx]`); `[a + b*4]` as written. It uses the short form of a jump where it can: `near ptr` for a listed long one (35f6d0), and `jmp short` where
  its first estimate was too long (35c7b3).
- ml's filler for `align`, by length: 1 `90`, 2 `mov edi,edi`, 3 `8d4900`, 4 `8d642400`, 5 `add eax,0`, 6 `8d9b..`, 7 `8da424..`, 8-15 = 7 and the rest (35bb50). A `nop` before or behind that is a `nop` in the source; zeros between functions
  are `org $ + n` (366228); 0xcc is the linker's: another object file, i.e. another segment (`_TEXT$2`) if it stays in one source (36bfa0). A function row that starts with `05 00000000` starts 5 bytes later (config/bounds.csv).
- Output of Intel's C compiler: `push ebx; mov ebx,esp; and esp,-16`, arguments at `[ebx+8]`, arguments of calls stored at `[esp]`, `[esp+4]`, filler `8d742600`, `8db42600000000`, `8dbc2700000000` (35cdc4..35eb41): no VC source gives it.
- A C function that is one `__asm` block and gives a float back: `fld [local]` where all slots are in the order of the declarations = `fld result` is the last line of the block and there is no `return`; `return result;` moves `result` behind the other locals (366890).
- `fld [t1 + i*4]; mov eax,ecx; sar eax,3; fmul [t2 + eax*4]` (the simple operand first, ours loads t2 first) = a forced inline helper with a `double` parameter and the index as an argument: `times(t1[i], i >> 3)`, `(float)value * t2[power]` (38c0d5). Such helpers are also where the extra float/double conversions of the note above come from.
- `edx` and `ecx` shuffled around two shifts (`mov ecx,[high]; mov [tmp],ecx; mov ecx,edi; mov edi,[tmp]; shl edi,cl`) = the result is built up in a parameter: `high <<= n; high |= (x >> (left - n)) & mask[n]; left -= n; *value = high;` (38d23f).
- Two callee-saved registers swapped around a loop whose first instruction before it is `shr ebx,1`: the value is no variable, the expression stands in the loop (`n = size / 2 / channels`) and is moved out by the compiler (38ca58); the same with `n >> 1` written out at every use instead of `n >>= 1` (38c773: `mov ax,[m]` instead of `xor eax,eax; mov ax,[m]`).
- A `const` global that retail loads (or whose address it pushes) again and again although nothing was stored, where ours shares it = several constants with equal contents that the linker folded to one address: give each use its own symbol
  with the same suffix, `data_a_42d4d8`, `data_b_42d4d8` (code books of the same shape: 350490 164 rows to 14, 35159d, 3518d8).
- A block that the first of several branches falls into, the later branches jump BACK to, and whose own `else` part stands at the very end behind the odd branch = a flag tested behind the chain, with the odd branch's work inside the chain:
  `if (a) row = 1; else if (b) row = 0; else { row = -1; <other work> } if (row != -1) { .. }`. With the work in an `else` of the second test, or with `goto`, ours puts the block behind all branches (352043: 100 rows to 0).
- `fld a; fsub b; fld st(0); fmulp st(1)` (squared at once) and later `faddp st(2)` = one difference variable, `d = a[0] - b[0]; sum = d * d; d = a[1] - b[1]; sum += d * d;` (/O2: 352400, 352640, 3527e0).
- /O2: the hit of a search loop stands behind the `ret` and jumps back into the function = the search is an `__inline` helper, `for (..) if (list[i] == x) return other; return usual;` (352570, 3527e0).
- Two similar values in a loop body computed into ONE variable (`w = ..; a[j] = ..w..; w = ..; b[j] = ..w..;`) keep `[ebp + index - K]` addressing; two variables make the compiler turn everything into moving pointers (350490: 150 rows).
- 1.0f kept on the x87 stack through a function while the other values go through memory (`mov eax,[p]; mov [t],eax; fld [t]`) = the results are cast, `e[1] = (float)((1.0f - k * k) * e[0]);` (3512db).
- A loop over `i` whose end test ours skips by a direct jump (`if (at >= n) { for (at = 0; ..) } if (at < n ..)`) = the inner loop has its own index and the result is copied, `for (i = 0; ..; i++); at = i;` (351b77).
- `inc [n]; mov eax,[n]` at the head of a counted loop with `dec [left]` at its foot = `for (n = 0; n < count;) { n++; .. }` (351d1b).
- Registers swapped through the whole second half of a function (`high` in edi, ours in edx) though the last block is right in itself: that block has one exit, `if (n >= 4) { ...; result = 0; } else result = f(...); return result;`, instead of a `return` in each arm (38d2e5: 32 rows; no other respelling of the block helped).
- A loop that starts with `jmp` to its test, where ours copies the test in front of the loop = the condition goes through an inline function, `while (!a->last() && !b->last())`, `while ((p = first(&list)) != 0)`, or assigns a variable that is used later, `while ((n = *p) != 0)` (3d6c7a, 3d61d3, 3d6c63).
- A value that lives in esi/edi in retail and in memory in ours (with `this` or a parameter in the register instead) = it is the result of a `__forceinline` helper, `flags = set_type(packet, 4);`: that weighs more than the same lines written out (3d52d8: a third of the wrong rows at once).
- `mov ebx,[size]` again in each arm of an if/else, then `add ebx,-0xc` / `lea ebx,[eax+ebx-0xc]` = the variable is set before the branch, `length = size; if (..) length -= 12; else ..`, not in the arms (3d52d8).
- `and r,~3; or r,4` = `(x & ~7) | 4`: bits that the `or` sets are taken out of the mask; `and r,0xffffff04` before `or r,4` likewise (3d52d8, 3d5991, 3d7bd6).
- `cmp [m],0; mov ecx,K1; jne L; mov ecx,K2; L: <same arithmetic with ecx>` = the whole expression written out in both arms with different literals; the compiler merges the tails and puts the literal into a register. `size = x ? K1 : K2` gives `neg; sbb; and; add` (3d85b8).
- `mov esi,K; jmp <into the epilogue>` behind the `ret` = the exit (`unlock; return error;`) is written a second time in an `else` after the first one (3d4e14).
- An address like `labels + 255` that retail computes again at each use, but with another order of the instructions around it = a pointer variable set at the top of the function (`last = labels + 255;`) (3d6b8c).
- Hardware registers: with a local `volatile dword *chip = (..)0xfef00000;` `chip[0]` goes through a register and `chip[K]` becomes an absolute address; a macro with the full address does not give the register (3d5ebe, 3d66be).
- `sete al` behind an extra `xor eax,eax` for a `BOOLEAN` argument of a kernel import = retail declared it as an int; call it through a cast (3d5f55).
- A copy into a member, `*current = copy;` through a pointer set earlier in the block instead of `member = copy;`, changed the code of the OTHER branch of the function (3d63fb). Quick way to find such a statement: leave out one statement after the other and look at the row in question.
- The last 1-4 wrong rows are often the order of independent statements: shuffle neighbouring lines at random (3d5b66, 3d6d6b, 3d607a, 3d7f2e fell that way, each in under 400 tries).
- The number of declarations in a header can swap two loads in a large function (3d5b66 before its final form): check a finished file again when its header has grown.
- Of two values one of which has to go to the stack, the compiler keeps the one the SOURCE names more often. A value spilled in ours and in a register in retail: write the expression with it out at every use (`tree[beside].own + tree[beside].below` twice) instead of a named result or pointer; the other way round, name the result (40ef03: 32 rows fixed at once).
- `mov bl,[m]; mov [ebp-c],bl` at the top, the stack copy only pushed later while the register goes on changing = two variables read from the same member, `byte index = p->x; byte place = p->x;`; a copy `place = index` is merged into one (40ef03).
- `mov al,[i]; movzx edx,[i]; xor al,1; movzx eax,al` where ours has `movzx eax,[i]; mov edx,eax; xor eax,1` = the byte is read apart for the xor, `*(volatile byte *)&i ^ 1` (40ed27).
- `mov [p+4], v` between the compare and the jump of an `if` whose two arms both begin with that store = written once in front of the inner `if` (40ff8c: 43 rows).
- Bit-field assignments in a row are merged into one mask; retail stores in between = another statement stands there (`toggle ^= 1;`) (40ff8c).
- `lea r,[esi+K]; mov x,[r]` three times in ours, `[esi+K]` written out in retail: a store between them goes through the structure (`unit->transfer.length`) instead of the local pointer (`transfer->length`) (40bc9e).
- A stubborn function falls to a generator rather than to a list of variants: a Python function that writes the whole body from about 40 independent choices (which variable is shared between loops, pointer or index, order of statements) and a hill climber over the choices, 40 bodies per compile; 1000-4000 bodies were enough for 40ed27, 40ef03, 40bc9e, where single changes to the best body gave nothing (build/lane_a2/evolve.py, g_ed27.py).
- `cmp a,b; pop esi; mov [p],x; jge` where ours has the store in front of the `pop` = the store stands in both arms, `if (a < b) { p[0] = x; p[1] = -x; } else { p[0] = x; p[1] = x; }`: equal beginnings are taken out of the arms (3522c4).
- A pair `[eax + esi]` / `[esi + eax]` of compiler-made temporaries (moving pointer and distance to another array) that no respelling of its own statement turns: the operands are sorted by the temporaries' numbers modulo 1024, one number for each distinct expression of the
  function. Raise the count anywhere in the function: a conversion that costs no instruction, `t[i] * scale + (double)bias` (about 70 more numbers), or an index of its own for another loop (3518d8). The same count decides whether `i * 4` is shared between two statements of a loop: 350490 went from 14 rows to 0 by giving four of its 28 loops other index variables; try the assignments
  at random by script (about 1 in 100 fits), whatever loop the wrong rows are in.
- An expression like `code & (tracks - 1)` written out each time instead of a named mask lowers the priority of the shared value: it loses a callee-saved register to a pointer parameter (3522c4).
- Two dead parameter slots taken by other out-variables than in retail, or an address-taken pair that shares its place with a dead structure = the callee behind them is visible and keeps the pointer (it stores it in a structure whose address goes to an inline function, `restore(arena, &kept)`): correct the callee, its own bytes do not change (3c2e3f decides 3c486f, 3c43f3).
- A store into a local (`and [ebp-10],0`) that must stay behind a store into an indexed array of another local (`arena.marks[n] = ..`): the inline function works on a named copy of its pointer parameter, `s_arena *a = arena;` (3c43f3).
- A result kept in memory although ebx is free = one of its assignments is skipped by an explicit jump, `if (left <= 0) goto store;`, not enclosed by `if (left > 0) {..}` (3c164b). `cmp [count],0` before a loop where ours compares with the zero register = every failure is `result = E; goto done;` except one plain `return` (3c36e6).
- `mov esi,[ebp+14]` right before the first call that gets it, while ours pushes the parameter and computes `lea esi,[eax+ecx]` afterwards = the cursor is not replaced by the parameter it was set from; only `char *text = *(char *volatile *)&out;` gave that (3c133c).
- `memcmp(&list[i], p, 4)` compares two memory operands again in every round (`mov ebx,[edi]; cmp ebx,[esi]`); `list[i] == *p` loads `*p` once before the loop (3c406d, 3c43f3).
- Everything right except which variables live in registers and which in memory, over the whole function: harmless spellings decide it (`blocks = (n - at) >> 2; rest = (n - at) & 3;` instead of `n -= at; ...` in the LAST block of 38ea85, 150 rows). Generate 200-300 random mixtures of such spellings of ALL statements at once and look at the smallest scores; changing one place at a time, or only the block that differs, finds nothing. `./xl search` from the plainly written version found the first hint within ten seconds.
- `push [esp+c]` three times and `call` in a function that only forwards its arguments and returns a float = the result goes through a named `float`, `float sum = f(a, b, n); return sum;`; `return f(..)` gives `jmp` (347840).
- /O2: `fld [x]; fistp [n]` where `n` lives in memory only for that = rounding by two lines of assembly on the variables themselves, `#define ROUND(to, from) __asm fld from __asm fistp to`; a helper function has a result variable of its own and gives other
  slots and registers (34a580, 349e70, 34a410). The value to round needs a named float; `low` and `high` are operators of the inline assembler and cannot be names there.
- /O2: `fmul st(1)` in an inner loop and `fstp st(0)` behind it, where ours stores the factor in memory first = the factor is a `double` local (34a410).
- /O2: three or more equal stack slots that stand ABOVE slots with fewer references = they are one local array (small frames sort by size, then by references); set to 0 from the last to the first = `v[0] = v[1] = v[2] = 0.0f` (34a160: 89 rows to 5).
- /O2: a parameter's stack slot that the first statement overwrites, `fstp [share]; fld [share]`, can be a separate variable that shares the slot; assigning to the parameter itself changes which slots later temporaries get (34a160).
- /O2: `mov edi,K; ... dec edi; jne` although the loop also counts another variable upwards in memory = `n = K; while (n--)` with its own index; a `for` keeps the index in the register (33c400, 34a2e0).
- /O2: the index of two arrays inside a structure takes a register that retail gives to another pointer: reach the arrays through locals, `float *energies = state->energy;`. The code stays `[esi+ebx*4+K]`, but the index counts for less (3488c0: 90 rows to 12).
- /O2: loads and stores at the top of a function that have equal height keep the order of the source, so the order of the initialisers can be read from retail (3488c0: the last 12 rows).
- /O2: which parameters of a `static` function travel in registers changes with `const float *row = matrix + i * columns;` in the loop body against `matrix += columns;` (347b10).
- /O2: a comparison left behind without its jump (`fcomp [K]; fnstsw ax; mov eax,X; ret`) = one more `if` with the same result follows it in the source; of the last one nothing is left (349c50).
- /O2: the rare assignment stands behind the function's last `ret` = `rest = old; if (count > old) rest = count;` and one shared `*held = rest;` at the end (34b3b0).
- /O2: `(double)` in front of one float operand, or a named constant (`float circle = 6.28..f;`), costs no instruction but shifts the numbers by which operands are sorted: whole loops of swapped factors turned at once (347bf0, 34aca0).
- `fld [K]; ..; fst [eax]` in a loop that fills records with a float constant, where ours has `mov [eax],imm` = the constant goes through a variable that is copied on afterwards: `ratio = -3.4e38f; for (..) a[i].ratio = ratio; best = ratio;`;
  assigned to `best` directly it is folded into the store, whatever its spelling (3693dc, 367d6e).
- `lea eax,[edx-7c]; movsx eax, word [eax+esi*2]` again in every round of an inner loop, no moving pointers, while a second loop over the same arrays has them = the first loop uses local pointers to the arrays (`positions = c[i].positions; signs = c[i].signs;`,
  set where the record is entered), the second names `c[i].positions[j]` (3693dc: 539 rows to 81).
- Stores of a group in another order in ONE of several equal blocks (an integer store in front of an x87 store) = that block reaches the record by the expression, `sorted[0]->energy = energy;`, not by a pointer variable set from it (3693dc, 367d6e).
- `fst [x]` or `and [i],0` one or two rows further down than ours = the product in that statement is cast, `(float)(a[p] * 2.0f)`. In a function with many equal blocks give ALL of them the cast: in one block alone it turned the registers of the whole function (367d6e).
- Large functions: count the wrong rows twice, once with `[ebp+x]` replaced by one word. When only slots are left, the name of a loop index decides them: another free variable for one inner loop swapped two parameter slots (3693dc: 18 rows to 5, 367d6e: 210 to 4).
- `x = a[p]; d = x - a[q]; c = x + a[q];` with a variable used nowhere else gives `fld [p]; fld st(0); fsub [q]; ..; fadd [q]`; with the sum written out the operands are sorted and loaded again (367d6e).
- `test bx,bx; je` of an inner loop behind a `test bx,bx; jle` of the outer one, both counts in one 16-bit register = `for (j = count - i; j != 0; j--)` with `short` counters (367d1a).
- A value that retail keeps in memory only (`mov eax,[m]; add eax,-6; mov [a],eax; mov [b],eax`, later always `mov r,[a]`), where ours gives the variable a register = there is no variable: `size - 6` is written out at every use
  (3dbf00: 48 rows; 3db524: 65 rows to 3, there one copy of it has a name; `*(byte *)&id & 0xe0` twice in 3d915c: 44 rows). Try "named / written out" for each use separately with a script.
- The other way round, `lea ecx,[this+K]; mov eax,[ecx]; push esi; push eax; ..; and eax,esi` = the values have names, the structures are still passed through pointers: `value = own->value; bits = own_mask->value; f(value & bits, *own_mask, *own)` (3d97a0).
- One block shared by many `case`s that stands inside one of them, ours at the end of the function: write `if (tries >= max) { ... } else goto again;` in every case, not `if (tries < max) goto again; ...` (3dbbe6).
- `case`s that leave by `goto restart` (a jump to the top of the function) are laid out before all others; the others keep the order of the source (3da4de).
- A pointer advanced by a size that was just stored through it, `out[1] = 6; ...; out += out[1];`, still becomes `add eax,6`, but the compiler no longer knows what it points to: loads stay behind the byte stores and members are read again (3da404).
- `mov ax,[m]; jmp L; mov ax,K; L: mov ch,al; mov cl,ah` = `_byteswap_ushort` stands in both branches (3d96b0). `x == 0 ? (word)K : _byteswap_ushort(x)`: without the cast a `movzx` follows (3d99be).
- An out variable in the stack slot of a parameter (`lea eax,[ebp+18]; push eax; ..; push [ebp+18]`) and the test of that parameter moved up between other stores = not `&parameter`, but a local of its own declared in an inner block around the call; declared at the top it gets another slot (3d8f61).
- The same variable serves two loops: declared once in front of both it sorts before variables with as many references, one per loop sorts behind them (3dbf00, `tag_size`).
- `mov ecx,this; je L2` with `L1: mov ecx,this; L2: push 6; ..call` at the end = the failure call is written out at each exit, `{ fail(6); continue; }` (3d915c). `if (a == 0) { a = b; b = 0; } if (a == 0) error;`: two separate tests, threaded later (3da86a).
- `if (x ? s != 1 : s != 2) return; if (x && ...) {..}` puts the test of the second alternative behind the code that follows, with a jump back (3dbf00). `(a && (b || c)) || (!a && d)` gives `je store; jmp end`, `a ? b || c : d` gives `jne end; jmp store` (3dbf00).
- /O2: a pointer that moves through a loop starts at its second reference with an offset that is not 0 (`p[0], p[7], p[1]`: `inc ecx` in front, `[ecx-1]`), if it is set directly in front of the loop. Retail starts at offset 0 = the
  pointer is moved in two places, `if (..) { ...; p++; continue; } ...; p++;`, or it was set earlier in the function (3eb3a0: 254 rows to 174, 3eb6d0).
- /O2: a parameter that has a slot of its own among the locals instead of its parameter slot (`mov ebx,eax; mov [esp+14],ebx`) = it is copied to a local pointer; set at the declaration it leaves its register before anything else is loaded (3eb6d0, 3eb3a0).
- /O2: the operands of a chain of `|` are sorted: the value that gets its value LAST comes first. Retail 1,2,..7 = the values are named and set from 7 down to 1, as the arguments of an inlined function are (3eb3a0).
- /O2: `[a + b]` with a and b swapped in a sum of two loads: the operands are sorted by the numbers of temporaries, and these are used again; one named value less in an EARLIER loop turned it (3eb3a0: `to[0] = x * y; to[8] = x * y; ..` for `t = x * y; to[0] = t; ..`).
- /O2: padding (`lea ebx,[ebx]`) in front of a block that is no loop = the head of a loop whose way back was removed late: `do { again = 0; f(); } while (again);` gives it, `do { f(); } while (0);`, `for (;;) { f(); break; }` do not (3e97e0).
- /O2: equal stores that stay in every `case`, only the last one merged, and the common code standing behind the FIRST case = the `default` joins them at the same place and the code behind the `switch` tests a value that every case sets,
  `if (lost != 0) {..} else {..}`: the test is gone in the end (3eab30: 150 rows to 21). `goto` to a label in the first case sinks these stores.
- /O2: `neg r; sbb r,r; and r,0xfffe; inc r` = `bit ? -1 : 1` stored into an `unsigned short`; into a `short` it is `sete` and `lea [r+r-1]` (3ebe60).
- /O2: `x << 2` and `x * 4` are not shared as one common subexpression, `x * 4` twice is (3e9c70).
- /O2: `(a >> 5) & 31` of both terms, although one mask behind the difference would do, changes the registers of `((a >> 5) - (b >> 5) + 1) & 31` (36d220).
- `./xl trace` finds nothing for a `static` function of a C file: the compiler calls it `@name@N`, not `_name`. `./xl search` keeps no meaning: it deletes `else` branches and moves statements into conditions, so read every change it offers (3ea0f0).
- A constant store that retail does before a store with an index (`mov [ebp-78],0x20; mov [ebp+eax*4+44],ecx`) and ours behind the pushes, while the constant for another structure stays behind them = the first structure's address escapes, the second's does not: the bodies of the callees that get it stand in front in the same file, and it is a variable of its own, not part of a local structure (3c4ad8).
- Frames above 0x80 bytes are sorted by references * 1000 / size (`./xl trace FILE VA --frame`): small locals that retail has BELOW a large structure, though they are named more often, are members of one local structure (3c4ad8).
- `lea reg,[a+0x1e]` between `cmp` and `ja`, where ours computes it inside the branch = the address is bound before the test, `byte *const &text = out + 0x1e; if (total <= *size) memcpy(text, ..);` (3c7394: 33 rows).
- A store in the middle of the pushes of a call, behind the argument it belongs to (`push edi; push [b]; mov [edi],edx; push ..`) = the argument is an assignment, `f(.., &(p->used = p->size), ..)` (3c77a3).
- A comparison callback with `const void *a, const void *b` copied to typed locals loads both in the prologue and reads the loop's character again in the body (`cmp word [edi],0`); with typed parameters ours loads late and shares the character (3c8536).
- `if (single) { .. } else { start = 0; break; }` with a label in front of the last `start = 0;` and `goto next;` moves the reload of a spilled loop pointer from the head of the loop to its foot (3c59c7: 27 rows).
- Priority of a variable against the moving pointer of an inline `strlen` (`mov esi,edx; lea eax,[esi+1]; .. sub esi,eax`, the length itself is the moving pointer) = the length is named more often: `*size = length;` in every branch, merged later (3c75b1).
- A parameter that later holds another pointer (`buffer = range->buffer;`) keeps its stack slot, and the result variable moves to a slot of its own (3c6f4d). A local that takes the slot of a parameter still needed in a register stands in an inner block (3c4e48).
- Two error exits that are the same in the source but not merged with their neighbour: compare the call's result in a variable of its own, `long made = socket(..); socket = made; if (made == -1) ..`; otherwise the compiler knows `socket == -1` in the clean-up and jumps past the test (3c6669).
- `mov ecx,[size]; add ecx,[space]` where ours loads `space` first = the first operand is no plain parameter; only `*(volatile dword *)&file_size + space` gave it (3c7b28).
- Float code: parentheses around a product are not neutral. `((a) * (b))` from a macro gives another order of the terms of a sum, other registers and another schedule than `a * b`; so does a cast that changes nothing,
  `(float)(a * b)`. Try both macros on all products of a function first (391a77: 80 wrong rows plain, 20 with the parentheses; 3913cd and 39091b needed the cast).
- Float code: which term of `a * b + c * d` comes first does not follow the source; it hangs on WHICH variables hold the values. Using an older local again instead of a new one (`b` for the second value of
  the last loop) swapped the last two terms of 3913cd. The names and the order of the declarations do nothing.
- Zeros stored by `mov [m],ecx` in the middle of the start of a function, and edx used for the copies in front of them, ours with ecx = the variables set to 0 are declared before those loaded from parameters (39091b).
- `[ebp+eax]` / `[eax+ebp]` as the only difference (base and index swapped, same length): some expression far above is spelled differently, e.g. a member read again instead of its local copy (390507: `codec->sample_rate * 0.5f`, not `rate * 0.5f`).
- `cmp byte [p],1` and a pointer spilled in the middle of a loop, `add eax,4; mov [m],eax; mov eax,[eax]` = the source uses one index for several arrays, `bands[k]`, `edges[k]`, `edges[k + 1]`, not moving pointers (38fa5c).
- `cvttss2si eax,[esp+4]; ret 4` = `__asm cvttss2si eax, value` as the whole body of a function without a frame (3901a2).
- /O2: in a float loop unrolled by four one copy has its two factors (or its two squares) in the other order: how the terms are named decides it for all copies. Sums of squares written directly, `*re * *re + *im * *im`, not through locals (357060, 357120); a product subtracted from a sum through a local, `float term = a[k] * b[n - k]; sum -= term;`, in both of two similar loops, one alone moves the fault to the other loop (355e30).
- /O2: `mov [x],K; mov ecx,5; jmp` in front of a tree of compares = the clamp is an `if` of its own, the compiler threads the known value through the tree; with `range = 5` written into it two later constants become a `setle` (356810).
- /O2: `mov edi,0x4000` behind the loop guard, `add edi,step` at the loop's head, uses `[edi-0x3e00]` and `[edi+half]` = the variable starts at 0 and `(position + 0x4000) >> 15` is written at each use; a variable that starts at 0x4000 is set before the guard (356040).
- /O2: returns that ours copies behind every `break` of a `do .. while (i >= 0 && count < 5)`, retail has once = `while (count < 5) { .. if (i < 0) break; }` (3562b0).
- /O2: an `int` parameter of a `static` function that retail pushes and ours passes in ebx, which also turns the registers of the caller = a structure with one member, by value (3564c0).
- `add r, -K` with a large K where ours has `sub r, K` = a store stands between the load of the value and the subtraction: `e.time = time; e.size = n; e.time = (e.time - K) * 200;` (3dc757; about 90 other spellings gave `sub`).
- Two registers swapped in a value that is tested and then used (`x = a - b + c; test; jle; sub [m],x`) = no variable in front of the test, the expression is written twice: `if ((long)(end - first(p)) > 0) { dword n = end - first(p); ... }` (3dd418, 3dd4ca, 3de6a1).
- `test eax,eax; jne` directly behind a search loop although the loop just proved it, ours jumps past it = the assignment stands in the condition with a comma: `while (p = previous(p), p != 0 && p->end != x) ;` (3dd418, 3dd4ca).
- A loop entered by a `jmp` to its test, all parameters loaded in front of it = the loop works on copies of the parameters, `const byte *at = start; dword left = size;` (3dd22b).
- `push [edx]` for an argument whose value is in a register already = the parameter is a structure of 4 bytes by value (3dc970 as called in 3dcb0b, 3dcd20). The other way round, a plain dword converted by a constructor (`push ecx; mov eax,esp`)
  spoils more than its own place: callee-saved registers are pushed at the top and the first of equal returns is not kept (3df3b2: 60 rows to 7 with a variable of the structure's type).
- Addresses copied as structures, `s_ip_address to = ip->destination;`, not as `.value`, in front of the other locals: loaded into registers in this order even if used once (3df8d3).
- `(address & 0xff) == 0` and `(byte)address == 0` differ: with the cast the compiler folds the test on paths where the value is a known constant and jumps past it (3df3b2: `test cl,cl` kept behind `cmp ecx,-1`).
- A zero register for the whole function and no ebp frame, retail the other way round: write one flag test as a bit, `!((flags >> 24) & 1)` for `!(flags & 0x1000000)` (3dd914: 32 rows to 0).
- `movzx eax,byte [m]; cmp eax,3; jb; cmp eax,4; jbe` = `dword state = x->state; switch (state)`; a switch on the byte itself compares `al`, a cast changes nothing (3ddca2, 3de405).
- Stores to a local that is never read (`and [ebp+c],0 ... mov [ebp+c],1`) = its test has nothing behind it, `if (!found) return;` at the end (3df8d3).
- `lea ecx,[eax+K]; mov edx,[ecx]` for a member read once = it goes by reference into an inlined comparison, `is_before(start, x->next) ? x->next : start` with `const dword &b` (3dd1d2).
- `cmp a,b; ja` to an error block in the middle that also serves later tests: ours keeps the last `return K;`, retail the first: `(a != 0 || b != 0) && (a == 0 || b == 0)` in place of two nested tests (3df61c).
- ml.exe has no way to write `[esi + 0]` with a displacement byte (`0f 18 46 00`), whatever stands for the zero (3dfe90).
- `jmp L; top: ..; L: cmp [count],0; jne top` (one test, at the foot) where ours tests once more in front of the loop = the pointer that moves is a local set before the loop, `const char *at = text;`; a parameter moved in the loop is loaded behind that first test (3ca38e).
- `test; jne L; fail; or eax,-1; jmp end; L: push ebx; push esi; push edi` where ours pushes some of them in front of the `jne` = everything behind the first test is a `__forceinline` function, `if (depth-- == 0) {..; return -1;} return read_parts(..);` (3cb9cd).
- `mov esi,[p]` with a parameter that makes no sense there = a local that gets no value on this path (a bug in the source); its home is the slot of that parameter (36c651).
- Two spilled registers loaded again in the other order behind a join, nothing else wrong: the order hangs on the members declared in the class, not on the function; one more inline helper in the class turned it (3c8ab3).
- A pointer with too low a priority in a short function: write the failure call out at every exit, `{ set_error(p, E); return 0; }`, instead of `goto failed` (3caacd: 18 rows, 3cb105: 44 rows); the copies are merged again.
- `mov ecx,[p+14]; mov edx,[p+10]; add ecx,edx; mov [slot],ecx` for the end of a buffer = no variable: `p->at + 1 > p->buffer + p->size` is written at every check, the compiler shares the sum (3caca7).
- `r = end - 6` made twice by `add r,-6` where ours shares it or folds it into `data + size - 6` = one of the uses has another type, `(byte *)((dword)end - 6)` (3cc057).
- A member read again (`cmp edi,[p->x]`, or its register kept) although a local holds it: the source names the member in one of the later tests; it decides which value gets the scratch registers (3cc057: 14 rows).
- `if (a & 3) ; else if (a & 0x700) ; else return E;` (empty statements) puts `return E` at the end of the function; `if (!(..) && !(..)) return E;` leaves it in place (3cb028).
- `mov [slot],K` for the shift of a loop, spilled and loaded at the loop's head behind a `jmp` = the count has a name set before the loop, `dword shift = 8 - bit;` (3ca13c: 18 rows).
- Of two locals loaded first, `mov ecx,[a]; mov al,[b]; mov [slot],ecx`: the one that gets the register (al) is initialised FIRST in the source, the one that lives in memory second (3cc4f2).
- Float code, the reason behind the line on parentheses: each pair around a float expression, and each `(float)` that changes nothing, leaves a node without an instruction (`op269` in `./xl trace FILE VA --order`). The scheduler works in
  windows of 81 nodes and these count, so one pair more or less, far above, moves the window's edge and with it one integer load or `fstp st(0)`. Equal code with a few instructions one or two places off = count what the edge needs
  and take or give that many pairs: `(s) * 0.5f` for `((s) * (0.5f))` in five of eight lines and a product in parentheses in the inline table look-up (391a77: 12 rows to 0).
- A float variable that retail keeps in memory (`fstp [m]; fld [m]`, `mov [m],0x3f000000`) and two equal ends of branches that it does not merge = in the branches with constants the store comes last,
  `value = ..; peak = 0.5f;`, not first: tails are compared before the scheduler sorts them, and the x87 candidates change with them (34be50: 104 rows to 0).
- Product of two float variables in the wrong order, `fld a; fmul b` for `fld b; fmul a`, deaf to every spelling of the product: the variable loaded second in retail got a value EARLIER in the function, e.g. as
  a temporary, `share = 3.14159f; step = share / steps;` (34f7c2: 19 rows to 0). It is the line on the operands of sums, for products too.
- `x + c * y` turned into `x - (-c) * y` (`fmul [-0.7]; .. sub`, or a positive constant and `fsubp` where retail has the negative one and `faddp`) = the product stands in parentheses in retail's source,
  `(a * h[i]) + (b * h[i - 1]) - (c * o[i - 1])`; for a term that becomes an integer both are needed, `(short)((float)((y * 0.7f)))` (34ccbf, 34bbb4).
- `fld st(1); fstp st(2)` in both arms of an `if` = `size = (float)fabs(last);` written in each arm, while the condition in front uses `fabs(last)` itself (34f7c2).
- A range test `test eax,eax; jl D; cmp eax,1; jle A; cmp eax,3; jg D` where A and D are the same code = `case 0: case 1:` and `default:` each have their own copy of the statement (34f706).
- One stack slot for two values at different times, both named in one large function: try ONE variable for them (`best = classes[frame]; switch (best) .. best = 3;`), and give every loop an index of its own; both change the registers
  of the whole function (34d66d: 190 rows to about 80).
- /O2: `mov edi,[output]` before the first float store, and floats in the slots of two other parameters = `float *out = output;` declared in front of the floats: the slot of a parameter is free for a local only behind the last read of the parameter (34b4e0).
- A pointer that must live in memory (`mov eax,[p]; add eax,K` before every loop) but gets a register in ours: move the definition of a second pointer made from it (`overlap = p + 167;`) out of the block where p is set, down to
  where it is needed; each use of p in p's own block counts with the number of values used there (34ccbf: 366 rows to 186).
- Two branches whose equal ends start with `push`es behind a call, `call f; jmp L; ..; call f; L: push edi` = the statement after the call stands in BOTH branches; one copy behind the `switch` moves `add esp` and all stack slots (34dc2e: 119 rows to 12).
- `mov ebx,[count]; neg esi; ..; push ebx; ..; add ebx,esi` (the remaining length runs along) where ours has `mov ecx,[count]; sub ecx,edi` in the loop = the length parameter of the callee (or of the inlined helper) is `short`; with `word` or `int` the difference is computed again each time (358fea, 359e04).
- `fcomp [K]; ..; mov [a],imm; fmul [K]` where ours keeps K on the x87 stack (`fld K; fcomp st(1); .. fst [a]`) = the assignment of the constant is the LAST statement of its block, `b = x - y * K; value = b * b * w; a = K;` (35a4a8, 358fea, 359e04).
- Frame slots of variables with equal use counts in another order, nothing else wrong: the packer's sort is unstable, the NUMBER of stack objects decides. Two equal work arrays side by side = one array, `float work[2][161];` (35b0af, 358d9f; 35b2c2, where it also has to share its place with one big array).
- Two counters decremented at the TOP of a loop, one of them starting at count + 1 (`lea eax,[ebx+1]; .. dec [m1]; dec [m2]`) = `while (left--)` with `left + 1` and `count - left - 1` in the body and a `short left`; a `word` gives `add [m],0xffff` (35aad0, 359e04).
- An index that runs backwards through its own register beside the forward one (`mov edx,ecx` before the loop, `lea edx,[edi+edx*4]` behind the unrolled part) = a second variable, `for (k = 1, j = i; k <= i; k++, j--)`, not `i + 1 - k` (357ab0, 358a20, 3588c0).
- A pointer spilled into the slot of a parameter that is dead = the parameter itself takes part in the swap of the two buffers, `if (odd) { before = filter; filter = work; } else before = work;` (358a20).
- /O2: a loop unrolled eight times with all eight elements loaded first = the element is written out twice, `1.0f - r[i] * r[i]`; with a named value the copies run one after the other (3582a0).
- Two output arrays through two registers of their own (`fstp [edi]; ..; fstp [ebx]; add edi,4; add ebx,4`) where ours uses one offset for both = `*a++ = x; *b++ = y;` written in every branch (359e04).
- `lea eax,[array + i]` between compare and branch, the address used once more later = `if (c) array[i] = x; else array[i] = 0;` instead of `array[i] = c ? x : 0;` (35b2c2).
- An `__asm` statement (also one inside an inlined helper such as `mov eax, fs:[0x20]`) counts two references for every address-taken local of the OUTERMOST scope: a variable whose stack slot sorts too far up behind
  such a helper is declared in an inner block (`s_heap_direct *direct;` in 2d4690, 2d4e0b).
- A large function with `__try` where a parameter or a flag got a callee-saved register that retail does not give: compare what each value has in ONE early block; a statement written in each arm of a small if/else there
  (`block->unused_bytes = ..` in two of three arms) gave a value one reference more and the whole function fell into place (2d4fff: 206 rows to 6).
- The scale of a pointer sum made in a scratch register first (`mov eax,edi; shl eax,4; lea ebx,[eax+esi]`) = the sum is written out again at its next use, `(rest + n)->previous_size`, not through the pointer (2d4fff).
- Locals that overlap in the frame though both are used: they were declared in two blocks that do not contain each other; the result of the first block is tested again in front of the second, `{ .. status = f(); }
  if (NT_SUCCESS(status)) { .. }`, and the second test is threaded away (2d5b77, 2d5d0a). A local declared one scope further out interferes with a later one, so that takes another slot (2d5d0a: `io`).
- `jb ok; ja X; cmp lo; jae X` for a 64-bit comparison, where ours has `ja X; jb ok; cmp; jae X` = the block X is written out behind each test and merged later; `goto X` gives the other order (2d6c04, 3315cf).
- `mov [g],eax; .. mov eax,[g]` after every store into a table on the stack = the table is a `BYTE sector[512]` used through a pointer of the structure's type (2d592c, 2d5d0a).
- A global set from a variable changed in one arm: `if (a == last) g = last - 1; else g = last;`; `last--; g = last;` keeps `last` in a register over the loop before it (2d5d0a: 113 rows to 21).
- `jmp` to the test of `while (*p)` in ours, the test copied in front of the loop in retail = an indexed loop, `for (i = 0; p[i] != 0; i++)` (3309b8).
- A refill of the loop's inputs standing twice, before the loop and at its end, with `return FALSE` in the middle = `fill; while (f(..)) { ..; if (again) { fill; continue; } return TRUE; } return FALSE;` (3315cf).
- `neg r; lea p,[q + r*2]` = `p -= n;` on the pointer itself; `q - n` into another variable folds to `shl; sub` (3303f9).
- After `if (n != 16) return 0;` the compiler puts 16 for n: `[a + b + 0x15c]` beside `lea r,[b + 0x10]` = some places use n and others the literal (330659).
- `mov [m],0` as `and [m],0` although a zero register is there = the store comes after that register got its next value (330a92).
- `dec eax; jne` for `f() == 1` = `switch (f()) { case 1: ..; default: .. }` (330339).
- Frame slots, exact rule (from the back end's trace; it also works at /O1): in a frame above 0x80 bytes the slots are sorted by `references * 1000 / size`, densest at the top (nearest ebp), equal ones in an order that the whole list decides. So a few wrong
  slots far apart have ONE cause: the size of a local that is only passed by address (`short unused` for `int unused`), an array one element shorter (`short codes[9]` for `[10]`), one use more or less (34685d: 41 rows to 6 with these two).
- A pointer `p = q + 16` that retail keeps in a stack slot (`mov edi,[slot]`) and ours turns into `lea edi,[ebx+K]` at each use = it is used ONCE; the second place writes `q + 16` again (346417).
- `[ebp + i*4 + K]` for two work buffers in a loop with a third, moving pointer, where ours counts `i*4` in a register = both buffers are one array, `float buffers[2][80]` (346417).
- `jl` to a failure block that stands last, behind `xor eax,eax; jmp <epilogue>` = one of the later tests is nested, `if (size >= end) { ..; return OK; } else { *out = size; return E; }`, the others are written out in place (3472ea).
- Several conditions with the same assignment (`trend = 1;` in three `else if`) leave extra copies of the store; one `||` over all of them gives one copy. The other way round, `if (a || b) X else if (c) X else Y` instead of `a || b || c`
  moves the shared copy of X to this place (34434a: 106 rows to 72 and 68 to 57).
- `8 - bit` in a stack slot, written by `mov [m],8; sub [m],edx` = no variable, the expression stands at every shift (3426d1).
- `fmul st(2); fstp st(2)` where ours has `fmulp st(2)` = `x = (float)(x * (1.0f - k * k));`, not `x *= ..` (34388b). `fld st(0); fmul [m]` for `fld [m]; fmul st(1)` = `(float)(1.0 - w) * a[i]` (343193, 345cce).
- `test byte`/constants apart, a function that is one `__asm` block behind another: which local gets which slot depends on the NAMES of the locals when all are used equally often; exchange the names until it fits (342966).
- A work buffer that starts 16 floats before the address passed on: the filter writes its history in front of the output, `float work[16 + 160]; .. work + 16` (341f63, 34685d).
- `[a + b]` for `[b + a]` in one address of a function: name the index in an EARLIER block (`int part = i * n + k;` instead of the expression twice); it shifts the numbers of the compiler's temporaries, which decide the order (34388b).
- Large float function with many temporaries, code right but the slots mixed up: `./xl trace FILE VA --frame` prints the packing (objects by references, more first, equal ones by who reached the count first; each takes a parameter's
  dead home first, then the NEWEST free slot; the slots are then ordered by references * 1000 / size). Work out from retail's offsets which values must share a variable; the natural names were right, each a, b, c of three equal blocks
  the same variable, everything else its own (391ca6: 1953 bytes, from 61 slot rows with random names to 0).
- Float: `fld st(2); fadd st(1); fstp [m]; fstp st(0)` where ours adds into the last user (`fadd st(2)`) = the value stands in a variable that is used for something else too, before or behind; a variable of its own is consumed (391ca6).
- /O2: a difference `a - b` where a and b are differences themselves is re-sorted into one sum; retail keeps both parts (`sub eax,x; sub edx,y; sub eax,edx`) = the expression is written twice, `if (abs(slow - fast) > 200) { behind = slow - fast; ..}` (3e4560: 18 rows).
- /O2: a variable that stays in its slot although ours gives it a register: one more named value in the blocks where it only lives; `for (i..) if (..) break; count = i;` instead of counting with `count` itself (3e4e00: 46 rows to 7).
- /O2: `fld st(0); fild [n]; fmul st(1); fstp [m]; fstp st(0)` in both arms, each with its own copy = `*to++ = n * (sign ? minus : plus)`; two statements in `if`/`else` share the `fild` (3e4750).
- /O2: `je` to an own copy of the epilogue instead of the first one = one `return` behind if/else; an early `return` inside a loop jumps to the first copy (3e5110).
- /O2: a parameter reloaded at every exit (`mov eax,[esp+34]; mov [eax+8],edi; ..; ret`, many equal exits) while another one has the register = one exit in the source, the compiler copies it; every written-out store before a `return` counts as a use (3e5180: 74 rows).
- /O2: static functions: a parameter whose slot is used again for a local variable stays on the stack, the others get registers; which one gets a register hangs on the order of the parameters, try all orders by script (3e5110, 3e6ae0).
- /O2: `movzx eax, al` behind `mov al,[m]` = the value goes through an `u8` variable that is compared with 32-bit ones (3e5880); `xor ecx,ecx` in front of `mov cl,[m]` = byte arithmetic with 32-bit instructions behind it, keep it in an own `u8` variable (3e5b00).
- /O2: `for (i = 0; i < N; i++)` over rows is unrolled by 4 (or completely when the body is small), a loop that counts down is not; one more temporary in the body stops the unrolling (3e6ae0).
- /O2: unrolled row loops with two alternating pointers: `next = line + pitch;` stands at the START of each row, not at its end (3e6ae0: 130 rows).
- /O2: refill of a bit reader: `next = *from++; bits = next >> 1; left = 31; value = next & 1;` and `value = *from; bits = value; ..; value &= 1;` give the same instructions, but the first gives `bits` a higher priority, and with that the registers of the whole function (3e6ae0: 109 rows; 3ebe60: 15 rows).
- /O2: `shr ecx,1; shr ecx,3` not folded = the first shift is the argument of a `__forceinline` function that divides again (`start(.., width / 2)` with `width / 8` written directly into its expression) (3e6ae0).
- Which of two equally large locals lies nearer to ebp: the one the source names more often, with equal counts the one named last (3e6ae0).
- Functions of thousands of bytes: measure the distance three times, as it is, without stack offsets, without stack offsets and register names; the plain number of wrong rows jumps with every shifted slot and leads a search astray (3e6ae0: 2513 rows to 0).
- /O2 ltcg: a parameter stays on the stack although a register is free = the function is called directly by one with 16-byte aligned locals; a call through a forced inline helper does not count (3fae60 from 400d90: `push = push_matrix(push, method, m)`).
- /O2: `lea ecx,[eax+eax*2+0x5d]; lea eax,[ebp+ecx*4]` for `table[i].field` in a loop test, where ours has `add eax,0x1f; lea eax,[eax+eax*2]` = the index has a name, read through the same pointer: `index = m->count & 1; while (m->flips[index].pending);` (3f77c0, 3f8ad0).
- /O2: the byte `[esi+0xd]` of a dword is loaded again in every block, and the pointer stays in a callee-saved register = the bit field is taken with a macro, `((p->format & 0xff00) >> 8)`, each time; a byte pointer or an inline parameter makes one load of it (3f7600, 3fdbc0).
- /O2: `((x >> 24) + 1) * 64` keeps `shr 0x18; inc; shl 6`; written `<< 6` it folds to `shr 0x12; and 0x3fc0; add 0x40` (3fd9c0).
- A 64-bit hardware counter read as high, low, high and used with `add/adc` or compared from memory = a LARGE_INTEGER whose halves are assigned, not `(qword)high << 32 | low` (3fe98d, 3feea0).
- /O1 ltcg: frame slots tell the statements: `tools/lttrace.py MAIN VA frame` lists the references of each object; one reference more than ours = the statement stands in both branches of an if (3fe67f: four stores per branch).
- /O2 ltcg: a `push edi` of the prologue that stands behind the first stores = the first store goes through an inline helper, `set_register(&r->x, 0)` (3feff0); the same moves `add cl,4` behind a store (401e96).
- /O2: `test ecx,ecx; jne; xor eax,eax; ret` in place, but the zero loaded before the test = one exit: `result = 0; if (x) { result = ..; } return result;` (4005c0).
- `call f; xor eax,eax; test eax,eax; jne out` in straight code = the end of an inlined `static` function with an error exit further up, `result = g(); if (result) return result; ..; f(); return 0;`, called as
  `result = h(); if (result) return result;`: its error exit jumps out directly, the zero of its last line is tested without need (34c9dc; about 40 other spellings of the zero were all folded).
- A clearing loop over three dwords, `lea edi,[..]; xor eax,eax; stosd` x3, against `memset`, `xor eax,eax; lea edi`: the loop's counter also changes which parameter slots are free for locals (34d66d: 172 rows to 67).
- A parameter loaded in the prologue (`mov ebx,[ebp+8]`) although a loop runs before its first use = an initialiser at the top reads a member through it, `bits = encoder->mode_bits;`; in a function that stores nothing the
  member stays an operand at its later uses, `mov eax,[edx+K]`, so no trace of the variable is left (34d4e1: 62 rows to 28).
- `mov eax,[esi+ecx*4]; lea edx,[eax+K]` (two registers) for an address used three times = `list[i]->x` written out each time; `mov ecx,[..]; add ecx,K` in one register = a pointer variable, with a higher priority (34d4e1).
- **Order of two commutative operands** (`[a + b]` base and index, `fld a; fmul b`, terms of a sum), the whole rule; read, not searched, with `../.venv/bin/python tools/ranks.py FILE VA` (every operand sort with its ids; `--flip H` turns one sort
  and shows if it is the cause; `--numbers` lists the temporaries in order). Operands are sorted by rank, highest first, and the first one is the base register or the value loaded first. A nested expression stands before a single value. Between single values:
  - two NAMED variables: the one that appears LATER in the function comes first (rank = 0x20 * its place in the order of first appearance; parameters come before all locals, `this` is 1). So move the first mention, not the statement that differs: retail `[watch + j + K]`,
    ours `[j + watch + K]` = the pointer is set after the index, `j = 0; watch = ..;` inside the loop, not above it (3d3c01). `fld gain; fmul scale` = `scale` gets its first value before `gain` does, `scale = 1.0f; gain = 0.0f;` at the top (34685d; with that
    order `scale` also stays on the x87 stack unless the product is `(float)(gain * scale)`).
  - two TEMPORARIES of the compiler (a moving pointer and the distance to another array, or `(n + 1) * 4`): rank = 0x40 * number, 16 bits, so number modulo 1024 counts, and the one made later comes first unless a multiple of 1024 lies between them. In the first loop that needs it the distance
    is made after the pointer, so `[distance + pointer]` is normal there; a later loop that uses the same distance again has `[pointer + distance]` (332368). The other order means that such a multiple lies between. Both numbers are in the listing, so the count of numbers missing (or too many) in front of the pair is known: 34fdb6 267..370, 332368 45..113, 390ef1 126..588.
  - what gives numbers (each distinct expression one, and again in every round in which a loop's pointers are made): an array cleared by a loop instead of `memset` +61, by two nested loops +105 (34fdb6: two of them, 0 rows); parentheses or `(float)` around a float
    sum in a loop with moving pointers +7 each, around a product 1..8 (332368: `TIMES(a, b) ((a) * (b))` for every product, +54, 0 rows, and it repaired a `fstp`/`cmp` order as well); an index of its own for a loop +4..13; all locals of each loop declared in its block
    (index, pointers, values) +93 for four loops (390ef1, with `TIMES` and `MINUS` 0 rows). Nothing: `*p++` for `p++`, `p = p + n`, `a + i` for `&a[i]`, order of the operands, a swap's own temporary.
  - loads through a temporary address, `*p + *q`: rank = 0x4000 * (number modulo 4), so one number more or less in front turns such sums; add numbers in fours, or repair the sums with one pair of parentheses more or less (390ef1).
  - first try therefore: block-local variables for every loop, then the macros `((a) * (b))` and `((a) - (b))` on the whole function, then loops for `memset`; look at the two numbers after each step.
