# The assembly, in C

[in_c/](../in_c) gives C99 versions of 268 assembly functions. Read them to see how a routine works or to port it to another processor.
The image build uses assembly in [src/](../src) where the sources tried with the period compiler did not reproduce the original bytes.
[NATIVE.md](NATIVE.md) shows how to build whole libraries with the C versions.

[IN_C.tsv](IN_C.tsv) lists 308 originals. It marks 69 from Intel's compiler as `compiler` and the other 239 as `hand`,
including the linker's jumps to the kernel. Each row gives the C file and test results here and on other processors,
or explains why there is no C version.

- Most C files have the name of their source in `src/`. `acos` is in `math_x87.c`, `notify_unwind` in `try_frames.c`.
  `vector_entries.asm` is split between `fft_real.c` and `fft_short_complex.c`. Some of `vector_search.asm` is in `vector_extremes.c`.
  `Stands for name (0x...)` above a function names the originals. One with a parameter often stands for several.
- The image build looks for sources under `src/` and leaves out `in_c/`.
- `awk -F '\t' 'NR>1 {n++; c+=($6!="-")} END {print n, c}' docs/IN_C.tsv` counts originals and those with C versions.
  `python in_c/run_tests.py write` makes the list after successful tests here and on both other processors.

## Taking one function into a port

1. **Find it.** Look up the name or address in [IN_C.tsv](IN_C.tsv). Search the listed file for the address with `0x`.
   Read the comment for the parameters and their limits. For example, `fft_short.c` points to `fft_8` in `fft_short_complex.c`
   for the split transform. Where a row says *compared as a part of it*, the function column names the test entry point.
2. **Copy the C file, its local headers and the files it calls.** Of the 53 C files, 33 need no other C file from `in_c/`.

   | To call | Copy, too | The program provides |
   | --- | --- | --- |
   | `ippsFFT..._R_32f`, `ippsDotProd_32f` | `vector_sum_products.c` and all `fft_*.c` except `fft_radix4_split.c` and `fft_short_complex.c` | `g_column_orders` |
   | `fft_split_radix4`, `.._to` | `fft_radix4.c` | |
   | `ippsMinIndx_32f`, `ippsMax_32f` | `vector_largest.c`, `vector_extremes.c`, for the first `vector_find_largest.c` and `vector_search.c`, too | |
   | Any function in `fft_short_complex.c`, including `ippsCopy_16sc` | `vector_fill.c` | |
   | `pitch_rate`, `pitch_rate_all` | | `g_circle`, `g_pitches_times_64`, `g_pitch_distances` |
   | a converter of the movie player | `convert_mmx.c`, not for YUY2 | `g_place`, and what `convert_set_surface` fills |
   | `crt_pow` | `math_exits.c`, `math_dispatch.c` | `math_error`, `g_skip_math_errors` |
   | `crt_asin`, `crt_acos` | `math_dispatch.c` | the same |
   | `crt_sinh`, `_cosh`, `_tanh`, `_exp`, `_fmod` | `math_finite.c`, `math_exits.c`, `math_dispatch.c`, `math_x87.c` | the same |
   | `call_frame_block` | `try_frames.c` | as for the next |
   | `except_handler`, `run_finally_blocks` | | `unwind_inner_frames`, `g_unwind_notice` |
   | a command for the graphics chip | | `push_make_space`, `g_push_buffer`, `g_shader_constants` |

3. **Provide the variables.** The files only declare them. Look up addresses in `config/globals.csv`. For `g_device` and
   `g_shader_constants` see `include/d3d8_lib.h`. Pitch tables and `g_column_orders` come from your executable.
   For example, `image.rd(0x4652e8, 80)` in `tools/image.py` reads the 80 bytes of `g_column_orders`.
   The other variables change at runtime. `convert_set_surface` in `src/bink/convert_tables.c` fills the converter tables.
   `g_push_buffer` starts at the beginning of `g_device`.
4. **Provide the callbacks.** In `src/`, `math_error` corresponds to `_87except`, `push_make_space` to `D3DDevice_MakeSpace`
   and `unwind_inner_frames` to `_global_unwind2`, which calls the kernel's `RtlUnwind`. To skip error reports, set `g_skip_math_errors`
   to 1 and supply a stub as below. With reporting enabled, handle the adjusted exponents for range errors as described in `math_parts.h`.
5. **Declare it.** For a function missing from the headers, copy its full declaration from the definition and end it with a semicolon.
   These functions use the C calling convention. Update callers that use `__stdcall` or pass arguments in registers.
   Check for extra parameters such as `largest`, `direction` and `factor` that select among the originals.
6. **Preserve rounding.** Compile as C99 without `-ffast-math`. Use `-ffp-contract=off` to keep multiplication and addition separate, especially on ARM.
   For 32-bit x86 use `-msse2 -mfpmath=sse` to avoid extra precision in x87 registers.

To try `pow`, put `port.c` beside `math_pow.c`, `math_exits.c`, `math_dispatch.c` and `math_parts.h`.

```c
// port.c: cc -std=c99 -O2 -ffp-contract=off port.c math_pow.c math_exits.c math_dispatch.c -lm
#include <stdio.h>
#include "math_parts.h"

int g_skip_math_errors = 1;

double math_error(int operation, int error, double x, double y, double result)
{
	(void)operation, (void)error, (void)x, (void)y;
	return result;                 // never called
}

int main(void)
{
	printf("%.17g\n", crt_pow(2.0, 0.5));
	return 0;
}
```

### What the tests found

- The C versions matched the original on the inputs tried, with the exceptions below. Comments flag unusual results
  such as `ippsMinIndx_32f` finding the largest value. Some routines also accept partial groups and process just the requested elements.
- The same held on 32-bit x86. On 64-bit ARM, `pow`, `exp`, `sinh`, `cosh` and `asin` differed from the host in up to 2 of 100 calls.
  The test reports differences as a fraction of the largest finite result. The significand of `long double` has 113 bits on that ARM
  and 64 on x87. Differences are more frequent where `long double` has only double precision. Big-endian processors are untested.
- Natural alignment suffices for the C code even where the original requires 16-byte alignment.

### What stays the job of the caller

- **Sizes and pointers.** Supply valid buffers and counts. See each entry for its error codes. The `ipps...` vector functions
  reject missing inputs and counts below 1. `ippsMinIndx_32f` allows a null index. Real transforms can allocate their own workspace.
- **Addresses, if every bit counts.** Match each vector's original address modulo 32 for dot products and float minima and maxima.
  Alignment determines which elements the original processes together. A different order can change the last bits of a sum or the index of a tie.
- **Records.** `s_codec` and `s_channel` in `wmadec/decoder.h` have only the members that are used, some of another type; the caller copies them from
  its own and back, or puts its own header in their place. `s_try_frame` stands for what the original finds on the stack. The tables that
  `ippsFFTInitAlloc_R_32f` makes have another order than those of the assembly: use both from here or both from there.
- **Threads.** The variables that the program provides are there once, and so is the note in `try_frames.c` which block runs. Nothing else is kept from
  one call to the next.

## The test

`python in_c/run_tests.py` runs the originals that have C versions, read from your executable (`RETAIL_XBE`), in the emulator Unicorn, and the C
functions, compiled by clang, on made-up inputs. It prints the comparison count at the end. It needs `pip install unicorn` and an x86.
It ends with 1 for failures, missing entries or requested tests that could not run.
With `--on arm64` or `--on x86-32` each call of a C function is also made in a program for ARM with 64 bits (in the emulator qemu-aarch64) or x86
with 32, on the same numbers, and compared with the result here. Where something is missing it says NOT RUN and why. Who changes a function runs only
its group: `python in_c/run_tests.py crt_pow`.

*Equal* means no difference found by that test. Some tests count two NaNs as equal. On other processors the two signs of zero count as equal too. *Part of* means that a function has no comparison of its own, but ran
inside of one that has. The math tests can use the host coprocessor for some instructions. Its last bit may differ from the console's.

## The table

The first line count estimates assembly size. The second counts C lines without headers. Check source lengths with `wc -l`
using the paths in columns 3 and 6 of [IN_C.tsv](IN_C.tsv). Prefix column 6 with `in_c/`.
*By* follows the list, H for `hand` and C for `compiler`. The rows group the originals by their C files where there is one.

| Group | By | Functions | Lines (assembly, C) | What | What holds |
| --- | --- | --- | --- | --- | --- |
| xvoice/fft_real | C | 10 | 1151, 434 | spectrum of real numbers and back: the entries | equal |
| xvoice/fft_tables | C | 20 | 2084, 453 | tables of angles; how a long transform is cut | equal |
| xvoice/fft_radix4, fft_radix4_split | H | 8 | 842, 136 | Fourier transform of 8 to 1024 numbers | equal |
| xvoice/fft_short, fft_short_complex | C | 36 | 2965, 204 | the same for 1 to 8; a copy | equal |
| xvoice/fft_columns, fft_order, fft_multiply | H | 23 | 1306, 201 | columns, bit-reversed order, products | equal |
| xvoice/fft_recombine | H | 2 | 432, 112 | half-length transform to spectrum | equal except for 4 complex numbers, within 1.1e-7 of the largest. The real FFT handles that size separately |
| xvoice/vector_fill | H | 16 | 1520, 47 | copy, clear, fill | equal; 2 only read ahead: no C |
| xvoice/vector_extremes, _search, _largest, _find_largest | both | 19 | 1124, 310 | smallest, largest, place | equal |
| xvoice/vector_sum_products | H | 9 | 905, 282 | sums of products | equal |
| xvoice/speech_filters | H | 2 | 566, 110 | the filters of the speech codec | equal with SSE, as on the console; without it 4.6e-7 of the largest sample |
| xvoice/speech_vectors, speech_lsf, speech_post_filter, chat_pitch_list | H | 5 | 313, 164 | a dot product, a polynomial, a spectrum product and two pitch scores | equal |
| xvoice/chat_processor, codec_stack | H | 4 | 97 | asks the processor; changes the stack | the machine itself: no C |
| bink/convert_*_mmx | H | 23 | 978, 398 | pictures to pixels, seven formats | equal |
| libcmt/memcpy, strchr, strstr, strings, compare_ascii | H | 10 | 939, 211 | memory and strings | equal |
| libcmt/long_integers, mul_div | H | 10 | 552, 139 | 64-bit arithmetic with 32 bits, MulDiv | equal |
| libcmt/math_entries, _finite, _dispatch, _exits | H | 52 | 1394, 338 | sinh, cosh, tanh, exp, fmod | equal; `pow_finite` as math_pow; 8 have no C |
| libcmt/math_pow | H | 4 | 239, 107 | pow | one in the last place, in about 1 of 200 results |
| libcmt/math_asin, math_x87 | H | 6 | 244, 78 | asin, acos, conversion to a whole number | equal |
| libcmt/try_frames, frame_jumps | H | 14 | 394, 132 | exceptions: which filters and blocks run | equal order of calls; 7 are the stack itself: no C |
| wmadec/transform, output_fast | H | 2 | 342, 198 | Fourier transform; samples of a block | equal |
| xnet/checksum, settings_disk | H | 3 | 198, 53 | checksums | equal |
| xnet/logon | H | 1 | 23 | calls code that the server has sent | the machine itself: no C |
| d3d8/math | H | 6 | 196, 80 | roots, powers, matrices | equal |
| d3d8/render_states, shaders_and_targets, interrupts | H | 7 | 225, 88 | commands for the chip | equal; clock and debugger stop: no C |
| imports/kernel_imports, xapilib/code_selector | H | 16 | 211 | jumps to the kernel; a table of the processor | the machine itself: no C |
