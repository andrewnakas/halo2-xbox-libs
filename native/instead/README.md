# C in place of inline assembly

The folders `instead` have C for each piece of assembly that stands inside of a C function of `src/`, or in a macro: this one what several libraries
need, `native/<library>/instead` what only one does. Functions that are assembly as a whole mostly have a C version in [in_c](../../in_c).
`native/build.py` copies a source, puts the pieces in their places and compiles the copy; `src/` itself stays as it is.

A file has the name of its source: `native/xnet/instead/chip.cpp` for `src/xnet/chip.cpp`, and `include/xl.h` in either folder for `include/xl.h`.
Lines that begin with `//==` say which piece the lines below them stand for:

| Line | What the lines below replace |
| --- | --- |
| `//== try_lock` | the first piece of assembly in the function `try_lock` |
| `//== try_lock, piece 2` | the second one there; `__asm` lines without other code between them are one piece |
| `//== try_lock, all of it` | the whole body of the function, without its braces |
| `//== s_miniport::read_processor_clock` | the same for a function of a class: its name is written as in the source |
| `//== #define k_executable_base` | the macro |
| `//== in front` | nothing: they come before the first line of the source |
| `//== line: int g_tries = 3;` | the line with exactly this text, which stands once in the source |
| `//== in struct c_sizes` | nothing: they come before the first member of the struct |

A few macros without assembly are replaced, too, because their words mean something else today: `ROUNDED` is a cast, which rounds only with an option
of the old compiler; `BLUE_16` gives 0 for the darkest values, as in the original; and `APU_AT` and `CODEC` are places in memory at
which only the console has a sound chip ([chip_registers.h](../dsound/include/chip_registers.h)).

And six lines of plain C are replaced: a shift by -1 and one by 32, three reads behind the end of a variable, whose results nobody uses, and a loop that goes
through two lists as if they were one. The original does so, and its bytes ask for it, but the language gives such a step no meaning, and a compiler of today
may draw any conclusion from it. Each line says so where it stands, in [block_reader.c](../bink/instead/block_reader.c),
[chat_encoder.c](../xvoice/instead/chat_encoder.c), [speech_decoder_packets.c](../xvoice/instead/speech_decoder_packets.c),
[print_format.cpp](../libcmt/instead/print_format.cpp), [channel_messages.cpp](../xnet/instead/channel_messages.cpp) and
[services_ticket.cpp](../xonline/instead/services_ticket.cpp).

The old compiler runs `__finally` on return from `__try`. The native macros skip it on return, so
[locks.cpp](../crt/instead/locks.cpp) releases the lock explicitly.

What the assembly calculates on the processor's stack of floats has the 53 bits of a `double`, the console's setting; what it calculates with SSE
is rounded to a `float` after each step ([four_floats.h](../xvoice/include/four_floats.h)). So the results have the same bits.
