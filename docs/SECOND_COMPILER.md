# A second compiler reads the source

The sources are written for the compiler of 2003, because only that one gives the bytes of the original. It accepts nearly everything and says
little. clang reads the same files, is strict, and warns. So it finds what the bytes cannot show: a declaration that does not fit its
function, a result that is only by chance in the right register, two files that disagree about a type.

```
python docs/check_second_compiler.py                  # the C and C++ files in src/*/: what does not go through, and the warnings by kind
python docs/check_second_compiler.py --show new       # each warning that the list below does not have
python docs/check_second_compiler.py --between        # functions and variables with C names that two files declare differently
```

It needs Python 3 and clang; with clang 18.1.3 all files go through. Another version may count some kinds differently. Neither the executable nor
the old compiler nor its headers are needed: [second_compiler/](second_compiler) has stand-ins, a few lines of our own for each standard header.

**What stays** is in [second_compiler/left_on_purpose.tsv](second_compiler/left_on_purpose.tsv), with the number of places and the reason: faults of
the original, which [AS_IN_THE_ORIGINAL.md](AS_IN_THE_ORIGINAL.md) has, too; forms that the bytes need; and what is only a matter of style. The
program ends with 1 for an unlisted finding. On a full run it also checks the count of each row and ends with 1 for any difference. Then mend the place, or look at it and change the list.

## What it does not prove

- **That the bytes are right.** `./xl all` does that. After a change both have to agree.
- **That the files fit together.** `--between` compares names of C only, including sizes of results and arguments and the calling
  convention. For variables it compares sizes and distinguishes arrays, but ignores their first dimension. `docs/wholelink.py` links the libraries, and lists the names that are asked for in one form and
  defined in another.
- **That the code works elsewhere.** clang reads it as code for the same processor and the same old system. Addresses are kept in numbers of
  32 bits, and there is inline assembly; [IN_C.md](IN_C.md) has that part in C. [NATIVE.md](NATIVE.md) shows which libraries and parts of libraries build
  and how the tests compare them with the original.

It reads `.c` and `.cpp` files directly in each library folder, except names beginning with `w_` or `zz_`. The files in `orig/` are not separate inputs.
It leaves out `.asm` files and `in_c/`, whose tests have compilers of their own.

## For ports

- Many functions of the network and the online library begin with `if (this == 0)`: the library is not started. A compiler of today can take the
  test out, unless it is told not to. [NATIVE.md](NATIVE.md#how-it-is-built) has the option for that and the others that the sources need.
- `s_packet::set_ports` and `c_stack::sockets_drop_address` are declared twice, because the callers' bytes need it, but have one body. The second
  form needs a body that calls the first. `post_filter_block` gets one argument more than it has; leave that out.
- Compile each library by itself. Two libraries may use one name for different records, such as `c_client` and `s_request`.
