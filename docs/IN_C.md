# The assembly, in C

308 functions of these libraries are assembly in the original: 239 were written by hand, 69 came from Intel's compiler. The build needs them as they
are, because no source for the period's compiler gives their bytes. [in_c/](../in_c) has 268 of them a second time, in standard C (C99), for two
readers: who wants to know what they do without knowing the instructions, and who wants to run a library on another processor. This page is about single
functions; [NATIVE.md](NATIVE.md) builds whole libraries with them.

- `in_c/<library>/<name>.c` is the C version of `src/<library>/<name>.asm`, or of the assembly inside of `src/<library>/<name>.c` or `.cpp`;
  `acos` is in `math_x87.c`, and `notify_unwind` in `try_frames.c`. `Stands for name (0x...)` above a function names the originals; one with
  a parameter often stands for several.
- No build of the image takes them in, and they are not below `src/`, because the tools compile and read every source there.
- [IN_C.tsv](IN_C.tsv) lists all 308: the file, the C function, and what holds here and on other processors, or why there is none
  (`python in_c/run_tests.py write` makes it).

## Taking one function into a port

1. **Find it.** Look up the original's name or address in [IN_C.tsv](IN_C.tsv): it names the file and the C function. Read the comment above that one.
   It says what the parameters are and what must not be passed.
2. **Copy the file, the headers of its folder that it includes, and what else it calls.** 33 of the 53 C files call no other. For these something has
   to come along:

   | To call | Copy, too | The program provides |
   | --- | --- | --- |
   | `ippsFFT..._R_32f` | the seven other files `fft_*.c` but `fft_radix4_split.c` and `fft_short_complex.c`, `vector_sum_products.c` | `g_column_orders` |
   | `fft_split_radix4`, `.._to` | `fft_radix4.c` | |
   | `ippsMinIndx_32f`, `ippsMax_32f` | `vector_largest.c`, `vector_extremes.c`, for the first `vector_search.c`, too | |
   | `ippsCopy_16sc` | `vector_fill.c` | |
   | `pitch_rate`, `pitch_rate_all` | | `g_circle`, `g_pitches_times_64`, `g_pitch_distances` |
   | a converter of the movie player | `convert_mmx.c`, not for YUY2 | `g_place`, and what `convert_set_surface` fills |
   | `crt_pow` | `math_exits.c`, `math_dispatch.c` | `math_error`, `g_skip_math_errors` |
   | `crt_asin`, `crt_acos` | `math_dispatch.c` | the same |
   | `crt_sinh`, `_cosh`, `_tanh`, `_exp`, `_fmod` | `math_finite.c`, `math_exits.c`, `math_dispatch.c`, `math_x87.c` | the same |
   | `call_frame_block` | `try_frames.c` | as for the next |
   | `except_handler`, `run_finally_blocks` | | `unwind_inner_frames`, `g_unwind_notice` |
   | a command for the graphics chip | | `push_make_space`, `g_push_buffer`, `g_shader_constants` |

3. **Provide the variables.** The files only declare them; `config/globals.csv` has the address of each. The values of the constant tables,
   `g_column_orders` (80 bytes) and those for the pitches, are in your executable: `image.rd(0x4652e8, 80)` in `tools/image.py` reads the first. The
   others change while the program runs. `convert_set_surface` in `src/bink/convert_tables.c`, which is C, fills those of the converters.
   `g_push_buffer` is the beginning of `g_device`.
4. **Provide the functions.** `src/` has all three: `math_error` is `_87except`, `push_make_space` is `D3DDevice_MakeSpace`, and `unwind_inner_frames`
   is `_global_unwind2`, which calls `RtlUnwind` of the kernel. If nobody needs reports of errors, set `g_skip_math_errors` to 1; then `math_error`
   is never called. (Do not just return its `result`: that of a number too large or too small has another exponent, see `math_parts.h`.)
5. **Declare it.** The headers declare what other files call. For a function that is in none, copy the first line of its definition. All have the usual
   calling convention of C. Many originals are `__stdcall` or take arguments in registers, so sources of `src/` that call one need its new prototype,
   and sometimes another parameter: `largest`, `direction` or `factor` choose among the originals.
6. **Compile it as C99, so that nothing changes the rounding:** no `-ffast-math`; for ARM `-ffp-contract=off`, or the compiler joins a multiplication
   and an addition to one step; for x86 with 32 bits `-msse2 -mfpmath=sse`, because the coprocessor keeps more digits.

For example `pow`, from a folder with `math_pow.c`, `math_exits.c`, `math_dispatch.c` and `math_parts.h`:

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

### What it promises

- The result of the original, bit for bit, for all that the original allows. The few exceptions are in the last column of the table below. A mistake
  of the original that shows in a result is kept, and the comment says so. With a count that the original cannot take, and with which it runs on past
  the end of a vector, the C version does as many elements as were asked for.
- The same on x86 with 32 bits. On ARM with 64 bits `pow`, `exp`, `sinh`, `cosh` and `asin` differ in the last place of a double in up to 2 of 100
  results, because a `long double` has 113 digits there, not 64; where it is no longer than a double, they do so more often. A processor with the
  highest byte first was not tried.
- Any address that suits the elements will do, also where the original needs a multiple of 16.

### What stays the job of the caller

- **Sizes and pointers.** As in the original nothing tests them, but in the functions with public names (`ipps...`), which return an error for a null
  pointer or a count below 1.
- **Addresses, if every bit counts.** The original adds and compares several elements at a time, and where a vector lies decides which ones. So it
  does here in the sums of products and in the search for the largest or smallest float. For the bits of the original the vector has to lie as there,
  by the remainder of its address divided by 32. Anywhere else a sum can have other last bits, and of several equal elements another one can be found.
- **Records.** `s_codec` and `s_channel` in `wmadec/decoder.h` have only the members that are used, some of another type; the caller copies them from
  its own and back, or puts its own header in their place. `s_try_frame` stands for what the original finds on the stack. The tables that
  `ippsFFTInitAlloc_R_32f` makes have another order than those of the assembly: use both from here or both from there.
- **Threads.** The variables that the program provides are there once, and so is the note in `try_frames.c` which block runs. Nothing else is kept from
  one call to the next.

## The test

`python in_c/run_tests.py` runs each original, read from your executable (`RETAIL_XBE`), in the emulator Unicorn, and the C function, compiled by
clang, on half a million made-up inputs, in ten seconds. It needs `pip install unicorn` and an x86, and ends with 1 if one result is wrong.
With `--on arm64` or `--on x86-32` each call of a C function is also made in a program for ARM with 64 bits (in the emulator qemu-aarch64) or x86
with 32, on the same numbers, and compared with the result here. Where something is missing it says NOT RUN and why. Who changes a function runs only
its group: `python in_c/run_tests.py crt_pow`.

*Equal* means equal bits, for floating point too; any two NaNs count as equal. *Part of* means that a function has no comparison of its own, but ran
inside of one that has. The emulator is no console: it calculates sines, powers and logarithms on the coprocessor of the computer that runs the test,
whose last bit may differ from the console's.

## The table

Lines are those of the assembly and of the C file. *By*: H by hand, C by the compiler.

| Assembly in `src/` | By | Functions | Lines | What | What holds |
| --- | --- | --- | --- | --- | --- |
| xvoice/fft_real | C | 10 | 1151, 434 | spectrum of real numbers and back: the entries | equal |
| xvoice/fft_tables | C | 20 | 2084, 455 | tables of angles; how a long transform is cut | equal |
| xvoice/fft_radix4, fft_radix4_split | H | 8 | 842, 139 | Fourier transform of 8 to 1024 numbers | equal |
| xvoice/fft_short, fft_short_complex | C | 36 | 2965, 208 | the same for 1 to 8; a copy | equal |
| xvoice/fft_columns, fft_order, fft_multiply | H | 23 | 1306, 205 | columns, bit-reversed order, products | equal |
| xvoice/fft_recombine | H | 2 | 432, 112 | half-length transform to spectrum | equal; for 4 numbers, which no transform here has, 1.1e-7 of the largest |
| xvoice/vector_fill | H | 16 | 1520, 49 | copy, clear, fill | equal; 2 only read ahead: no C |
| xvoice/vector_extremes, _search, _largest, _find_largest | both | 19 | 1124, 309 | smallest, largest, place | equal |
| xvoice/vector_sum_products | H | 9 | 905, 276 | sums of products | equal |
| xvoice/speech_filters | H | 2 | 566, 111 | the filters of the speech codec | equal with SSE, as on the console; without it 4.6e-7 of the largest sample |
| xvoice/speech_vectors, speech_lsf, speech_post_filter, chat_pitch_list | H | 5 | 313, 163 | four small calculations | equal |
| xvoice/chat_processor, codec_stack | H | 4 | 97 | asks the processor; changes the stack | the machine itself: no C |
| bink/convert_*_mmx | H | 23 | 978, 394 | pictures to pixels, seven formats | equal |
| libcmt/memcpy, strchr, strstr, strings, compare_ascii | H | 10 | 939, 214 | memory and strings | equal |
| libcmt/long_integers, mul_div | H | 10 | 552, 143 | 64-bit arithmetic with 32 bits, MulDiv | equal |
| libcmt/math_entries, _finite, _dispatch, _exits | H | 52 | 1394, 341 | sinh, cosh, tanh, exp, fmod | equal; `pow_finite` as math_pow; 8 have no C |
| libcmt/math_pow | H | 4 | 239, 109 | pow | one in the last place, in about 1 of 200 results |
| libcmt/math_asin, math_x87 | H | 6 | 244, 80 | asin, acos, conversion to a whole number | equal |
| libcmt/try_frames, frame_jumps | H | 14 | 394, 136 | exceptions: which filters and blocks run | equal order of calls; 7 are the stack itself: no C |
| wmadec/transform, output_fast | H | 2 | 342, 208 | Fourier transform; samples of a block | equal |
| xnet/checksum, settings_disk | H | 3 | 198, 54 | checksums | equal |
| xnet/logon | H | 1 | 23 | calls code that the server has sent | the machine itself: no C |
| d3d8/math | H | 6 | 196, 82 | roots, powers, matrices | equal |
| d3d8/render_states, shaders_and_targets, interrupts | H | 7 | 225, 88 | commands for the chip | equal; clock and debugger stop: no C |
| imports/kernel_imports, xapilib/code_selector | H | 16 | 211 | jumps to the kernel; a table of the processor | the machine itself: no C |
