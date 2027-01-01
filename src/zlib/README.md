# zlib: packing data

This library makes data smaller, if it can, and restores it. It is zlib 1.1.4 by Jean-loup Gailly and Mark Adler, unchanged, in `orig/`.
Only [one_call.cpp](one_call.cpp) is new here, with the two functions that the game calls: `compress2` (2cb510) packs a piece of memory, and
`uncompress` (2cb5b0) unpacks it. In the game each has one caller, the functions at 1995a0 and 199740
([halo2-decompiled](https://github.com/kirklandsig/halo2-decompiled) has them). The game packs what it uploads and the state of a running
game for a console that joins, and it unpacks what other consoles and its online service send.

## Start here

1. The head of [one_call.cpp](one_call.cpp) explains the words, and says in one line what each function of zlib in the executable does.
2. `uncompress` ([one_call.cpp](one_call.cpp)) shows how zlib is used: prepare a record, begin, work, end.
3. `inflate_codes` ([orig/infcodes.c](orig/infcodes.c)) is the heart of unpacking, one `case` for each step.

## How it works

Packing uses two ideas. Three or more bytes that were in the data before need not be written again, only how far back they are and how many:
a *match*. And frequent values get short codes, rare ones long codes: a *Huffman code*. The packed data is a *stream*: a header, one or more
blocks, and a checksum.

**A stream is unpacked.**

1. `uncompress` tells zlib where the packed data is, where the result goes, and from which functions it gets its working memory.
2. `inflate` ([orig/inflate.c](orig/inflate.c)) checks the header of two bytes and passes the rest to `inflate_blocks`
   ([orig/infblock.c](orig/infblock.c)). If the header asks for a *dictionary*, data that both sides must have, it stops with `Z_NEED_DICT`;
   the game never packs in that way.
3. In [orig/infblock.c](orig/infblock.c), `TYPE` reads the last-block bit and two bits for the kind. For raw bytes, `LENS` checks the
   length and `STORED` copies the bytes. For fixed codes, `inflate_trees_fixed` supplies the tables.
4. Dynamic codes start at `TABLE`. The block gives the length of each code in bits. A smaller code packs those lengths.
   `inflate_trees_bits` ([orig/inftrees.c](orig/inftrees.c)) builds the table to read them. Then `inflate_trees_dynamic` builds the two
   tables for the block.
5. Fixed and dynamic codes share `inflate_codes` ([orig/infcodes.c](orig/infcodes.c)). A literal gives one byte. For a match, the decoder goes back
   by the given distance and copies forward one byte at a time. It can read a byte it just wrote. A special code ends the block.
   `inflate_fast` ([orig/inffast.c](orig/inffast.c)) does the same more quickly while enough input and output space remain.
6. All of this is written into the *window*, the last 32 KB of the result, where the next matches are looked up. `inflate_flush`
   ([orig/infutil.c](orig/infutil.c)) copies it to the caller and adds it to the checksum.
7. At the end `inflate` compares the checksum with the one in the data. If it differs, the result is `Z_DATA_ERROR`.

**A stream is packed.** `deflate` ([orig/deflate.c](orig/deflate.c)) finds places where the same three bytes may have been before, in a
table by a number calculated from them, and `longest_match` compares the bytes there. The level decides the rest: 0 only copies, 1 to 3 take
what they find (`deflate_fast`), 4 to 9 first look one byte further on for a longer match, unless the first one is long enough
(`deflate_slow`). Above level 0, `_tr_flush_block` ([orig/trees.c](orig/trees.c)) makes codes from how often each value has occurred.
It compares the byte counts for these and the fixed codes. It can store the bytes as they are if they are still in the window and their
count plus four is no larger than the better estimate.

**The room is too small.** Both calls then return `Z_BUF_ERROR`, and so does `uncompress` if the packed data ends too early.

**Working memory.** Both calls get it through three parameters. The game borrows it from its store of textures, 300 KB to pack and 64 KB to
unpack, and gives zlib two functions that hand it out. If `allocate` is null, zlib uses `calloc` (`zcalloc` in
[orig/zutil.c](orig/zutil.c)).

## The files

| File | What it does |
| --- | --- |
| **The entries** | |
| [one_call.cpp](one_call.cpp) | Packs and unpacks in one call, with memory from functions of the caller. |
| **Packing** | |
| [orig/deflate.c](orig/deflate.c) | Finds matches. The level says how long it searches. |
| [orig/deflate.h](orig/deflate.h) | The state of packing. |
| [orig/trees.c](orig/trees.c) | Makes the codes, chooses the kind of each block and writes it. |
| [orig/trees.h](orig/trees.h) | The ready tables of the codes that both sides know, to pack with. |
| **Unpacking** | |
| [orig/inflate.c](orig/inflate.c) | The header, the checksum at the end, and the blocks between them. |
| [orig/infblock.c](orig/infblock.c), [orig/infblock.h](orig/infblock.h) | Kind and codes of each block. |
| [orig/inftrees.c](orig/inftrees.c), [orig/inftrees.h](orig/inftrees.h) | Makes the tables in which codes are looked up. |
| [orig/infcodes.c](orig/infcodes.c), [orig/infcodes.h](orig/infcodes.h) | Turns codes into bytes and matches. |
| [orig/inffast.c](orig/inffast.c), [orig/inffast.h](orig/inffast.h) | The same, faster, away from the ends. |
| [orig/inffixed.h](orig/inffixed.h) | The ready tables of the codes that both sides know, to unpack with. |
| [orig/infutil.c](orig/infutil.c) | Copies the window to the caller. |
| [orig/infutil.h](orig/infutil.h) | The state of unpacking, and the macros that take bits from the input. |
| **Shared** | |
| [orig/adler32.c](orig/adler32.c) | The checksum. |
| [orig/zutil.c](orig/zutil.c), [orig/zutil.h](orig/zutil.h) | Memory if the caller has no functions for it, and the texts of errors. |
| [orig/zlib.h](orig/zlib.h) | What a user of zlib sees, with a description of each call. |
| [orig/zconf.h](orig/zconf.h) | Types and limits for each kind of computer. |
| [orig/README](orig/README) | The authors' description and the license. |
| **Not in the executable** | |
| [orig/compress.c](orig/compress.c) | zlib's own `compress` and `compress2`. The one in `one_call.cpp` has three parameters more. |
| [orig/uncompr.c](orig/uncompr.c) | zlib's own `uncompress`, with the same difference. |

## Good to know

- `*target_length` goes both ways: first the room at the target, then the size of the result. After a failure it is unchanged, but a part of
  the result may be there.
- Compare the result with `Z_OK`. `Z_NEED_DICT` is no success, but it is above 0.
- The result can be longer than the data, if nothing in the data comes twice: header, blocks and checksum need some bytes of their own.
- Another version of zlib can take the place of `orig/`: [one_call.cpp](one_call.cpp) uses only the calls that [orig/zlib.h](orig/zlib.h)
  offers to everybody, and the packed data has the same form in all versions. But look at how much working memory that version takes.
- zlib was linked together with the game, so many of its functions take arguments in registers. The source needs no change for that: the
  marks at the head of `one_call.cpp` do it.
- A port gives nothing but memory. [docs/NATIVE.md](../../docs/NATIVE.md) builds this version for a PC of today and compares it with the original.
