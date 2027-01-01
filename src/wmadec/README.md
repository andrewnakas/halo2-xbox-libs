# wmadec: music

This library decodes music in the format Windows Media Audio (WMA), versions 1 and 2. The game makes a decoder with
`WmaCreateInMemoryDecoderEx` (387e31) and gives it a callback, a function of the game that hands over parts of the file. Then the game asks
the object for samples (`c_audio_file::add_packet`), one buffer after the other, and plays them with the [sound library](../dsound/README.md).

## Start here

1. The head of [wmadec_lib.h](../../include/wmadec_lib.h) explains how the sound is stored, and the words that all files use.
2. `audio_file_decode` ([audio_file.cpp](audio_file.cpp)) fills a buffer of the game. `c_audio_file::open` gets everything ready before
   that.
3. `superframe_decode_block` ([decoder.c](decoder.c)) has the order of superframes, frames and blocks.
4. `block_decode` ([decoder.c](decoder.c)) has the steps for one block.

## How it works

**A second of music, from the file to samples.** At 44,100 samples a second that is about 22 *frames* of 2,048 samples. A frame is one
*block*, or is cut into smaller ones.

1. `asf_open` ([asf_stream.c](asf_stream.c)) reads the header of the file once: sample rate, channels, size of the packets. The file has the
   form ASF, a public format that can carry several streams. `asf_open` rejects unknown protection. `c_audio_file::restart` rejects DRM.
2. `audio_file_decode` takes the samples that are left of the last block. If it needs more it calls `asf_decode_block`, which asks the
   decoder for the next one.
3. The decoder fetches its data itself. `bits_fetch` ([bit_reader.c](bit_reader.c)) calls `asf_feed_decoder`, which takes the audio out of
   the packets piece by piece. `asf_next_payload` leaves the parts of other streams aside.
4. `superframe_begin` ([decoder.c](decoder.c)) looks at the number of the *superframe*, the unit in which the data comes, if the stream has
   such numbers. If one is missing, the decoder clears the overlap and drops one block's worth of samples.
5. `block_read_header` ([block_header.c](block_header.c)) reads how large the block is, how loud, and where its *weights* come from, the
   factors for step 7. Without band exponents, ten numbers describe new weights for a coded channel. `filter_from_indices`
   ([filter.c](filter.c)) makes a filter of these, and `filter_to_weights` ([filter_weights.c](filter_weights.c)) calculates the weights.
6. `block_read_values` ([values.c](values.c)) reads whole numbers in codes of different length, short ones for frequent values. Each number
   belongs to a *line*, one frequency of the block.
7. The numbers are multiplied by the weights: `channel_make_spectrum` ([spectrum.c](spectrum.c)), or for filter weights
   `codec_dequantize_low_rate` ([audio_decoder.c](../dsound/audio_decoder.c)). A stream with a weight for each band and without added noise
   has a shorter way for steps 6 and 7: `channel_read_spectrum` ([values.c](values.c)) does both at once. Before the sound was packed it was
   divided by the weights and rounded, so that the ear hears as little as possible of the error.
8. Both block decoders restore left and right from a coded half sum and half difference by adding and subtracting them.
9. `inverse_transform` ([transform.c](transform.c)) turns the lines back into samples. The method is the MDCT, a cosine transform in which
   each block overlaps with its neighbors.
10. `block_finish` ([output.c](output.c)) finds which samples are ready, and `codec_take_samples` writes them for the game. At the start,
    `codec_drop_first_samples` drops as many samples as the first block has. It drops two frames instead if the block has its own
    weights and every channel is coded but none has values.

**The seam between two blocks.** One block alone does not give the right samples where it overlaps with a neighbor. Only the sum of both does,
the old one fading out while the new one fades in; so the end of a block is heard only when the next one is there.

1. `block_read_header` ([block_header.c](block_header.c)) finds how long the overlap is: as long as the smaller one of the two blocks. In the
   larger one it lies in the middle of the half that is turned to the neighbor. What is not in it comes from one block alone.
2. Before the next block is decoded into the same memory, `superframe_decode_block` ([decoder.c](decoder.c)) calls `channel_save_overlap`
   ([output.c](output.c)). That multiplies the end of the block by the falling *window*, a quarter of a sine wave, and keeps it.
3. `channel_write_samples` ([output.c](output.c)) multiplies the beginning of the next block by the rising window and adds what was kept.
   Only this sum is cut to 16 bits. [output_fast.c](output_fast.c) works in groups of 16 in the overlap. A remainder can go to `write_samples`.

**Going to another time.** `c_audio_file::seek` calls `asf_seek` ([asf_stream.c](asf_stream.c)), which estimates the packet from the average
duration. It adds one if the index is a positive multiple of 16. It returns the first payload's time less preroll, or the stream duration if it
cannot get that time. After the reset, streams with numbered superframes drop a block's worth of samples. The game never does this.

**Memory.** `XMemAlloc` supplies the file object. The parser and codec use `malloc` at open time.
`codec_allocate` ([codec_setup.c](codec_setup.c)) shows how much for which size of a frame. Decoding allocates nothing.

## The files

| File | What it does |
| --- | --- |
| **The file** | |
| [audio_file.cpp](audio_file.cpp) | The object that the game holds. Fills its buffers with samples, and goes to another time of the music. |
| [asf_header.c](asf_header.c) | Reads the header of the file: format, times, texts, protection. |
| [asf_packet.c](asf_packet.c) | Reads the headers inside the file. Flags say how many bytes a field has, and which fields are there. |
| [asf_stream.c](asf_stream.c) | Decides what comes next: a packet, a piece of audio, a superframe or a block. |
| **The decoder** | |
| [decoder.c](decoder.c) | The order of the work: superframes, frames, blocks, and the steps of a block. Makes left and right from sum and difference. |
| [codec_setup.c](codec_setup.c) | Chooses sizes, bands and functions for the format of a stream, and allocates the memory for them. |
| [codec_create.c](codec_create.c) | Makes and frees the decoder, and divides its memory among the channels. |
| **Reading a block** | |
| [bit_reader.c](bit_reader.c) | Reads bits, fetches new data, looks up codes. |
| [block_header.c](block_header.c) | Size, loudness, weights, and which channels are there. |
| [values.c](values.c) | The whole numbers of the block. |
| **From numbers to a spectrum** | |
| [spectrum.c](spectrum.c) | Multiplies the numbers by their weights, and puts noise where the encoder has saved bits. |
| [filter.c](filter.c) | Turns ten numbers of a channel into a filter when the stream uses no band exponents. |
| [filter_weights.c](filter_weights.c) | Calculates the weight of each line from that filter. |
| **From a spectrum to samples** | |
| [transform.c](transform.c) | The inverse MDCT, with a Fourier transform inside. |
| [output.c](output.c) | Which samples are heard, and how neighboring blocks overlap. |
| [output_fast.c](output_fast.c) | Fast output for one channel and, with SSE, for two. In the overlap it takes 16 samples per channel at a time. |

## Good to know

- The work is done in the thread that calls. A call for samples works until the buffer is full, the music ends or an error comes.
- If data runs out inside a block, the call can retry while packets remain. Halo sets `yield_period` to 1, so the decoder calls
  `SwitchToThread` before each block attempt. If `asf_decode_block` returns `k_asf_wait`, `audio_file_decode` sets the packet status to
  `E_FAIL` if the caller supplied a status word.
- Nearly every step of reading can stop where the data runs out and go on there. That is why these functions are state machines whose cases
  fall through.
- The game counts bytes, the decoder samples of one channel. A sample has 16 bits, and with two channels left and right alternate.
- Another decoder can take the place of this one: the game calls only `WmaCreateInMemoryDecoderEx`, and `add_packet` and `release` of the
  object ([audio_file.cpp](audio_file.cpp)). Halo releases the decoder on a short read, even after an error.
- The code for files on the disk and for a queue of packets is there, but the functions that would start it are not.
- Two functions of this decoder stand in the sound library, in [audio_decoder.c](../dsound/audio_decoder.c): the one of step 7, and the
  choice of the window for a seam.
- One Fourier transform and one output function are assembly. [in_c/wmadec](../../in_c/wmadec) has them in C.
- [docs/NATIVE.md](../../docs/NATIVE.md) builds the decoder for a PC of today, also with addresses of 64 bits, and says what a port has to give and what was
  compared.
