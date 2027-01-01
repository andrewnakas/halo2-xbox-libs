# libcmt: the C runtime

This library has the functions of the C standard: memory, strings, files, formatted text, mathematics. It also has what the compiler calls
without being asked: `new`, 64-bit arithmetic, and the machinery of C++ exceptions. The game and most other libraries call it, for example
`sprintf` (320795), `fopen` (321b42), `qsort` (321460) and `rand` (321f75). Below it is the [base library](../xapilib/README.md), which also
starts it (`_rtinit` and `_cinit` in [startup.cpp](../xapilib/startup.cpp)).

## Start here

1. `malloc` calls `_nh_malloc` ([heap.cpp](heap.cpp)), which decides when to retry. `RtlAllocateHeap` in [heap_blocks.cpp](../xapilib/heap_blocks.cpp) searches the free lists.
2. `print_into` ([print.cpp](print.cpp)), then `_output` ([print_format.cpp](print_format.cpp)): how `sprintf` works.
   [crt_format.h](../../include/crt_format.h) explains the words.
3. For exceptions the head of [crt_eh.h](../../include/crt_eh.h), which explains the words, and then `__InternalCxxFrameHandler`
   ([frame_handler.cpp](frame_handler.cpp)).

## How it works

**An exception, from `throw` to `catch`.** A function that can catch, or that has objects to destroy, puts a *handler frame* on the stack: a
record with the address of its handler. Each frame points to the one before it.

1. The compiler turns `throw x` into a call of `_CxxThrowException` ([exception_objects.cpp](exception_objects.cpp)). It packs the address
   of the object and that of its description, with a list of its types, into a record, and gives that to the system.
2. The system calls the handler of each frame, from the newest one outward. Each C++ function with such a frame has a tiny handler, which loads
   the address of the function's tables and jumps to `__CxxFrameHandler` ([frame_jumps.cpp](frame_jumps.cpp)). That calls
   `__InternalCxxFrameHandler`.
3. For a frame with `try` blocks, `find_catch` ([frame_handler.cpp](frame_handler.cpp)) reads the tables. A number in the frame, the
   *state*, says which `try` blocks are around the place. If no `catch` fits one of the types, the system goes on with the next frame.
4. If one fits, `catch_exception` binds a reference or makes a copy if needed. Then it *unwinds*. `_UnwindNestedFrames` calls on the
   system to unwind as far as the marker or the function's frame. The handlers destroy their objects. `__FrameUnwindToState` does the same for the
   `try` block itself.
5. `call_catch_block` runs the `catch` block. The block returns the address at which the function goes on, and `_JumpToContinuation` jumps
   there. After `throw;` there is no such address, and the search goes on with the next `try` block around it.

If an uncaught C++ exception reaches the library's filter, it calls `terminate` ([exception_ends.cpp](exception_ends.cpp)). C code with
`__try` has frames as well, with another handler, `_except_handler3` ([try_frames.cpp](try_frames.cpp)).

**A line is read from a file.** `fgets` ([stream_data.cpp](stream_data.cpp)) locks the *stream*, a file with a buffer, and takes one
character after the other with `getc`, at most `count - 1`. It stops at a line feed or end of input. The `getc` macro takes the character
out of the buffer and calls `_filbuf` when the buffer is empty. `_filbuf` fills it by `_read` ([files.cpp](files.cpp)). For `_read` a file
is a small number. `_read_lk` looks up the handle that belongs to the number, calls `ReadFile`, and in a text file turns CR LF into LF. A
lone CR stays.

**A number loses its fraction.** `_ftol2` ([math_x87.cpp](math_x87.cpp)) converts to a 64-bit integer. It normally cuts toward zero.
2.7 becomes 2, and -2.7 becomes -2. It leaves a rounded result of `-2^63` alone.

**A sine.** There is no `sin` or `cos` here. The compiler writes the processor's own instructions for them, `fsin` and `fcos`, into the code
that needs them. So their last digits are those of the floating point unit. `exp`, `pow`, `asin` and others are functions of this library,
but they calculate with instructions of that unit too.

## The files

| File | What it does |
| --- | --- |
| **Memory** | |
| [heap.cpp](heap.cpp) | `malloc`, `free`, `new`: all hand over to the heap of the base library. |
| [memcpy.asm](memcpy.asm) | Copies memory. Also right if the two ranges overlap: `memmove` is the same function. |
| **Exceptions** | |
| [exception_objects.cpp](exception_objects.cpp) | Throws. The standard classes of exceptions, and arrays whose elements throw. |
| [frame_handler.cpp](frame_handler.cpp) | Finds the `catch` block and runs it. |
| [frame_jumps.cpp](frame_jumps.cpp) | Changes registers and stack to enter and leave a `catch` block. |
| [try_frames.cpp](try_frames.cpp) | The same for `__try` in C. Also makes room for large local variables. |
| [unwind_notice.asm](unwind_notice.asm) | Tells a debugger where the program goes on when a `catch` or `__finally` block runs. |
| [exception_ends.cpp](exception_ends.cpp) | What happens when nobody catches. |
| **Start, end, threads** | |
| [program_end.cpp](program_end.cpp) | The functions of `atexit`, and fatal errors. |
| [thread_data.cpp](thread_data.cpp) | What each thread has for itself, such as `errno`. Finds the `errno` for an error of the system. |
| [locks.cpp](locks.cpp) | The library's numbered locks. |
| **Texts** | |
| [strings.cpp](strings.cpp) | Copies, compares, searches and cuts texts of bytes. |
| [strchr.asm](strchr.asm) | Looks for a character. |
| [strstr.asm](strstr.asm) | Looks for a text in a text. |
| [compare_ascii.asm](compare_ascii.asm) | Compares two texts and takes A and a for the same. |
| [wide_strings.cpp](wide_strings.cpp) | Copies, compares and searches texts whose characters have 16 bits. |
| [characters.cpp](characters.cpp) | Small and capital letters. From a byte to a character of 16 bits and back. |
| [character_classes.cpp](character_classes.cpp) | What is a letter, a digit, a space? |
| [code_pages.cpp](code_pages.cpp) | Which bytes begin a character of two bytes. In this program none does. |
| **Formatted text** | |
| [print.cpp](print.cpp) | The functions of the `printf` family and `fscanf`. For a text in memory they make a stream without a file. |
| [print_format.cpp](print_format.cpp) | Goes through a format string of bytes, and prints. |
| [print_format_wide.cpp](print_format_wide.cpp) | The same for a format string with characters of 16 bits. |
| [scan_format.cpp](scan_format.cpp) | Goes through a format string of bytes, and reads. |
| [integers_from_text.cpp](integers_from_text.cpp) | `atoi` and its relatives. |
| [float_to_text.cpp](float_to_text.cpp) | From a floating point number to its decimal digits, and which of them are printed. |
| [text_to_float.cpp](text_to_float.cpp) | From decimal digits to a floating point number. |
| [float_80_bits.cpp](float_80_bits.cpp) | A longer form of numbers, for both directions, so that less is lost by rounding. |
| **Files** | |
| [streams.cpp](streams.cpp) | Opens and closes files with a buffer. |
| [stream_data.cpp](stream_data.cpp) | Reads and writes them. |
| [stream_position.cpp](stream_position.cpp) | Their position, and writing what a buffer still holds. |
| [files.cpp](files.cpp) | Files without a buffer. Turns the ends of lines in text files. |
| [file_handles.cpp](file_handles.cpp) | The small numbers by which such files are known. |
| **Numbers** | |
| [long_integers.cpp](long_integers.cpp) | Multiplies, divides and shifts numbers of 64 bits, which the processor cannot do at once. |
| [mul_div.cpp](mul_div.cpp) | Multiplies and divides, with 64 bits in between. |
| [math.cpp](math.cpp) | `floor` and `ceil`. What kind of number is it? |
| [math_x87.cpp](math_x87.cpp) | The calculation of `fmod`, and from floating point to whole numbers. |
| [math_acos.asm](math_acos.asm) | `acos`. |
| [math_asin.asm](math_asin.asm) | `asin`. |
| [math_pow.asm](math_pow.asm) | `pow`. |
| [math_finite.asm](math_finite.asm) | `exp`, `sinh`, `cosh`, `tanh` for ordinary numbers, and what surrounds these four and `fmod`. |
| [math_entries.asm](math_entries.asm) | The entries of these five. |
| [math_dispatch.asm](math_dispatch.asm) | Finds out for the five whether an argument is ordinary, zero, infinite or no number. |
| [math_exits.asm](math_exits.asm) | The way out of `acos`, `asin` and `pow`, with or without an error. |
| [math_errors.cpp](math_errors.cpp) | Reports errors of mathematics. |
| [float_control.cpp](float_control.cpp) | How the floating point unit rounds, and which errors it reports. |
| [random_numbers.cpp](random_numbers.cpp) | `rand` and `srand`. |
| [sort.cpp](sort.cpp) | `qsort`. |
| [time.cpp](time.cpp) | `time`. |
| **For other libraries** | |
| [audio_flags.cpp](audio_flags.cpp) | The sound settings of the console. |
| [row_product.cpp](row_product.cpp) | One sum for the speech codec of [xvoice](../xvoice/README.md). |

## Good to know

- Each thread has its own random numbers. All begin with the same seed, 1, but for the first thread, which begins with 0. So two later
  threads that never call `srand` draw the same ones.
- A function whose name ends in `_lk` leaves the locking of the file or stream to its caller.
- `sprintf` does not check the size of its buffer. `_snprintf` puts a 0 at the end only if there is room.
- What `printf` prints appears nowhere: in this program the standard output has no file.
- Some functions ask for a second heap, for small blocks. There is none here: everything goes to the heap of the base library.
- Much of the mathematics and the frames of exceptions were written by hand in assembly. [in_c/libcmt](../../in_c/libcmt) has nearly all of
  it in C.
- A port has a C library already. It takes from here what shall come out as on the console: the mathematics, the printing and the reading of
  numbers and texts. [docs/NATIVE.md](../../docs/NATIVE.md) builds these for a PC of today, and says what was compared with the original and
  what keeps only half of an address of 64 bits.
- The two interpreters of `printf` take a `double` as two whole numbers from the arguments (`s_double_bits`). This works where a `double` and
  the pair are passed alike. The native 64-bit version fetches a `double`.
