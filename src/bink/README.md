# bink: movies

This library plays the movies of the game, files in the Bink format with a picture and sound tracks. The game opens a movie with
`movie_open` (3e0af0). Then it repeats four calls for each *frame*, a picture with the sound that belongs to it: `movie_decode_frame`
(3e2870), `movie_copy` (3e2830), `movie_next_frame` (3e2e50), and `movie_wait` (3e2330) until that returns 0. `movie_close` (3e2ff0) ends
it. After the last frame the first one follows again: the game has to know when to stop.

## Start here

1. The head of [bink_lib.h](../../include/bink_lib.h) explains the words that all files use.
2. `movie_decode_frame` ([movie.c](movie.c)) takes a frame apart into sound and picture.
3. `plane_decode` ([plane_decoder.c](plane_decoder.c)) puts a part of a picture together. Its `switch` has a case for each way to pack a
   block.
4. `movie_wait` ([movie.c](movie.c)) keeps the time.

## How it works

**A picture, from the file to the surface.** The *surface* is the memory in which the game wants the pixels.

1. `movie_open` reads the header and the table of offsets, which says where each frame begins. It makes room for the last picture and the
   next one, and a *ring*: memory that is filled and emptied in a circle. The ring holds the largest second of the movie. If that is nearly
   the whole file, the file is read at once and there is no ring. At the end `movie_open` gets the first frame and fills the ring,
   unless the flag `k_movie_no_fill` is set.
2. From then on a helper thread fills the ring ahead of time. `reader_get_urgency` ([movie.c](movie.c)) says how much a movie needs that,
   and `movie_file_read_ahead` ([movie_file.c](movie_file.c)) reads the next part.
3. `movie_next_frame` takes the data of the next frame out of the ring (`movie_file_read_frame` in [movie_file.c](movie_file.c)). What is
   not there yet it reads from the file itself. That is where a movie stutters if the disc is slow.
4. `movie_decode_frame` comes to the sound tracks first and decodes the one that plays. Then it calls `picture_decode`
   ([picture_decoder.c](picture_decoder.c)).
5. A picture is stored as *planes*: one for the brightness, two for the colors with half the width and height, and one for transparency if
   the file has it. The transparency is decoded first, then the brightness. `plane_decode` builds each from blocks of 8x8 pixels.
6. A block can stay as it was, be copied from another place of the last picture, or have one color or a pattern of two, for example. Or it
   comes as a cosine transform, which describes the block as a sum of waves: `block_read_coefficients` ([block_reader.c](block_reader.c))
   reads all numbers but the first, which comes from a list, and `block_transform` ([transform.c](transform.c)) turns them into pixels.
7. `plane_decode` also marks in a *mask* which squares of 16x16 pixels have a block that did not just stay as it was.
8. `movie_copy` turns brightness and colors into the pixels of the surface. `convert_blocks` ([convert.c](convert.c)) copies only the marked
   squares, and the edges that whole squares do not cover. If less than a quarter of the squares stayed the same, `convert_picture` copies
   all. For a gray picture their number is an estimate, a quarter of the unchanged blocks.
9. `movie_wait` returns 1 as long as the next frame is not due, and reads ahead meanwhile.

**The sound of a frame.** A file can have several sound tracks. `choose_tracks` ([movie.c](movie.c)) takes the one with the id 0; the code
for another choice is there, but no function that would make it. `track_decoder_decode` ([track_decoder.c](track_decoder.c)) turns each
packed block of a track back into samples and blends its start with the end of the one before. The samples go into a ring of the track.
`movie_feed_sounds` ([movie.c](movie.c)) moves them into a sound buffer of the [sound library](../dsound/README.md) that plays without end;
a second helper thread calls it, and so does the player at many places.

**Keeping step.** The clock leads, not the sound: the frame rate and the number of frames since the clock was started say when the next one
is due. Nothing compares the picture with the sound itself. All of this is in [movie.c](movie.c).

- The disc was slow: `movie_next_frame` has waited for it, while the sound went on from what was decoded before. If the frame comes more than
  two frames late, `movie_wait` allows the picture to stay behind (`delay`) and takes that back in steps: the next frames follow each other a
  little faster, for about a second. For a delay of up to half a second no picture is left out.
- Decoding is slow: if the next frame was due more than two frames ago, beyond that `delay`, `movie_copy_part` leaves the picture out. After
  three such pictures the next late one is copied all the same.
- The sound has run dry: `movie_next_frame` turns it off, fills the ring of the file to nine tenths, turns the sound on again and starts the
  clock over. Meanwhile the last picture stands still.

**A pause.** `movie_pause` (3e2530) stops the sound buffer of the track, and `movie_wait` returns 1 until the movie goes on. Then the clock
starts over. In this executable only `movie_close` calls it. A call that jumps to another frame is not there at all.

## The files

| File | What it does |
| --- | --- |
| **The player** | |
| [movie.c](movie.c) | All that the game calls. Decides when a frame is due, and which one is left out. |
| [clock.c](clock.c) | The time in milliseconds. Corrects a fast counter by a slow one. |
| [worker.c](worker.c) | The two helper threads. Each runs the most urgent job that nobody else has locked, then asks again. |
| [movie_file.c](movie_file.c) | Reads the file, ahead into the ring or directly. |
| [memory.c](memory.c) | Takes memory from the game's functions, or from `malloc`. |
| [memory_reserve.c](memory_reserve.c) | Joins several blocks into one, so that one call frees all. |
| **The picture** | |
| [picture_decoder.c](picture_decoder.c) | Decodes the planes of a picture in their order. |
| [plane_decoder.c](plane_decoder.c) | Builds a plane from its blocks. |
| [lists.c](lists.c) | Reads the nine lists (block types, colors, motion and others) from which the blocks take their values. |
| [block_reader.c](block_reader.c) | Reads the packed numbers of one block. |
| [transform.c](transform.c) | Turns the cosine transform of a block back into pixels. |
| **The sound** | |
| [track_decoder.c](track_decoder.c) | Decodes a sound track, block by block. |
| [fft.c](fft.c) | Names the parts of the public Fourier transform that it includes from `orig/`. |
| [orig/fftsg.c](orig/fftsg.c) | That transform, by Takuya Ooura. |
| [orig/fft_static.h](orig/fft_static.h) | Declares its functions as local to one file, but for the two that the decoder calls. |
| [orig/fft_readme.txt](orig/fft_readme.txt) | Its author's description. |
| [sound_output.c](sound_output.c) | A sound buffer of 600 ms for each track, and how much new sound fits into it. |
| **The copy to a surface** | |
| [convert.c](convert.c) | Copies a picture or its changed squares. Chooses the converter, a function that turns rows into pixels. |
| [convert_tables.c](convert_tables.c) | Tables of what brightness and colors add to red, green and blue, and where these lie in a pixel of each format. |
| [convert_body.h](convert_body.h) | The common source of the converters in C. Each format of red, green and blue below fills it in. |
| [convert_end.h](convert_end.h) | Forgets one format before the next one follows. |
| [convert_all.c](convert_all.c) | Compiles all of them as one source. Nothing to read. |
| [convert_rgb32.c](convert_rgb32.c) | 32 bits for a pixel. |
| [convert_rgba32.c](convert_rgba32.c) | 32 bits with transparency. |
| [convert_rgb16.c](convert_rgb16.c) | 16 bits without transparency. |
| [convert_rgba4444.c](convert_rgba4444.c) | 4 bits for each of transparency, red, green and blue. |
| [convert_rgba5551.c](convert_rgba5551.c) | One bit of transparency, 5 bits for each color. |
| [convert_yuy2.c](convert_yuy2.c) | YUY2: brightness for each pixel, colors for each pair. Has loops of its own, because nothing is calculated. |
| **The same with MMX** (eight bytes at once) | |
| [convert_mmx.inc](convert_mmx.inc) | Registers for all formats, and the arithmetic of the colors for red, green and blue. |
| [convert_mmx16.inc](convert_mmx16.inc) | Packing the result into 16 bits. |
| [convert_mmx32.inc](convert_mmx32.inc) | Packing the result into 32 bits. |
| [convert_rgb32_mmx.asm](convert_rgb32_mmx.asm) | 32 bits without transparency. |
| [convert_rgba32_mmx.asm](convert_rgba32_mmx.asm) | 32 bits with transparency. |
| [convert_rgb16_mmx.asm](convert_rgb16_mmx.asm) | 16 bits without transparency. |
| [convert_rgba4444_mmx.asm](convert_rgba4444_mmx.asm) | 4 bits for each of transparency, red, green and blue. |
| [convert_rgba5551_mmx.asm](convert_rgba5551_mmx.asm) | One bit of transparency, 5 bits for each color. |
| [convert_yuy2_mmx.asm](convert_yuy2_mmx.asm) | YUY2, which only needs the bytes in another order. |
| [convert_shared16_mmx.asm](convert_shared16_mmx.asm) | Gray pictures and pictures of double width, for all formats of 16 bits. They lose the transparency. |
| [convert_shared32_mmx.asm](convert_shared32_mmx.asm) | The same for both formats of 32 bits. |
| [mmx.c](mmx.c) | Asks the processor whether it has MMX. |

## Good to know

- Two threads must not open movies at the same time. The settings for the next movie and the list of reserved memory are shared.
- `movie_copy` may skip unchanged squares only if the surface still holds the last picture. The flag `k_movie_copy_all` copies all of a
  picture, and `k_movie_no_skip` copies late pictures too.
- Late pictures are only left out in a movie with a sound track. In any other the clock starts over, and the movie takes longer.
- In the formats of 16 bits the converters in C for pictures with colors take the brightness as 0, because nothing fills their table. The
  edges that they write are black but for what the colors add, as in the original. Gray pictures have a table of their own, which is filled.
- Two choices are made by measuring with the processor's cycle counter: how the height is doubled (`choose_height`), and where in a row the
  MMX converter begins (`compare_starts`), both in [convert.c](convert.c).
- The MMX converters were written by hand in assembly. [in_c/bink](../../in_c/bink) has all of them in C.
- A port finds the ties to the console in five files: the file in [movie_file.c](movie_file.c), threads and locks in [worker.c](worker.c),
  the fast counter in [clock.c](clock.c), the memory in [memory.c](memory.c), and the sound buffer in [sound_output.c](sound_output.c).
  For the last two the game can give functions of its own: `movie_set_memory_functions` and `movie_set_sound_system`. The rest is
  calculation, some of it in assembly for this processor. [docs/NATIVE.md](../../docs/NATIVE.md) builds all but the sound buffer for a PC of
  today, and says what was compared with the original.
- A port also has to know: a film in memory must be followed by four bytes that can be read, because the reader of the lists looks at the next
  word before it knows whether it needs it. And where the place of a picture on the surface is no multiple of four pixels, the cycle counter
  decides how many pixels the converters in C write at its left edge. These make them darker than the MMX converters do, so two runs of one
  film can differ there.
- [sound_output.c](sound_output.c) plays through the sound library; [NATIVE_SOUND.md](../../docs/NATIVE_SOUND.md) says how both run on a PC of today.
