# bink: movies

Halo opens a Bink movie with `movie_open` (3e0af0). For each *frame*, `movie_decode_frame` (3e2870) decodes sound and picture.
`movie_next_frame` (3e2e50) fetches the next frame before `movie_copy` (3e2830) copies the picture just decoded. Halo checks timing
separately with `movie_wait` (3e2330). The first frame follows the last, so the game decides when to stop and call `movie_close` (3e2ff0).

## Start here

1. The head of [bink_lib.h](../../include/bink_lib.h) explains the words that all files use.
2. `movie_decode_frame` ([movie.c](movie.c)) takes a frame apart into sound and picture.
3. `plane_decode` ([plane_decoder.c](plane_decoder.c)) puts a part of a picture together. Its `switch` has a case for each way to pack a
   block.
4. `movie_wait` ([movie.c](movie.c)) keeps the time.

## How it works

**A picture, from the file to the screen.** The *surface* holds the pixels. In Halo it belongs to a texture.

1. `movie_open` reads the header and frame offsets and reserves space for decoded pictures. It normally reads packed frames through a
   *ring*, a buffer filled and emptied in a circle. The default size estimates the most bytes in one second. The search omits the
   last possible one-second span. It preloads all frames if asked or if the rounded size reaches `header.size * 9 / 10`.
   The header count leaves out the first eight bytes.
2. `movie_open` always requests frame 1 before the optional ring fill. `k_movie_no_fill` skips the fill loop. For streamed input,
   `k_movie_no_reader` separately disables the thread that reads ahead. It uses `reader_get_urgency` ([movie.c](movie.c)) to choose a
   movie and `movie_file_read_ahead` ([movie_file.c](movie_file.c)) to read the next part.
3. `movie_decode_frame` decodes the playing sound tracks. Then it calls `picture_decode` ([picture_decoder.c](picture_decoder.c)).
4. Each part of the picture is a *plane*. If the file has transparency, the decoder reads it first when requested and skips it otherwise.
   Next come brightness and, for a color picture, two color planes of half the width and height.
5. `plane_decode` builds each plane from blocks of 8x8 pixels.
6. A block can stay as it was, be copied from another place of the last picture, or have one color or a pattern of two, for example. Or it
   comes as a cosine transform, which describes the block as a sum of waves: `block_read_coefficients` ([block_reader.c](block_reader.c))
   reads all numbers but the first, which comes from a list, and `block_transform` ([transform.c](transform.c)) turns them into pixels.
7. `plane_decode` also marks in a *mask* which squares of 16x16 pixels have a block that did not just stay as it was.
8. `movie_next_frame` fetches the next packed frame. For streamed input, `movie_file_read_frame` ([movie_file.c](movie_file.c)) reads
   any bytes missing from the ring directly from disk. The decoded picture stays in `pictures[shown]`.
9. Halo locks the texture. If it gets a pointer, it calls `movie_copy` with `k_movie_copy_all` to convert the whole picture to pixels. The game
   draws the texture with [bink_render_movie_quad](https://github.com/kirklandsig/halo2-decompiled/blob/main/src/rendering/bink_frame_display.cpp).
   Without that flag, `convert_blocks` ([convert.c](convert.c)) copies marked squares and edges if the unchanged count reaches a quarter of the
   mask size, rounded down. Otherwise `convert_picture` copies all. For gray pictures the count is an estimate.

**The sound of a frame.** A file can have several sound tracks. `choose_tracks` ([movie.c](movie.c)) takes the one with the id 0; the code
for another choice is there, but no function that would make it. `track_decoder_decode` ([track_decoder.c](track_decoder.c)) turns each
packed block of a track back into samples and blends its start with the end of the one before. The samples go into a ring of the track.
`movie_feed_sounds` ([movie.c](movie.c)) moves them into a sound buffer of the [sound library](../dsound/README.md) that plays without end;
the player calls it at many places. A helper thread also calls it unless the first playing track sets `no_feeder`.

**Keeping step.** The frame rate and the number of decoded frames tell the player when the next frame is due. Until then,
`movie_wait` returns 1. For streamed input it tries to read ahead. Both timing checks are in [movie.c](movie.c).

- `movie_wait` subtracts the current allowance (`delay`) before checking whether the next frame is over two frames late. If so, it
  restarts the clock if no track plays. With sound, it replaces the allowance with the remaining lateness. Each time a frame is due
  it subtracts a whole number of milliseconds from the allowance. At 60 frames per second, a 40 ms delay gives a step of zero.
- With sound, `movie_copy_part` can skip a picture if the next frame is over two frames late after subtracting the allowance.
  It copies the fourth late picture. A picture due but at most two frames late resets the count.
- If a track runs dry from frame 2 through its `ending_frame`, `movie_next_frame` turns sound off. It tries to fill the file ring to
  90%, resets the clock and turns sound back on.

**A pause.** `movie_pause` (3e2530) stops the sound buffer of the track, and `movie_wait` returns 1 unless there is an error.
The clock restarts on resuming. Only `movie_close` calls `movie_pause` here. A call that jumps to another frame is not there at all.

## The files

| File | What it does |
| --- | --- |
| **The player** | |
| [movie.c](movie.c) | Opening, playing and closing a movie. Decides when a frame is due, and which one is left out. |
| [clock.c](clock.c) | The time in milliseconds. Corrects a fast counter by a slow one. |
| [worker.c](worker.c) | The two helper threads. Each runs the first job it can lock among the 16 most urgent, then asks again. |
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
| [sound_output.c](sound_output.c) | A sound buffer for 600 ms per track, rounded up to a multiple of 1,024 bytes, and how much new sound fits into it. |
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
| [convert_shared16_mmx.asm](convert_shared16_mmx.asm) | Gray pictures and pictures of double width, for all 16-bit RGB formats. They lose the transparency. |
| [convert_shared32_mmx.asm](convert_shared32_mmx.asm) | The same for both formats of 32 bits. |
| [mmx.c](mmx.c) | Asks the processor whether it has MMX. |

## Good to know

- Two threads must not open movies at the same time. The settings for the next movie and the list of reserved memory are shared.
- `movie_copy` may skip unchanged squares only if the surface still holds the last picture. `k_movie_copy_all` selects the whole picture
  for a copy. It can still be skipped for lateness unless `k_movie_no_skip` is set.
- Late pictures are only left out in a movie with a playing track. Without one the clock starts over, and the movie takes longer.
- In the 16-bit RGB formats the converters in C for pictures with colors take the brightness as 0, because nothing fills their table. The
  edges that they write are black but for what the colors add, as in the original. Gray pictures have a table of their own, which is filled.
- With the processor's cycle counter the player can time how to double the height (`choose_height`) and where in a row the MMX
  converter begins (`compare_starts`), both in [convert.c](convert.c).
- The MMX converters were written by hand in assembly. [in_c/bink](../../in_c/bink) has all of them in C.
- A port finds the ties to the console in five files: the file in [movie_file.c](movie_file.c), threads and locks in [worker.c](worker.c),
  the fast counter in [clock.c](clock.c), the memory in [memory.c](memory.c), and the sound buffer in [sound_output.c](sound_output.c).
  For the last two the game can give functions of its own: `movie_set_memory_functions` and `movie_set_sound_system`. The rest is
  calculation, some of it in assembly for this processor. [docs/NATIVE.md](../../docs/NATIVE.md) builds all but the sound buffer for a PC of
  today, and says what was compared with the original.
- A port also has to know: a film in memory must be followed by four bytes that can be read, because the reader of the lists looks at the
  next word before it knows whether it needs it. When the two starting points differ, the player can time them to choose how many pixels
  the converters in C write at the left edge. Without the counter it favors surface alignment. The 16-bit RGB converters in C can make
  them darker, so two runs of one film can differ there.
- [sound_output.c](sound_output.c) plays through the sound library; [NATIVE_SOUND.md](../../docs/NATIVE_SOUND.md) says how both run on a PC of today.
