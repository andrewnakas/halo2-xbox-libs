// The WMA audio decoder: plays streams of version 1 and 2 of the codec, whose files have the public ASF format. The game makes
// a decoder with WmaCreateInMemoryDecoder (audio_file.cpp). From there the work goes down in three layers, each with its record:
//   c_audio_file  fills the caller's buffers with samples (audio_file.cpp)
//   s_stream      finds the audio in the file: its header, packets and payloads (asf_*.c)
//   s_decoder     decodes it (decoder.c); what belongs to the format and to the current block stands in s_codec and s_channel
// How a block is decoded: block_decode in decoder.c has all steps in order.
//
// Words that all comments use:
//   a packet       the unit of the file; it has payloads of one or several streams
//   a superframe   what the decoder gets at once (block_size bytes in the WAVE format). In most streams it has a head and several
//                  frames, and a frame may go on in the next superframe
//   a frame        512, 1,024 or 2,048 samples of each channel, rarely more
//   a block        a part of a frame that is transformed at once: the whole frame, a half, a quarter ... It overlaps its neighbors
//   a line         one value of a block's spectrum, a frequency
//   a band         neighboring lines that share a weight
//   a weight       what the values of a line or a band are multiplied with
//   an exponent    the weight of a band, in steps of 1.25 dB: 10 ^ (exponent / 16)
//   a filter       ten numbers whose filter gives the weights of all lines: streams for low bit rates have it in place of exponents
//   noise          takes the place of values that were left out to save bits
//   a run          the number of zeros before a value that is not zero; a level is the size of that value
#pragma once
#ifndef __cplusplus
#define inline __inline
#endif
#include "xl.h"
#include "layout_checks.h"

#ifdef __cplusplus
extern "C" {
#endif

void *__cdecl memcpy(void *, const void *, unsigned int);
void *__cdecl memset(void *, int, unsigned int);
int __cdecl memcmp(const void *, const void *, unsigned int);
void *__cdecl malloc(unsigned int);
void __cdecl free(void *);

// ---- results of functions (public names of Windows)

#define E_PENDING             0x8000000a
#define E_FAIL                0x80004005
#define E_OUTOFMEMORY         0x8007000e
#define E_INVALIDARG          0x80070057

// ---- results of the decoder; its functions also return the ones above and 0

#define k_decoder_unsupported     0x80040000    // a format that it does not know
#define k_decoder_superframe_lost 0x80040001    // the number of a superframe does not follow the last one
#define k_decoder_bad_data        0x80040002    // the stream says something impossible
#define k_decoder_no_data         0x80040004    // the data has run out; the same call can go on later
#define k_data_new_superframe     3             // of the reader: the data begins a superframe
#define k_superframe_done         4             // the last block of the superframe has been decoded

// Rounds to the nearest integer.
static __forceinline long round_float(float x)
{
	__int64 result;
	__asm
	{
		fld x
		fistp dword ptr result
		mov eax, dword ptr result
	}
}

#define TIMES_16(x) x x x x x x x x x x x x x x x x
#define MIN(a, b) ((a) < (b) ? (a) : (b))

// The number of the highest bit of `value`: the logarithm to the base 2, without the fraction.
#define GET_LOG(log, value) for (log = 0; (dword)(value) >> log > 1; log++)

typedef struct s_overlapped
{
	dword internal;
	dword internal_high;
	dword offset;
	dword offset_high;
	void *event;
} s_overlapped;
CHECK_SIZE(s_overlapped, 0x14);

dword __stdcall SetFilePointer(void *file, long distance, long *distance_high, dword method);
int __stdcall ReadFile(void *file, void *buffer, dword size, dword *read, s_overlapped *overlapped);
int __stdcall GetOverlappedResult(void *file, s_overlapped *overlapped, dword *transferred, int wait);
dword __stdcall GetFileSize(void *file, dword *size_high);
int __stdcall CloseHandle(void *handle);
dword __stdcall GetLastError(void);
dword __stdcall WaitForSingleObject(void *handle, dword time);
int __stdcall SwitchToThread(void);
int __stdcall SetEvent(void *event);
void __stdcall Sleep(dword time);                             // ms
// @symbol _XMemAlloc@8 0x12280
// @symbol ?XMemAlloc@@YGPAXKK@Z 0x12280
void *__stdcall XMemAlloc(dword size, dword tag);           // both are the game's
// @symbol _XMemFree@8 0x122c0
// @symbol ?XMemFree@@YGXPAXK@Z 0x122c0
void __stdcall XMemFree(void *memory, dword tag);

// ---- the parser of the file. Its functions return one of these

#define k_asf_failed          1     // also: no memory for the parser, or a form that is not supported
#define k_asf_bad_argument    2
#define k_asf_read_failed     3
#define k_asf_bad_header      4     // also: a packet with a bad head
#define k_asf_no_memory       5
#define k_asf_end             6     // no more packets; also: a payload that does not fit into its packet
#define k_asf_unsupported     7     // also: a size in the header that is too large
#define k_asf_bad_protection  0xc
#define k_asf_protected       0xe
#define k_asf_bad_state       0x11
#define k_asf_wait            0x12  // the packet is not there yet

// what the file object keeps of the stream's header (asf_get_info)
typedef struct s_stream_info
{
	dword version;               // 0x0: 1 or 2
	dword rate_index;            // 0x4: 0 = 48000 ... 6 = 8000 samples per second
	dword channels;              // 0x8
	dword duration;              // 0xc: ms
	dword packet_size;           // 0x10
	dword first_packet;          // 0x14
	dword last_packet;           // 0x18
	dword is_protected;          // 0x1c
	dword extra_size;            // 0x20
	dword bit_rate;              // 0x24: bits per second
} s_stream_info;
CHECK_SIZE(s_stream_info, 0x28);

typedef struct s_stream s_stream;
typedef struct s_decoder s_decoder;
typedef struct s_codec s_codec;
typedef struct s_channel s_channel;

typedef struct s_decoder_handle { s_decoder *decoder; } s_decoder_handle;
CHECK_SIZE(s_decoder_handle, 0x4);

#pragma pack(push, 2)
typedef struct s_attribute       // 0xe bytes: a name with a value
{
	short name_size;             // bytes
	word *name;                  // 0x2
	short type;                  // 0x6
	short value_size;            // 0x8: bytes
	byte *value;                 // 0xa
} s_attribute;
CHECK_SIZE(s_attribute, 0xe);

typedef struct s_attribute_list  // 0x6 bytes
{
	short count;
	s_attribute *items;          // 0x2
} s_attribute_list;
CHECK_SIZE(s_attribute_list, 0x6);

typedef struct s_texts           // the five texts of the content description, sizes in bytes
{
	short title_size;
	short author_size;
	short copyright_size;
	short description_size;
	short rating_size;
	byte *title;                 // 0xa
	byte *author;                // 0xe
	byte *copyright;             // 0x12
	byte *description;           // 0x16
	byte *rating;                // 0x1a
} s_texts;
CHECK_SIZE(s_texts, 0x1e);
#pragma pack(pop)

typedef struct s_packet_header   // 0x48 bytes, at 0xdc of the stream (asf_read_packet_header)
{
	dword has_opaque_data;       // 0xdc
	dword parse_offset;          // 0xe0: how far the packet has been read; later the next payload
	dword has_correction;        // 0xe4: data for error correction comes first
	byte correction_size;        // 0xe8
	byte packet_length_type;     // 0xe9: this and the other types: 0 = the field is missing, 1 = a byte, 2 = a word, 3 = a dword
	word unknown_ea;
	dword flags_offset;          // 0xec
	byte padding_type;           // 0xf0
	byte sequence_type;          // 0xf1
	word unknown_f2;
	dword has_many_payloads;     // 0xf4
	byte offset_size;            // 0xf8: bytes of the field for object_offset
	byte offset_type;            // 0xf9
	word unknown_fa;
	dword length_offset;         // 0xfc
	dword packet_length;         // 0x100: 0 = packet_size of the stream
	dword sequence_offset;       // 0x104
	dword sequence;              // 0x108
	dword padding_offset;        // 0x10c
	dword padding;               // 0x110: unused bytes at the end. This, packet_length and sequence keep their old value if the
	                             //        packet does not have the field
	dword send_time;             // 0x114: ms
	word send_duration;          // 0x118: ms
	byte payload_length_type;    // 0x11a
	byte payload_length_size;    // 0x11b
	dword payload_flags_offset;  // 0x11c
	dword payload_count;         // 0x120
} s_packet_header;
CHECK_SIZE(s_packet_header, 0x48);

typedef struct s_payload_header  // 0x24 bytes, at 0x124 of the stream (asf_read_payload_header)
{
	word payload_offset;         // 0x124: in the packet
	word payload_header_size;    // 0x126: when the head has been read: with the data
	byte payload_stream;         // 0x128: number of the stream
	byte object_number;          // 0x129
	word unknown_12a;
	dword object_offset;         // 0x12c: of the payload in its object
	dword object_size;           // 0x130
	dword object_time;           // 0x134: when the object is played, ms
	byte replicated_size;        // 0x138: 1 = the payload is compressed
	byte unknown_139;
	word payload_size;           // 0x13a: of the data
	word sub_payload_used;       // 0x13c: bytes of the small payloads so far, with their size bytes
	word sub_payload_total;      // 0x13e: bytes of all of them
	byte sub_payload_state;      // 0x140: e_sub
	byte is_compressed;          // 0x141: it has small payloads of its own, each with a byte for its size in front
	byte sub_payload_size;       // 0x142: bytes
	byte unknown_143;
	word sub_payload_left;       // 0x144: bytes of it behind this superframe
	word unknown_146;
} s_payload_header;
CHECK_SIZE(s_payload_header, 0x24);

// s_payload_header::sub_payload_state
enum e_sub { _sub_payload_first = 1, _sub_payload_data, _sub_payload_next, _sub_payloads_done };

// s_stream::state: what comes next
enum
{
	_stream_created = 1,
	_stream_packet = 3,           // the head of the next packet
	_stream_payload_head,
	_stream_payload,              // the data of an ordinary payload
	_stream_superframe,           // the decoder begins a superframe
	_stream_block,                // the decoder decodes a block
	_stream_payload_done,
	_stream_compressed_payload
};

// s_stream::waits_for: what the decoder could not finish because the data ran out
enum e_waits_for { _waits_for_nothing, _waits_for_block, _waits_for_superframe };

struct s_stream                  // 0x160 bytes
{
	dword packet;                // 0x0: position of the current packet in the file; while the header is read: how far it is read
	dword next_packet;           // 0x4
	dword first_packet;          // 0x8
	dword packet_size;           // 0xc
	dword spread_size;           // 0x10: from the error correction data, as bytes of samples; nothing uses it
	dword packet_count;          // 0x14
	dword duration;              // 0x18: ms: the time for sending (asf_read_file_properties)
	dword preroll;               // 0x1c: ms by which all times in the packets are too large
	dword data_start;            // 0x20: the same as first_packet
	dword last_packet;           // 0x24
	word version;                // 0x28
	word unknown_2a;
	dword sample_rate;           // 0x2c
	dword byte_rate;             // 0x30: bytes per second
	dword superframe_size;       // 0x34: bytes
	word channels;               // 0x38
	word unknown_3a;
	dword superframe_samples;    // 0x3c: as the format states it; the decoder calculates its own numbers
	word options;                // 0x40: k_option_
	byte secret[0x64 - 0x42];    // 0x42
	dword secret_size;           // 0x64
	char protection[0x10];       // 0x68
	byte key_id[0x98 - 0x78];    // 0x78
	dword texts_position;        // 0x98: of the five texts in the file, one behind the other; 0 = there are none
	word title_size;             // 0x9c
	word author_size;            // 0x9e
	word copyright_size;         // 0xa0
	word description_size;       // 0xa2
	word rating_size;            // 0xa4
	word unknown_a6;
	s_attribute_list *attributes;   // 0xa8
	byte unknown_ac[0xb4 - 0xac];
	dword extra_size;            // 0xb4
	byte *extra;                 // 0xb8: an object with unknown contents (asf_read_extra)
	word stream_number;          // 0xbc
	word unknown_be;
	void *header_reader;         // 0xc0: both are the file object or a c_memory_reader (asf_read)
	void *packet_reader;         // 0xc4
	dword state;                 // 0xc8: _stream_
	dword read_position;         // 0xcc: of the data for the decoder
	dword object_left;           // 0xd0: bytes of the payload behind this superframe
	dword is_new_superframe;     // 0xd4: nothing of it has been handed out yet
	dword superframe_left;       // 0xd8: bytes

	s_packet_header header;      // 0xdc
	s_payload_header payload;    // 0x124
	dword payload_index;         // 0x148
	word data_offset;            // 0x14c: of the payload's data in the packet
	word unknown_14e;
	dword is_protected;          // 0x150
	dword samples_done;          // 0x154: of each channel
	s_decoder_handle *decoder;   // 0x158
	byte waits_for;              // 0x15c: e_waits_for
	byte is_superframe_done;     // 0x15d: a new one must begin
	byte has_superframe;         // 0x15e: one has been begun since the parser was made
	byte unknown_15f;
};
CHECK_SIZE(s_stream, 0x160);

// Points `data` to a part of the current packet's file; the result is the number of bytes that are there.
#define READ_PACKET(at, count) asf_read(stream, stream->packet_reader, (at), (count), &data)

// ---- audio_file.cpp
dword __stdcall asf_read(s_stream *stream, void *reader, dword position, dword size, byte **out);

// ---- asf_stream.c
dword __stdcall asf_close(s_stream **stream);
dword __stdcall asf_create(s_stream **stream, void *reader);
dword __stdcall asf_open(s_stream *stream);
dword __stdcall asf_get_info(s_stream *stream, s_stream_info *info);
dword __stdcall asf_seek(s_stream *stream, dword time);
dword __stdcall asf_decode_block(s_stream *stream);
dword __stdcall asf_take_samples(s_stream *stream, short *left, short *right, dword count);
long __stdcall asf_feed_decoder(byte **data, dword *size, void *stream, byte *copy);

// ---- asf_header.c
dword __stdcall asf_get_texts(s_stream *stream, s_texts *texts);
dword __stdcall asf_copy_from_header(s_stream *stream, dword position, dword size, byte *to);
dword __stdcall asf_read_header(s_stream *stream, dword load);

// ---- asf_packet.c
dword __stdcall asf_read_packet_header(s_stream *stream);
dword __stdcall asf_read_payload_header(s_stream *stream);

// ---- the decoder

// s_stream::options, from the WAVE format of the stream. Bits 3 and 4 say how small a block can be.
#define k_option_exponents        1             // the weights come from exponents, else from a filter
#define k_option_superframe_heads 2
#define k_option_block_sizes      4             // the blocks have several sizes; only with heads
#define k_option_weights_by_block 0x20          // the filter is calculated for the lines of the block, else for a whole frame

// The decoder's reader (asf_feed_decoder): copies the next piece of data to `copy`, at most 256 bytes, and points `data` to it.
// `size` 0 = there is none.
typedef long (__stdcall *data_callback)(byte **data, dword *size, void *context, byte *copy);

typedef struct s_bit_reader s_bit_reader;

struct s_bit_reader              // 0x138 bytes
{
	data_callback read;          // 0x0
	void *context;               // 0x4: for `read`
	s_decoder *decoder;          // 0x8
	dword head;                  // 0xc: the first dword of the superframe; without heads: a number that counts them
	byte *superframe;            // 0x10: its first piece
	long superframe_size;        // 0x14: of that piece
	byte *data;                  // 0x18: what comes next
	long size;                   // 0x1c: bytes that are left there
	dword bits;                  // 0x20: the lowest bits_left bits are not read yet
	dword bits_left;             // 0x24
	long number;                 // 0x28: of the superframe, 0 to 15
	dword has_heads;             // 0x2c
	dword is_first;              // 0x30: the next superframe may have any number
	byte buffer[0x100];          // 0x34
	long (__stdcall *get_bits)(s_bit_reader *bits, dword count, dword *value);   // 0x134: bits_peek or bits_peek_some
};
CHECK_SIZE(s_bit_reader, 0x138);

typedef struct s_blocks          // 0xd0 bytes: how a frame is cut into blocks
{
	long count;                  // 0x0
	long sizes[16];              // 0x4
	long starts[16];             // 0x44
	long field_84;               // both -1 from the set-up on; nothing reads them
	long field_88;
	dword unknown_8c;
	long has_exponents[16];      // 0x90: 1 = the block has exponents or a filter of its own, 0 = it takes over the last ones
} s_blocks;
CHECK_SIZE(s_blocks, 0xd0);

// A window lets a block fade in and out. An oscillator calculates its curve: each new sine is the one before the last plus
// step * cosine, and the cosine accordingly.
typedef struct s_oscillator { float sine, cosine, old_sine, old_cosine, step; } s_oscillator;
CHECK_SIZE(s_oscillator, 0x14);

struct s_channel                 // 0x70 bytes
{
	short *values;               // 0x0: as they were read, without those of the noise bands; behind them comes the spectrum's end
	long *exponents;             // 0x4: by band
	byte *is_empty;              // 0x8: by band: 1 = without values, only noise. Entry 0 is the number of such bands
	float *band_levels;          // 0xc: of the noise bands, against the last one, which has 1
	long *band_gains;            // 0x10: of the noise bands, dB
	const word *codes;           // 0x14: the code tree of the values
	const word *runs;            // 0x18: the run and the level of each code
	const word *levels;          // 0x1c
	dword value_count;           // 0x20
	dword is_coded;              // 0x24: 0 = the channel is silent in this block
	dword has_values;            // 0x28: one of the values is not 0 (only noted at the beginning of a stream)
	float *weights;              // 0x2c: by line; in streams with exponents it points to them and is not used
	float *spectrum;             // 0x30
	long largest_exponent;       // 0x34
	short position;              // 0x38: in the block that is being handed out, from 0 to twice its size
	word unknown_3a;
	float *output_next;          // 0x3c: the next value of `output` to be handed out
	short *overlap;              // 0x40: the lower 16 bits of the second half of the block before; the channels alternate
	short *overlap_signs;        // 0x44: a bit for each of them: the sign
	short *overlap_next;         // 0x48: the next one to be used
	s_oscillator fade;           // 0x4c: the window at the beginning of the block
	float *output;               // 0x60: the same memory as `spectrum`; the transform makes the samples there
	dword *unused_band_values;   // 0x64: nothing uses them
	float *weights_2;            // 0x68: the same as `weights`
	float divisor;               // 0x6c: the largest weight
};
CHECK_SIZE(s_channel, 0x70);

typedef struct s_block_ratio     // the block that the exponents came with, against the block being decoded
{
	long ratio;                  // 0x0: of the sizes, 64 = equal
	long log;                    // 0x4: log2 of it, 6 = equal
	long bands;                  // 0x8: bands of the older block
} s_block_ratio;
CHECK_SIZE(s_block_ratio, 0xc);

// the first parameter of decoder_notice
enum e_notice { _notice_made, _notice_set_up, _notice_freed };

// s_codec::status
#define k_codec_clear       0
#define k_codec_running     1
#define k_codec_first_block 3      // set up, and the first block has not been finished yet

// s_codec::tree_index: which code trees. The names mean the bits for each line
#define k_tree_low    1            // less than 0.72, from 32,000 samples a second on
#define k_tree_middle 2            // less than 1.16, from 32,000 samples a second on
#define k_tree_high   3            // all others

// Bits of a superframe's head besides carry_bits: its number (4), the number of its frames (4), and 3 more of the last field.
#define k_fixed_head_bits 11

#define k_critical_bands 25
#define k_band_edges   26          // places for each block size in all_band_edges
#define k_filter_order 10

// Sizes of the two tables of make_root_tables.
#define k_mantissas 0x1000
#define k_exponents 0x100

struct s_codec
{
	float gain_factor;           // 0x0: of the block
	long superframe_number;      // 0x4: -2 = none yet
	long carry_bits;             // 0x8: the last field of a superframe's head has three bits more than this. It is the number of bits
	                             //      that finish a frame of the superframe before
	long header_bits;            // 0xc: bits of the head: carry_bits + k_fixed_head_bits
	long header_dwords;          // 0x10: header_bits / 32 and the rest
	long header_bits_rest;       // 0x14
	dword superframe_bits;       // 0x18
	long run;                    // 0x1c: zeros before the value just read
	short level;                 // 0x20: size of the value just read
	word unknown_22;
	dword is_negative;           // 0x24: its sign: -1 or 0
	long last_index;             // 0x28: of the last value of the channel
	long band_end;               // 0x2c: last line of the band
	dword has_noise;             // 0x30
	float bits_per_sample;       // 0x34
	float bits_per_line;         // 0x38: the same; for two channels 1.6 times as many
	dword level_bits;            // 0x3c: of a level that is written in full, 9 to 13
	dword level_mask;            // 0x40
	dword version;               // 0x44: 1 or 2
	dword status;                // 0x48: k_codec_
	dword field_4c;              // 1 after a loss and after a first block with a sound in it; nothing reads it
	dword drops_next_block;      // 0x50: after a loss: the next block is not heard
	long sample_rate;            // 0x54
	word channel_count;          // 0x58
	word unknown_5a;
	long sample_size;            // 0x5c: 2
	long block_samples;          // 0x60: of the block, at first of a frame
	dword has_superframe_heads;  // 0x64
	dword has_block_sizes;       // 0x68: the blocks have several sizes
	dword has_weights_by_block;  // 0x6c: k_option_weights_by_block
	long block_index;            // 0x70: in the frame
	short value_position;        // 0x74: the next value, or, in channel_read_spectrum, the line of the value just read
	word unknown_76;
	dword reads_three_sizes;     // 0x78: the superframe begins: the sizes of the block before and of this one come too
	long exponents_size;         // 0x7c: of the block that the exponents came with
	long max_blocks;             // 0x80: blocks in a frame at most
	long smallest_double;        // 0x84: the smallest block: twice, once, half
	long smallest_block;         // 0x88
	long smallest_half;          // 0x8c
	long size_count;             // 0x90: number of block sizes
	long size_index;             // 0x94: 0 = the whole frame, 1 = half of it ...
	long double_block;           // 0x98: twice the block
	long block_size;             // 0x9c: samples of the block
	long half_block;             // 0xa0
	s_blocks last_frame;         // 0xa4
	s_blocks this_frame;         // 0x174
	s_blocks next_frame;         // 0x244: only its first block is known
	long frame_bits;             // 0x314: log2 of the frame
	long double_frame;           // 0x318: twice the frame
	long frame_samples;          // 0x31c
	long half_frame;             // 0x320
	long first_line;             // 0x324: the lines with values: from here to before last_line
	long last_line;              // 0x328
	long frame_first_line;       // 0x32c: both for a block as long as the frame
	long frame_last_line;        // 0x330
	dword has_exponents;         // 0x334: 1 = exponents, 0 = filters
	dword is_sum_difference;     // 0x338: the channels are half the sum and half the difference of left and right
	dword tree_index;            // 0x33c: k_tree_
	float noise_level;           // 0x340: of the noise that is mixed into values
	dword gain;                  // 0x344: dB
	float field_348;             // 0.5; nothing reads it
	float scale;                 // 0x34c: of the transform, in version 1
	long band_count;             // 0x350: of the block's size
	long *band_edges;            // 0x354: of the block's size
	s_oscillator rising;         // 0x358: at the beginning of the block
	s_oscillator falling;        // 0x36c: at its end
	long previous_size;          // 0x380: samples of the block before, this block and the one behind it
	long size;                   // 0x384
	long next_size;              // 0x388
	long rise_begin;             // 0x38c: positions in the block (0 to twice its size) between which it fades in ...
	long rise_end;               // 0x390
	long fall_begin;             // 0x394: ... and out
	long fall_end;               // 0x398
	void *field_39c;             // is freed at the end, but nothing sets it
	s_channel *channels;         // 0x3a0
	float *spectra;              // 0x3a4: memory of all channels, here and below
	long *all_exponents;         // 0x3a8
	long *band_counts;           // 0x3ac: for each block size
	long *all_band_edges;        // 0x3b0: k_band_edges for each block size
	short *overlap_memory;       // 0x3b4
	long samples_to_drop;        // 0x3b8: that are not to be heard
	float noise_frequency;       // 0x3bc: Hz, where the noise begins
	long noise_band;             // 0x3c0: the first band that can be a noise band
	long noise_line;             // 0x3c4: where the noise begins in this block
	long field_3c8;              // 1, or 3 at some rates; nothing reads it
	long *noise_bands;           // 0x3cc: noise_band for each block size
	byte *all_is_empty;          // 0x3d0
	float *all_band_levels;      // 0x3d4
	long *all_band_gains;        // 0x3d8
	dword *all_unused_band_values; // 0x3dc
	dword field_3e0;             // 0, as are 0x3f0 and 0x404; nothing reads them
	float *all_weights;          // 0x3e4
	dword frame_count;           // 0x3e8
	long (__stdcall *dequantize)(s_codec *codec, s_channel *channel, float *weights);   // 0x3ec: values to spectrum
	dword field_3f0;
	long (__stdcall *read_pair)(s_decoder *decoder, s_channel *channel, dword *size);   // 0x3f4: channel_read_pair
	long (__stdcall *write_samples)(s_codec *codec, short *to, short *count, dword);    // 0x3f8
	long (__stdcall *transform)(s_codec *codec, float *values, float scale, long *);    // 0x3fc: inverse_transform
	void (__stdcall *fourier_transform)(float *values, long bits);   // 0x400
	dword field_404;
	long last_noise;             // 0x408: of the random numbers
	long noise_seed;             // 0x40c
	const float *windows[6];     // 0x410: for 2048, 1024 ... 64 samples
	const float *rising_window;  // 0x428: the next value of the table
	const float *falling_window; // 0x42c: the end of the table
};
CHECK_SIZE(s_codec, 0x430);

// s_decoder::state: what comes next
enum { _superframe_begins, _frame_begins, _block_begins, _block_decodes, _block_finishes, _block_finished };

// s_decoder::block_state
enum e_block { _block_header, _block_values, _block_spectrum };

// s_decoder::header_state: the part of a block's head that comes next
enum e_header
{
	_header_sizes,                // the sizes of blocks, and which channels have values
	_header_gain,
	_header_noise_bands,          // which bands have only noise
	_header_noise_gains,
	_header_has_exponents,        // s_blocks::has_exponents
	_header_exponents,            // or filters
	_header_done
};

// s_decoder::pair_state
#define k_pair_code    0
#define k_pair_in_full 3           // the code said that run and level follow in full

struct s_decoder                 // 0x1a0 bytes. The states are kept because the data can run out at any place
{
	s_codec *codec;              // 0x0
	dword is_superframe_lost;    // 0x4: there is a gap before this superframe
	short frames_left;           // 0x8: in the superframe
	word unknown_0a;
	dword *data;                 // 0xc: for decoder_read_own_data; nothing sets it
	word data_size;              // 0x10
	word unknown_12;
	long state;                  // 0x14
	long block_state;            // 0x18
	long header_state;           // 0x1c
	dword pair_state;            // 0x20: k_pair_
	short channel;               // 0x24: the next channel ...
	short index;                 // 0x26: ... and its next band or number, in the part that is being read
	long is_at_end;              // 0x28: the reader had no data
	dword is_frame_done;         // 0x2c: the block is the last one of its frame
	s_bit_reader bits;           // 0x30
	dword field_168, field_16c, field_170, field_174, field_178, field_17c, field_180;     // cleared; nothing else uses them
	dword field_184, field_188, field_18c, field_190, field_194;   // the same
	// `size` gets a number of bits added to it, of some parts only; nothing uses it.
	long (__stdcall *decode_block)(s_decoder *decoder, dword *size);   // 0x198: block_decode or block_decode_directly
	long (__stdcall *read_values)(s_decoder *decoder, s_channel *channels, dword *size);   // 0x19c
};
CHECK_SIZE(s_decoder, 0x1a0);

// ---- the code trees of values (tree_read_code), by k_tree_ and for the second channel if it is a difference. Each code from
// k_code_pairs on stands for a pair: a run in the second table, a level in the third
#define k_code_in_full 0           // run and level follow in full
#define k_code_end     1           // only zeros from here on
#define k_code_pairs   2
extern const word g_codes_low[], g_runs_low[], g_levels_low[];
extern const word g_codes_middle[], g_runs_middle[], g_levels_middle[];
extern const word g_codes_high[], g_runs_high[], g_levels_high[];
extern const word g_difference_codes_low[], g_difference_runs_low[], g_difference_levels_low[];
extern const word g_difference_codes_middle[], g_difference_runs_middle[], g_difference_levels_middle[];
extern const word g_difference_codes_high[], g_difference_runs_high[], g_difference_levels_high[];

// ---- sines and cosines, for n = 64 to 2048 samples. Index: n / 128. Entry: the angle in units of pi / (4 * n)
enum { _sin_1, _cos_1, _sin_3, _cos_3, _sin_4, _cos_4, _sin_8, _cos_8, _sin_2, _cos_2, _twice_sin_4, _sin_16, _cos_16 };
extern const float *const g_sines_by_size[];

// ---- decoder.c: first what the parser calls
long __stdcall decoder_open(s_decoder_handle **out, void *context, data_callback read, word version, word superframe_samples,
	word sample_rate, word channels, word byte_rate, word superframe_size, word options, dword unknown);
long __stdcall decoder_close(s_decoder_handle **handle);
long __stdcall decoder_reset(s_decoder_handle *handle);
long __stdcall decoder_begin_superframe(s_decoder_handle *handle);
long __stdcall decoder_decode_block(s_decoder_handle *handle);
long __stdcall decoder_take_samples(s_decoder_handle *handle, word *count, short *to, dword size);
void __stdcall decoder_free(s_decoder *decoder);
s_decoder *__stdcall decoder_allocate(dword, dword);
long __stdcall superframe_reset(s_decoder *decoder);
long __stdcall superframe_begin(s_decoder *decoder);
long __stdcall superframe_decode_block(s_decoder *decoder, word *count);
long __stdcall superframe_take_samples(s_decoder *decoder, word *count, short *to, dword size);
long __stdcall block_decode(s_decoder *decoder, dword *size);
long __stdcall block_decode_directly(s_decoder *decoder, dword *size);
long __stdcall decoder_read_own_data(byte **data, dword *size, void *context, byte *copy);
long __stdcall decoder_set_up(s_decoder *decoder, dword version, dword superframe_samples, dword sample_rate, word channels,
	dword byte_rate, dword superframe_size, word options, dword unknown, data_callback read, void *context, dword *out);
long __stdcall decoder_frame_samples(long sample_rate, dword bit_rate, long channels, long version);

// ---- codec_memory.c, codec_setup.c
dword decoder_return_zero(void);
void __stdcall decoder_notice(dword event, dword, dword);
void *__stdcall decoder_allocate_memory(dword size);
void __stdcall decoder_free_memory(void *memory);
void *__stdcall decoder_allocate_aligned(dword size, dword alignment);
void __stdcall decoder_free_aligned(void *memory);
s_codec *codec_create(void);
void __stdcall codec_free(s_codec *codec);
void __stdcall codec_set_up_channels(s_codec *codec);
void __stdcall codec_set_band_edges(s_codec *codec);
long __stdcall codec_set_up_noise(s_codec *codec);
long __stdcall codec_set_up(s_codec *codec, dword version, long frame_samples, dword sample_rate, word channels,
	dword byte_rate, dword superframe_size, word options, dword unknown);

// ---- bit_reader.c
void __stdcall bits_initialize(s_bit_reader *bits, dword has_heads);
void __stdcall bits_forget(s_bit_reader *bits);
long __stdcall bits_fetch(s_bit_reader *bits, dword *left);
void __stdcall bits_rewind(s_bit_reader *bits);
long __stdcall bits_peek_some(s_bit_reader *bits, dword count, dword *value);
long __stdcall bits_peek(s_bit_reader *bits, dword count, dword *value);
long __stdcall bits_need(s_bit_reader *bits, dword count);
long __stdcall bits_skip(s_bit_reader *bits, dword count);
long __stdcall bits_read(s_bit_reader *bits, dword count, dword *value);
long __stdcall tree_read_code(const word *tree, s_bit_reader *bits, dword *length, dword *value, dword *rest);

// ---- block_header.c
long __stdcall frame_add_block(s_decoder *decoder, long after, long before, long current);
long __stdcall block_set_size(s_codec *codec);
void __stdcall codec_choose_level_bits(s_codec *codec, long gain);
void __stdcall channel_choose_tree(s_decoder *decoder, s_channel *channel);
long __stdcall block_read_filters(s_decoder *decoder, dword *size);
long __stdcall block_read_noise_bands(s_decoder *decoder, dword *size);
void __stdcall block_noise_levels(s_decoder *decoder);
long __stdcall block_read_header(s_decoder *decoder, dword *size);
dword __stdcall float_truncate(float value);

// ---- values.c
long __stdcall channel_read_pair(s_decoder *decoder, s_channel *channel, dword *size);
long __stdcall channel_read_values_to(s_decoder *decoder, s_channel *channel, long unused, long end, dword *size);
long __stdcall channel_read_values(s_decoder *decoder, s_channel *channel, dword *size);
long __stdcall block_read_values(s_decoder *decoder, s_channel *channels, dword *size);
long __stdcall channel_read_spectrum(s_codec *codec, s_decoder *decoder, s_channel *channel, dword *size);

// ---- spectrum.c, and the two functions in src/dsound/audio_decoder.c
float __stdcall decoder_gain_factor(long step);
float __stdcall channel_band_factor(s_codec *codec, s_channel *channel, long band);
void __stdcall channel_noise_levels(s_codec *codec, s_channel *channel, long *edges, long *old_edges, s_block_ratio ratio);
long __stdcall channel_make_spectrum(s_codec *codec, s_channel *channel, float *unused);
long __stdcall codec_dequantize_low_rate(s_codec *codec, s_channel *channel, float *weights);
long __stdcall codec_choose_windows(s_codec *codec);

// ---- filter.c, filter_weights.c
void __stdcall channel_stretch_weights(s_codec *codec, s_channel *channel);
void __stdcall filter_from_polynomials(s_codec *codec, float *sums, float *differences, float *to, long count);
void __stdcall polynomial_multiply_odd(s_codec *codec, float *a, long a_count, float *b, long b_count, float *to, long *count);
void __stdcall polynomial_multiply_even(s_codec *codec, float *a, long a_count, float *b, long b_count, float *to, long *count);
void __stdcall filter_make_polynomials(s_codec *codec, byte *indices, float *sums, float *differences, long count);
void __stdcall filter_from_indices(s_codec *codec, byte *indices, float *to, long count);
void __stdcall make_root_tables(s_codec *codec);
void __stdcall filter_weights_at_four(long i, const float *filter, float *to, long n, float sine, float cosine);
long __stdcall filter_to_weights(s_codec *codec, float *values, s_channel *channel);

// ---- transform.c
void __stdcall fourier_transform(float *values, long bits);
void __stdcall fourier_transform_sse(float *values, long bits);
long __stdcall inverse_transform(s_codec *codec, float *values, float scale, long *out);

// ---- output.c, output_fast.c
void __stdcall block_finish(s_codec *codec, word *count);
void __stdcall codec_drop_first_samples(s_codec *codec);
void __stdcall drop_samples(s_codec *codec, word *count, word size, byte *to);
void __stdcall channel_look_for_values(short *values, long count, s_channel *channel, dword status);
void __stdcall channel_look_for_lines(float *spectrum, long count, s_channel *channel, dword status);
long __stdcall codec_take_samples(s_codec *codec, word *count, short *to, dword size);
long __stdcall write_samples(s_codec *codec, short *to, short *count, dword);
long __stdcall channel_write_samples(s_codec *codec, s_channel *channel, short *to, short *count, long unused);
long __stdcall channel_save_overlap(s_codec *codec, s_channel *channel, long unused);
long __stdcall write_samples_16(s_codec *codec, short *to, short *count, dword);
long __stdcall channel_write_samples_16(s_codec *codec, s_channel *channel, short *to, short *count, dword);
long __stdcall stereo_write_samples_16(s_codec *codec, short *to, short *count, dword size);

#ifdef __cplusplus
}
#endif
