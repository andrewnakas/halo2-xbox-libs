// The decoder for Windows Media Audio (WMA), versions 1 and 2 of the codec. The streams have the form of an ASF file, a public
// format. The game makes a decoder with WmaCreateInMemoryDecoderEx (audio_file.cpp). From there the work goes down through three
// layers, each with a record of its own:
//   c_audio_file  fills the caller's buffers with samples (audio_file.cpp)
//   s_stream      finds the audio in the file: its header, packets and payloads (asf_*.c)
//   s_decoder     decodes it (decoder.c). s_codec holds what depends on the format and on the current block, s_channel what each
//                 channel needs
//
// How the sound is stored: the samples of each channel are cut into blocks that overlap, and each block is turned into a spectrum
// by a modified discrete cosine transform (MDCT). The values of the spectrum are divided by weights and rounded to whole numbers,
// so that the ear hears as little as possible of the error. The decoder goes the other way: it reads the whole numbers,
// multiplies them by the weights and by the gain of the block, transforms them back, and adds neighboring blocks where they
// overlap. decoder.c uses block_decode_directly for band exponents without noise and block_decode otherwise. Both include
// the transform. output.c and output_fast.c add the overlaps.
//
// Words that all comments use:
//   a header       what is in front of the content of a file, packet, payload, superframe or block and describes it
//   a packet       the unit of the file. It carries payloads of one or more streams
//   a payload      a piece of one stream; for audio it holds one or more superframes. A compressed payload, as ASF calls it, holds
//                  several sub-payloads, each with a byte for its size in front
//   a superframe   as many bytes as the WAVE format calls a block. The decoder takes up to 128 bytes at a time. In many streams it has
//                  a header and several frames, and its last frame can go on in the next superframe. In the others it is one frame
//   a frame        a fixed number of samples of each channel: 512, 1,024 or 2,048, rarely more
//   a block        the part of a frame that is transformed at once: the whole frame, a half, a quarter ...
//   a line         one value of a block's spectrum, which stands for one frequency. A block has as many lines as samples
//   a band         a group of neighboring lines
//   a weight       the factor for the values of a line or of a band
//   an exponent    the weight of a band as a whole number, in steps of 1.25 dB: 10 ^ (exponent / 16)
//   a filter       the source of weights without band exponents: ten numbers describe a filter, and the weight of each line follows
//                  from the filter's gain at the line's frequency
//   noise          random values in place of those that were left out to save bits. From noise_line on a noise band has nothing but noise
//   a code tree    a table of codes with different numbers of bits, few for frequent values (Huffman codes)
//   a run          the number of zeros in front of a value that is not 0. A level is the size of that value without its sign
#pragma once
#ifndef __cplusplus
#define inline __inline
#endif
#include "xl.h"
#include "win32_values.h"
#include "win32_functions.h"
#include "overlapped.h"
#include "title_memory.h"
#include "layout_checks.h"

#ifdef __cplusplus
extern "C" {
#endif

void *__cdecl memcpy(void *, const void *, unsigned int);
void *__cdecl memset(void *, int, unsigned int);
int __cdecl memcmp(const void *, const void *, unsigned int);
void *__cdecl malloc(unsigned int);
void __cdecl free(void *);

// ---- results of the decoder; its functions also return the E_ values of win32_values.h and 0

#define k_decoder_unsupported     0x80040000    // a format that it does not know
#define k_decoder_superframe_lost 0x80040001    // the number of a superframe does not follow the last one
#define k_decoder_bad_data        0x80040002    // the stream says something impossible
#define k_decoder_no_data         0x80040004    // the data has run out; the same call can go on later
#define k_data_new_superframe     3             // from data_callback: the data, if there is any, begins a superframe
#define k_superframe_done         4             // the last block of the superframe has been decoded, or it has no frame
#define k_decoder_end             5             // the stream is over; the parser asks for it, but nothing here returns it

#define k_bytes_per_sample        2             // of the samples that come out, for one channel

// Rounds to the nearest integer. The assembly leaves the result in eax, so there is no `return`.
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

// Two steps of the functions that put out samples (output.c, output_fast.c), on their variables: ROUND_SAMPLE rounds `value` into `sample`
// and cuts it off at `low` and `high`; PUT_SAMPLE writes `value` as a sample of 16 bits to `out`.
#define ROUND_SAMPLE(low, high) \
	sample = round_float(value); \
	if (sample < (low)) \
		sample = (low); \
	else if (sample > (high)) \
		sample = (high);
#define PUT_SAMPLE \
	ROUND_SAMPLE(-32768, 32767) \
	*out = (short)sample;

#define TIMES_16(x) x x x x x x x x x x x x x x x x

// Sets `log` to the number of the highest bit in `value`: the logarithm to the base 2, without the fraction. For 0 it is 0.
#define GET_LOG(log, value) for (log = 0; (dword)(value) >> log > 1; log++)

// ---- the parser of the file. Its functions return 0 or one of these. But asf_seek and asf_time_to_ms return a time in ms (an error of
// asf_seek looks like one), asf_take_samples a number of samples, asf_read and asf_copy_from_header a number of bytes, and asf_feed_decoder
// what a data_callback returns

#define k_asf_failed          1     // also: no memory for the parser, or a form that is not supported
#define k_asf_bad_argument    2     // a null pointer; the comments on the functions do not name this result
#define k_asf_read_failed     3
#define k_asf_bad_header      4     // of the file or of a packet
#define k_asf_no_memory       5
#define k_asf_end             6     // no more packets; also: a payload that does not fit into its packet
#define k_asf_unsupported     7     // also: a size in the header that is too large
#define k_asf_bad_protection  0xc   // a kind of protection that it does not know
#define k_asf_protected       0xe   // the stream can be opened, but its data is not given out
#define k_asf_bad_state       0x11
#define k_asf_wait            0x12  // the packet is not there yet

// What the file object keeps of the header (asf_get_info). Positions are in bytes from the beginning of the file.
typedef struct s_stream_info
{
	dword version;               // 0x0: 1 or 2
	dword rate_index;            // 0x4: 0 = 48000 ... 6 = 8000 samples per second (audio_file_sample_rate)
	dword channels;              // 0x8
	dword duration;              // 0xc: ms
	dword packet_size;           // 0x10: bytes
	dword first_packet;          // 0x14: first byte after the data object header
	dword last_packet;           // 0x18: start of the last packet, equal to first_packet even for an empty list
	dword is_protected;          // 0x1c
	dword extra_size;            // 0x20: bytes in s_stream::extra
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
typedef struct s_attribute       // 0xe bytes: a name with a value, from the extended content description (asf_read_attributes)
{
	short name_size;             // bytes
	word *name;                  // 0x2: UTF-16
	short type;                  // 0x6: of the value, as the file has it; nothing here looks at it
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

typedef struct s_texts           // the five texts of the content description, UTF-16; the sizes are in bytes (asf_get_texts)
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

// How a field in the header of a packet or payload is stored: not at all, or in 1, 2 or 4 bytes.
enum e_field { _field_none, _field_byte, _field_word, _field_dword };

// The header of the packet that is being read (asf_read_packet_header). The offsets in the comments count from the beginning of
// s_stream, in which this record is. A name with _offset is the place of a field, in bytes from the beginning of the packet; but for
// parse_offset they are only noted. Nothing reads the two times and `sequence` either.
typedef struct s_packet_header   // 0x48 bytes
{
	dword has_opaque_data;       // 0xdc: with has_correction, skip this packet
	dword parse_offset;          // 0xe0: how far the packet has been read
	dword has_correction;        // 0xe4: data for error correction comes first
	byte correction_size;        // 0xe8: bytes of it, must be 2 when correction data is read
	byte packet_length_type;     // 0xe9: e_field as for the other types. Only _field_none and _field_word are accepted here
	word pad_ea;
	dword flags_offset;          // 0xec
	byte padding_type;           // 0xf0: absent, one byte or two
	byte sequence_type;          // 0xf1: any e_field, including _field_none
	word pad_f2;
	dword has_many_payloads;     // 0xf4: a number of payloads follows, else there is one, without a field for its length
	byte offset_size;            // 0xf8: bytes of the field for s_payload_header::object_offset
	byte offset_type;            // 0xf9: one, two or four bytes
	word pad_fa;
	dword length_offset;         // 0xfc
	dword packet_length;         // 0x100: bytes; 0 = packet_size of the stream
	dword sequence_offset;       // 0x104
	dword sequence;              // 0x108
	dword padding_offset;        // 0x10c
	dword padding;               // 0x110: unused bytes at the end. This, packet_length and sequence keep their old value if the
	                             //        packet does not have the field
	dword send_time;             // 0x114: ms
	word send_duration;          // 0x118: ms
	byte payload_length_type;    // 0x11a: _field_byte or _field_word for multiple payloads, _field_none for one
	byte payload_length_size;    // 0x11b: bytes of the field for the length of a payload
	dword payload_flags_offset;  // 0x11c
	dword payload_count;         // 0x120: 1 to 63
} s_packet_header;
CHECK_SIZE(s_packet_header, 0x48);

#define k_asf_unknown_time 0xffffffff           // s_payload_header::object_time: the payload does not say it
#define k_compressed_payload 1                  // s_payload_header::replicated_size of a payload that holds sub-payloads

// The header of the payload that is being read (asf_read_payload_header). Here, too, the offsets count from the beginning of s_stream.
// An object is what ASF calls the piece of a stream that is played at one time.
typedef struct s_payload_header  // 0x24 bytes
{
	word payload_offset;         // 0x124: byte offset of the header from the start of the packet
	word payload_total_size;     // 0x126: bytes of its header and data. While the header is read: of the header alone
	byte payload_stream;         // 0x128: the lowest two bits of the stream's number
	byte object_number;          // 0x129: nothing reads it
	word pad_12a;
	dword object_offset;         // 0x12c: byte offset in the object. For compressed payloads the field supplies object_time and this becomes 0
	dword object_size;           // 0x130: bytes; nothing reads it
	dword object_time;           // 0x134: presentation time in ms including preroll, or k_asf_unknown_time
	byte replicated_size;        // 0x138: bytes about the object that each of its payloads repeats, or k_compressed_payload
	byte pad_139;
	word payload_size;           // 0x13a: bytes of the data
	word sub_payload_used;       // 0x13c: bytes of the sub-payloads so far, with the bytes for their sizes; for a single one that has
	                             //        the size sub_payload_total, without that byte
	word sub_payload_total;      // 0x13e: bytes of all of them
	byte sub_payload_state;      // 0x140: e_sub
	byte is_compressed;          // 0x141: 1 for sub-payloads. The header can leave it unchanged. asf_next_payload sets it from replicated_size
	byte sub_payload_size;       // 0x142: bytes of the current one
	byte pad_143;
	word sub_payload_left;       // 0x144: bytes of it after the current superframe
	word pad_146;
} s_payload_header;
CHECK_SIZE(s_payload_header, 0x24);

// s_payload_header::sub_payload_state: what asf_feed_decoder does next; _sub_payload_none = the payload has no sub-payloads
enum e_sub { _sub_payload_none, _sub_payload_first, _sub_payload_data, _sub_payload_next, _sub_payloads_done };

// s_stream::state: what comes next
enum
{
	_stream_created = 1,          // asf_open
	_stream_packet = 3,           // the header of the next packet
	_stream_payload_header,       // that of the next payload in the packet
	_stream_payload,              // the data of an ordinary payload
	_stream_superframe,           // the decoder begins a superframe
	_stream_block,                // the decoder decodes a block
	_stream_payload_done,         // the payload is used up or not wanted: go on to the next one
	_stream_compressed_payload    // the data of a compressed payload
};

// s_stream::waits_for: what the decoder could not finish because the data ran out
enum e_waits_for { _waits_for_nothing, _waits_for_block, _waits_for_superframe };

struct s_stream                  // 0x160 bytes: the parser. Positions are in bytes from the beginning of the file
{
	dword packet;                // 0x0: position of the current packet; while the header is read: of what comes next in it
	dword next_packet;           // 0x4: where the next packet read will start, including retries
	dword first_packet;          // 0x8: first packet offset. asf_read_header adds the data object header size to reach it
	dword packet_size;           // 0xc: bytes
	dword spread_size;           // 0x10: spread in decoded bytes. One format uses part of an address in the calculation. The result goes unused
	dword packet_count;          // 0x14
	dword duration;              // 0x18: ms: the time that sending the file takes (asf_read_file_properties)
	dword preroll;               // 0x1c: ms by which all times in the packets are too large
	dword data_start;            // 0x20: the same as first_packet
	dword last_packet;           // 0x24: start of the last packet, or data_start if packet_count is 0
	word version;                // 0x28: of the codec, 1 or 2
	word pad_2a;
	dword sample_rate;           // 0x2c: samples per second per channel
	dword byte_rate;             // 0x30: bytes per second
	dword superframe_size;       // 0x34: bytes
	word channels;               // 0x38
	word pad_3a;
	dword superframe_samples;    // 0x3c: as the format states it; the decoder calculates its own numbers
	word options;                // 0x40: k_option_
	byte secret[0x64 - 0x42];    // 0x42: this and the next three from asf_read_protection
	dword secret_size;           // 0x64: bytes; 0 = the stream is not protected
	char protection[0x10];       // 0x68: kind of protection, a text such as "DRM"
	byte key_id[0x98 - 0x78];    // 0x78
	dword texts_position;        // 0x98: of the five texts, one after the other; 0 = there are none
	word title_size;             // 0x9c: these five in bytes
	word author_size;            // 0x9e
	word copyright_size;         // 0xa0
	word description_size;       // 0xa2
	word rating_size;            // 0xa4
	word pad_a6;
	s_attribute_list *attributes;   // 0xa8
	byte unknown_ac[0xb4 - 0xac];   // nothing uses it
	dword extra_size;            // 0xb4: bytes
	byte *extra;                 // 0xb8: the contents of an object of unknown purpose (asf_read_extra)
	word stream_number;          // 0xbc: of the audio stream that is played. The header keeps seven bits, payloads only two
	word pad_be;
	void *header_reader;         // 0xc0: both are the same c_audio_file or c_memory_reader (asf_read)
	void *packet_reader;         // 0xc4
	dword state;                 // 0xc8: _stream_
	dword read_position;         // 0xcc: of the data that the decoder gets next
	dword payload_left;          // 0xd0: bytes of the payload after the current superframe
	dword is_new_superframe;     // 0xd4: nothing of the current superframe has been handed out yet
	dword superframe_left;       // 0xd8: bytes of it that have not been handed out

	s_packet_header header;      // 0xdc
	s_payload_header payload;    // 0x124
	dword payload_index;         // 0x148: zero-based number of the payload being read
	word data_offset;            // 0x14c: of the payload's data in the packet
	word pad_14e;
	dword is_protected;          // 0x150
	dword samples_done;          // 0x154: handed out so far, of each channel; nothing reads it
	s_decoder_handle *decoder;   // 0x158
	byte waits_for;              // 0x15c: e_waits_for
	byte is_superframe_done;     // 0x15d: the decoder must begin a new one
	byte has_superframe;         // 0x15e: one has been begun since the parser was made
	byte pad_15f;
};
CHECK_SIZE(s_stream, 0x160);

// Points `data` to `count` bytes at position `at` of the file, for the packets. The result is the number of bytes that are there.
#define READ_PACKET(at, count) asf_read(stream, stream->packet_reader, (at), (count), &data)

// ---- audio_file.cpp
dword __stdcall asf_read(s_stream *stream, void *reader, dword position, dword size, byte **out);

// ---- asf_stream.c
dword __stdcall asf_close(s_stream **out);
dword __stdcall asf_create(s_stream **out, void *reader);
dword __stdcall asf_open(s_stream *stream);
dword __stdcall asf_get_info(s_stream *stream, s_stream_info *info);
dword __stdcall asf_seek(s_stream *stream, dword time);
dword __stdcall asf_decode_block(s_stream *stream);
dword __stdcall asf_take_samples(s_stream *stream, short *left, short *right, dword count);
long __stdcall asf_feed_decoder(byte **out, dword *size, void *context, byte *copy);

// ---- asf_header.c
dword __stdcall asf_get_texts(s_stream *stream, s_texts *texts);
dword __stdcall asf_copy_from_header(s_stream *stream, dword position, dword size, byte *to);
dword __stdcall asf_read_header(s_stream *stream, dword load_attributes);

// ---- asf_packet.c
dword __stdcall asf_read_packet_header(s_stream *stream);
dword __stdcall asf_read_payload_header(s_stream *stream);

// ---- the decoder

// s_stream::options, from the WAVE format of the stream. Bits 3 and 4 say how small a block can be (codec_set_up).
#define k_option_exponents          1           // the weights come from exponents, else from a filter
#define k_option_superframe_headers 2           // superframes have a header
#define k_option_block_sizes        4           // the blocks have several sizes; only with headers
#define k_option_doublings_shift    3           // where this number begins:
#define k_option_doublings          3           // 0 to 3: how often the number of blocks in a frame, 2 or 8, is doubled
#define k_option_weights_by_block   0x20        // a filter gives the weights for the lines of the block, else for those of a whole frame

// Brings the decoder its data: copies the next piece of a superframe to `copy`, which has room for 256 bytes, points `data` to it and
// sets `size` to its bytes. bits_fetch, which is the only one to call it, reads only what is in `copy`. Returns k_data_new_superframe
// if the piece begins a superframe, 0 if it goes on with one, or a negative number for an error. If there is no data `size` is 0, and
// bits_fetch does not ask then which of the first two the result is. Here it is asf_feed_decoder.
typedef long (__stdcall *data_callback)(byte **data, dword *size, void *context, byte *copy);

typedef struct s_bit_reader s_bit_reader;

struct s_bit_reader              // 0x138 bytes
{
	data_callback read;          // 0x0
	void *context;               // 0x4: for `read`
	s_decoder *decoder;          // 0x8
	dword header;                // 0xc: the first dword of the superframe, the header in its highest bits; 0 = superframe_begin has used
	                             //      it. In streams without headers a number that counts the superframes, from 0 to 0x3ff
	byte *superframe;            // 0x10: the first piece of the superframe, in `buffer`
	long superframe_size;        // 0x14: bytes of that piece
	byte *data;                  // 0x18: what comes next, in `buffer`
	long size;                   // 0x1c: bytes that are left there
	dword bits;                  // 0x20: the lowest bits_left bits are not read yet
	dword bits_left;             // 0x24
	long number;                 // 0x28: of the superframe, 0 to 15
	dword has_headers;           // 0x2c: 1 if k_option_superframe_headers is set, else 0
	dword is_first;              // 0x30: the next superframe may have any number
	byte buffer[0x100];          // 0x34: the piece of data that `read` has brought last
	long (__stdcall *get_bits)(s_bit_reader *bits, dword count, dword *value);   // 0x134: bits_peek, or without headers bits_peek_some
};
CHECK_SIZE(s_bit_reader, 0x138);

typedef struct s_blocks          // 0xd0 bytes: how a frame is cut into blocks
{
	long count;                  // 0x0: blocks that are known so far
	long sizes[16];              // 0x4: samples
	long starts[16];             // 0x44: samples from the beginning of the frame
	long field_84;               // -1 from the set-up on, as is the next one; nothing reads them
	long field_88;
	dword unknown_8c;            // nothing uses it
	long has_own_weights[16];    // 0x90: 1 = the block brings exponents or a filter of its own, 0 = it keeps the last ones
} s_blocks;
CHECK_SIZE(s_blocks, 0xd0);

// A window is the curve by which a block fades in or out where it overlaps its neighbor: a quarter of a sine wave. An oscillator
// calculates it value by value: the next sine is the one before the last plus step * cosine, the next cosine the one before the
// last minus step * sine. `step` is twice the sine of the angle between two values.
typedef struct s_oscillator { float sine, cosine, old_sine, old_cosine, step; } s_oscillator;
CHECK_SIZE(s_oscillator, 0x14);

typedef struct s_noise            // the random numbers of get_noise
{
	long last;                   // previous scaled value, subtracted from the new one
	long seed;
} s_noise;
CHECK_SIZE(s_noise, 0x8);

#define k_block_done 0x7fff        // s_channel::position: all of the block has been used

// What the decoder keeps for a channel. After the transform a block stands for twice as many samples as it has lines; its first half
// overlaps the block before it, its second half the block after it. The transform makes only `size` values: the samples from 0 to
// half the size are the upper half of them upward with the opposite sign, those up to 3 halves are all of them downward, and the rest is
// the lower half upward again.
struct s_channel                 // 0x70 bytes
{
	short *values;               // 0x0: as they were read, without those of the noise bands. They fill the end of the memory for the spectrum
	long *exponents;             // 0x4: by band
	byte *noise_flags;           // 0x8: by band: 1 = a noise band. Entry 0 is the number of noise bands instead
	float *band_levels;          // 0xc: by noise band: its level against that of the last one, which is 1
	long *band_gains;            // 0x10: by noise band, dB
	const word *codes;           // 0x14: the code tree of the values
	const word *runs;            // 0x18: the run and the level that each code stands for
	const word *levels;          // 0x1c
	dword value_count;           // 0x20: values to read for this block
	dword is_coded;              // 0x24: 0 = the block has no values for the channel. If the other one of a sum and a difference has
	                             //       some, RESTORE_STEREO (decoder.c) sets this to 1, too
	dword has_values;            // 0x28: one of the values is not 0; only counts for the first block of a stream (codec_drop_first_samples)
	float *weights;              // 0x2c: by line; in streams with exponents it points to these and is not used
	float *spectrum;             // 0x30
	long largest_exponent;       // 0x34
	short position;              // 0x38: of the next sample to hand out, from 0 to twice the block's size; or k_block_done
	word pad_3a;
	float *output_next;          // 0x3c: next sample when reading forward, one past it when reading backward
	short *overlap;              // 0x40: the lower 16 bits of the block before, where it fades out; the channels alternate
	short *overlap_signs;        // 0x44: the signs of these, a bit for each, 16 in a word, the first one highest
	short *overlap_next;         // 0x48: the place in `overlap` for the next sample
	s_oscillator fade;           // 0x4c: the window at the beginning of the block
	float *output;               // 0x60: the same memory as `spectrum`; the transform puts the samples there
	dword *unused_band_values;   // 0x64: nothing uses them
	float *weights_2;            // 0x68: the same as `weights`
	float divisor;               // 0x6c: the largest weight of the block, by which all are divided
};
CHECK_SIZE(s_channel, 0x70);

// The block that the exponents came with, compared with the block that is being decoded.
typedef struct s_block_ratio
{
	long ratio;                  // 0x0: its size divided by that of the block, times 64; so 64 = equal
	long log;                    // 0x4: the logarithm of this to the base 2; so 6 = equal
	long bands;                  // 0x8: its number of bands
} s_block_ratio;
CHECK_SIZE(s_block_ratio, 0xc);

// the first parameter of decoder_notice
enum e_notice { _notice_made, _notice_set_up, _notice_freed };

// s_codec::status
#define k_codec_clear       0
#define k_codec_running     1
#define k_codec_first_block 3      // set up, and the first block has not been finished yet

// s_codec::superframe_number
#define k_no_superframe (-2)       // none yet; no number follows on it

// s_codec::tree_index: which code trees. The names tell how many bits the stream has for each line, see s_codec::bits_per_line
#define k_tree_low    1            // less than 0.72, from 32,000 samples a second on
#define k_tree_middle 2            // less than 1.16, from 32,000 samples a second on
#define k_tree_high   3            // all others

// Bits of a superframe's header besides s_codec::carry_bits: its number (4), the number of its frames (4), and 3 more of the last field.
#define k_fixed_header_bits 11

// s_codec::windows: the tables by the number of samples in an overlap
enum e_window { _window_2048, _window_1024, _window_512, _window_256, _window_128, _window_64, k_window_count };

#define k_critical_bands 25        // bands into which hearing divides the frequencies, in g_critical_bands
#define k_band_edges   26          // places for each block size in s_codec::all_band_edges
#define k_filter_order 10          // numbers of a filter

// Sizes of the two tables of make_root_tables.
#define k_mantissas 0x1000
#define k_exponents 0x100

// A product of two floats. The parentheses around it matter: without them the compiler adds up products in another order than the original
// (docs/STEERED.md).
#define TIMES(a, b) ((a) * (b))

extern float g_root_mantissas[k_mantissas];                // x ^ (-1/4) for the upper 12 bits of a mantissa; make_root_tables sets both
extern float g_root_exponents[k_exponents];                // and for an exponent

// Returns x ^ (-1/4), from the two tables. Not for 0.
static __forceinline float get_root(float x)
{
	long bits = *(long *)&x;

	return TIMES(g_root_mantissas[(bits >> 11) & 0xfff], g_root_exponents[(bits >> 23) & 0xff]);
}

// What the decoder keeps for a stream: first the block that is being read, then the format, the shape of frames and blocks, and the
// memory that the channels share. Sizes of blocks and frames are in samples of one channel, which is also their number of lines. The
// fields whose names begin with all_ hold the values of all channels, or of all block sizes, one after the other.
struct s_codec                   // 0x430 bytes
{
	float gain_factor;           // 0x0: the factor for `gain`
	long superframe_number;      // 0x4: 0 to 15, in streams without headers 0 to 0x3ff; k_no_superframe
	long carry_bits;             // 0x8: the last field of a superframe's header has three bits more than this. It says how many bits at
	                             //      the beginning of the superframe still belong to the last frame of the superframe before
	long header_bits;            // 0xc: bits of the header: carry_bits + k_fixed_header_bits
	long header_dwords;          // 0x10: header_bits / 32, and the rest; nothing reads these two
	long header_bits_rest;       // 0x14
	dword superframe_bits;       // 0x18: nothing reads it
	long run;                    // 0x1c: zeros in front of the value just read
	short level;                 // 0x20: the value just read, without its sign; channel_read_values_to gives it the sign
	word pad_22;
	dword is_negative;           // 0x24: all bits set for a negative value, 0 for positive
	long last_index;             // 0x28: of the last value of the channel (channel_read_spectrum)
	long band_end;               // 0x2c: last line of the current band (channel_read_spectrum)
	dword has_noise;             // 0x30: noise takes the place of values that were left out
	float bits_per_sample;       // 0x34: of the stream, for a sample of one channel
	float bits_per_line;         // 0x38: the same, but 1.6 times as many if there are two channels
	dword level_bits;            // 0x3c: of a level that is written in full, 9 to 13
	dword level_mask;            // 0x40: as many ones; nothing reads it
	dword version;               // 0x44: 1 or 2
	dword status;                // 0x48: k_codec_
	dword single_block_drop;     // 0x4c: set for a nonsilent first block or a lost superframe. Nothing reads it.
	dword drops_next_block;      // 0x50: after a loss: as many samples as the next block has are not heard (block_finish)
	long sample_rate;            // 0x54: samples per second
	word channel_count;          // 0x58: 1 or 2
	word pad_5a;
	long sample_size;            // 0x5c: k_bytes_per_sample
	long block_samples;          // 0x60: the same as block_size
	dword has_superframe_headers; // 0x64: 1 if k_option_superframe_headers is set, else 0
	dword has_block_sizes;       // 0x68: 1 if the stream has headers and k_option_block_sizes is set, else 0
	dword has_weights_by_block;  // 0x6c: k_option_weights_by_block or 0. The decoder keeps the mask here
	long block_index;            // 0x70: zero-based index in this_frame
	short value_position;        // 0x74: where the next value goes; in channel_read_spectrum the line of the value just read
	word pad_76;
	dword reads_three_sizes;     // 0x78: the superframe begins: the sizes of the block before and of the block itself come too
	long exponents_size;         // 0x7c: size of the block that the exponents came with; 0 = none yet
	long max_blocks;             // 0x80: blocks in a frame at most
	long smallest_double;        // 0x84: twice the smallest block; nothing reads it, nor smallest_half
	long smallest_block;         // 0x88
	long smallest_half;          // 0x8c
	long size_count;             // 0x90: how many block sizes there are
	long size_index;             // 0x94: 0 = the block is the whole frame, 1 = half of it ...
	long double_block;           // 0x98: twice the block
	long block_size;             // 0x9c: lines in the block, half the sample count before overlap. Starts at frame_samples
	long half_block;             // 0xa0
	s_blocks last_frame;         // 0xa4
	s_blocks this_frame;         // 0x174
	s_blocks next_frame;         // 0x244: only its first block is known
	long frame_bits;             // 0x314: the logarithm of frame_samples to the base 2
	long double_frame;           // 0x318: twice the frame
	long frame_samples;          // 0x31c: samples per channel
	long half_frame;             // 0x320
	long first_line;             // 0x324: the lines from first_line to before last_line have values
	long last_line;              // 0x328
	long frame_first_line;       // 0x32c: the same two for a block as long as the frame
	long frame_last_line;        // 0x330
	dword has_exponents;         // 0x334: k_option_exponents: the weights come from exponents, else from filters
	dword is_sum_difference;     // 0x338: the channels are half the sum and half the difference of left and right
	dword tree_index;            // 0x33c: k_tree_
	float noise_level;           // 0x340: k_noise_share or k_noise_share_filters; channel_make_spectrum takes it only below first_line
	dword gain;                  // 0x344: of the block, dB
	float field_348;             // set to 0.5; nothing reads it
	float scale;                 // 0x34c: factor of the transform in version 1; version 2 takes 2 / block_samples
	long band_count;             // 0x350: bands of the block
	long *band_edges;            // 0x354: first line of each band, followed by the line just past the last band
	s_oscillator rising;         // 0x358: the window at the beginning of the block
	s_oscillator falling;        // 0x36c: that at its end; nothing uses it, falling_window takes its place
	long previous_size;          // 0x380: sizes of the previous, current and next blocks in samples per channel
	long size;                   // 0x384
	long next_size;              // 0x388
	long rise_begin;             // 0x38c: positions in the block (0 to twice its size) between which it fades in ...
	long rise_end;               // 0x390
	long fall_begin;             // 0x394: ... and out
	long fall_end;               // 0x398
	void *unused_allocation;     // 0x39c: codec_create sets it to null. Only codec_free checks and frees it.
	s_channel *channels;         // 0x3a0
	float *spectra;              // 0x3a4: the memory for the spectra of all channels
	long *all_exponents;         // 0x3a8
	long *band_counts;           // 0x3ac: band_count for each block size
	long *all_band_edges;        // 0x3b0: k_band_edges places for each block size
	short *overlap_memory;       // 0x3b4: s_channel::overlap and overlap_signs of all channels
	long samples_to_drop;        // 0x3b8: how many samples of each channel are not to be heard
	float noise_frequency;       // 0x3bc: Hz, where the noise begins
	long noise_band;             // 0x3c0: the first band that can be a noise band
	long noise_line;             // 0x3c4: where the noise begins in this block
	long field_3c8;              // 1 initially. NOISE_AT_16000 sets 3 above 0.5 bits per sample, NOISE_AT_11025 at 0.9 or more. Never read.
	long *noise_bands;           // 0x3cc: noise_band for each block size
	byte *all_noise_flags;       // 0x3d0
	float *all_band_levels;      // 0x3d4
	long *all_band_gains;        // 0x3d8
	dword *all_unused_band_values; // 0x3dc
	dword field_3e0;             // set to 0, as are 0x3f0 and 0x404; nothing reads them
	float *all_weights;          // 0x3e4
	dword frame_count;           // 0x3e8: frames begun so far; nothing reads it
	// Turns the values of a channel into its spectrum: channel_make_spectrum or codec_dequantize_low_rate. 0 = block_decode_directly
	// does without it.
	long (__stdcall *dequantize)(s_codec *codec, s_channel *channel, float *weights);   // 0x3ec
	dword field_3f0;             // 0, see field_3e0
	long (__stdcall *read_pair)(s_decoder *decoder, s_channel *channel, dword *bits_counted);   // 0x3f4: channel_read_pair
	long (__stdcall *write_samples)(s_codec *codec, short *to, short *count, dword unused);    // 0x3f8: one of the three in output*.c
	long (__stdcall *transform)(s_codec *codec, float *values, float scale, long *out);    // 0x3fc: inverse_transform
	void (__stdcall *fourier_transform)(float *values, long bits);   // 0x400: with SSE or without
	dword field_404;             // 0, see field_3e0
	s_noise noise;               // 0x408
	const float *windows[k_window_count];   // 0x410: tables for overlaps of 2048, 1024 ... 64 samples
	const float *rising_window;  // 0x428: the next value of the window at the beginning of the block
	const float *falling_window; // 0x42c: the end of the table for the window at its end, which is read backward
};
CHECK_SIZE(s_codec, 0x430);

// Returns a random number: about 5/16 of the next number of a simple generator (a linear congruential one) less the same of the number
// before.
static __forceinline long get_noise(s_codec *codec)
{
	long value, noise;

	codec->noise.seed = codec->noise.seed * 1664525 + 1013904223;
	value = codec->noise.seed >> 2;
	value += value >> 2;
	noise = value - codec->noise.last;
	codec->noise.last = value;
	return noise;
}

// s_decoder::state: what comes next
enum { _superframe_begins, _frame_begins, _block_begins, _block_decodes, _block_finishes, _block_finished };

// s_decoder::block_state
enum e_block { _block_header, _block_values, _block_spectrum };

// s_decoder::header_state: the part of a block's header that comes next
enum e_header
{
	_header_sizes,                // the sizes of blocks, and which channels are coded
	_header_gain,
	_header_noise_bands,          // which bands are noise bands
	_header_noise_gains,          // and how loud these are
	_header_has_exponents,        // s_blocks::has_own_weights
	_header_exponents,            // or filters
	_header_done
};

// s_decoder::pair_state: what channel_read_pair does next
#define k_pair_code    0           // reads a code
#define k_pair_in_full 3           // reads a run and a level in full, because the code said so

// The state of the decoder. The data can run out at any place; the functions then return k_decoder_no_data, and the states below
// tell the next call where to go on.
struct s_decoder                 // 0x1a0 bytes
{
	s_codec *codec;              // 0x0
	dword is_superframe_lost;    // 0x4: there is a gap before this superframe
	short frames_left;           // 0x8: in the superframe
	word pad_0a;
	dword *data;                 // 0xc: for decoder_read_own_data; nothing sets it
	word data_size;              // 0x10: bytes
	word pad_12;
	long state;                  // 0x14: _superframe_begins ... _block_finished
	long block_state;            // 0x18: e_block
	long header_state;           // 0x1c: e_header
	dword pair_state;            // 0x20: k_pair_
	short channel;               // 0x24: the next channel ...
	short index;                 // 0x26: ... and its next band or number, in the part that is being read
	long is_at_end;              // 0x28: data_callback had no data the last time
	dword is_frame_done;         // 0x2c: the block is the last one of its frame
	s_bit_reader bits;           // 0x30
	dword field_168, field_16c, field_170, field_174, field_178, field_17c, field_180;     // cleared; nothing else uses them
	dword field_184, field_188, field_18c, field_190, field_194;   // the same
	// Many functions have a parameter `bits_counted`: they add the number of bits that they read, but not for all parts. Nothing uses it.
	long (__stdcall *decode_block)(s_decoder *decoder, dword *bits_counted);   // 0x198: block_decode or block_decode_directly
	long (__stdcall *read_values)(s_decoder *decoder, s_channel *channels, dword *bits_counted);   // 0x19c: channel_read_values for one
	                             //        channel, else block_read_values
};
CHECK_SIZE(s_decoder, 0x1a0);

// ---- the code trees of values (tree_read_code): one for each k_tree_, and another for the second channel if it is a difference
// (channel_choose_tree). A code from k_code_pairs on stands for a run and a level, which the other two tables have for each such code.
#define k_code_in_full 0           // run and level follow in full
#define k_code_end     1           // only zeros from here on
#define k_code_pairs   2
// The two code trees of differences: between exponents, and between the gains of noise bands
extern const word g_exponent_codes[], g_noise_gain_codes[];
extern const word g_codes_low[], g_runs_low[], g_levels_low[];
extern const word g_codes_middle[], g_runs_middle[], g_levels_middle[];
extern const word g_codes_high[], g_runs_high[], g_levels_high[];
extern const word g_difference_codes_low[], g_difference_runs_low[], g_difference_levels_low[];
extern const word g_difference_codes_middle[], g_difference_runs_middle[], g_difference_levels_middle[];
extern const word g_difference_codes_high[], g_difference_runs_high[], g_difference_levels_high[];

// Gives a channel one of these trees: SET_CODE_TREE(channel, g_difference_, low) takes g_difference_codes_low and the two tables with it.
#define SET_CODE_TREE(channel, prefix, bits) \
	{ \
		(channel)->codes = prefix##codes_##bits; \
		(channel)->runs = prefix##runs_##bits; \
		(channel)->levels = prefix##levels_##bits; \
	}

// ---- sines and cosines for n = 64, 128 ... 2048 samples. g_sines_by_size[n / 128] has the values below; the number in a name is the
// angle in units of pi / (4 * n).
enum { _sin_1, _cos_1, _sin_3, _cos_3, _sin_4, _cos_4, _sin_8, _cos_8, _sin_2, _cos_2, _twice_sin_4, _sin_16, _cos_16 };
extern const float *const g_sines_by_size[];
extern const float g_window_64[], g_window_128[], g_window_256[], g_window_512[], g_window_1024[], g_window_2048[];   // where blocks overlap
// [n]: 10 ^ (-n / 16) * 2 ^ (n >> 2), for n from 0 to 71 (spectrum.c)
extern const float g_exponents_down[];

// ---- decoder.c: first what the parser calls
long __stdcall decoder_open(s_decoder_handle **out, void *context, data_callback read, word version, word superframe_samples,
	word sample_rate, word channels, word byte_rate, word superframe_size, word options, dword must_be_zero);
long __stdcall decoder_close(s_decoder_handle **out);
long __stdcall decoder_reset(s_decoder_handle *handle);
long __stdcall decoder_begin_superframe(s_decoder_handle *handle);
long __stdcall decoder_decode_block(s_decoder_handle *handle);
long __stdcall decoder_take_samples(s_decoder_handle *handle, word *count, short *to, dword size);
void __stdcall decoder_free(s_decoder *decoder);
s_decoder *__stdcall decoder_allocate(dword unused, dword unused_2);
long __stdcall superframe_reset(s_decoder *decoder);
long __stdcall superframe_begin(s_decoder *decoder);
long __stdcall superframe_decode_block(s_decoder *decoder, word *count);
long __stdcall superframe_take_samples(s_decoder *decoder, word *count, short *to, dword size);
long __stdcall block_decode(s_decoder *decoder, dword *bits_counted);
long __stdcall block_decode_directly(s_decoder *decoder, dword *bits_counted);
long __stdcall decoder_read_own_data(byte **data, dword *size, void *context, byte *copy);
long __stdcall decoder_set_up(s_decoder *decoder, dword version, dword superframe_samples, dword sample_rate, word channels,
	dword byte_rate, dword superframe_size, word options, dword must_be_zero, data_callback read, void *context,
	dword *out);
long __stdcall decoder_frame_samples(long sample_rate, dword bit_rate, long channels, long version);

// ---- codec_create.c, and codec_setup.c
dword decoder_return_zero(void);
void __stdcall decoder_notice(dword event, dword unused, dword unused_2);
void *__stdcall decoder_allocate_memory(dword size);
void __stdcall decoder_free_memory(void *memory);
void *__stdcall decoder_allocate_aligned(dword size, dword alignment);
void __stdcall decoder_free_aligned(void *memory);
s_codec *codec_create(void);
void __stdcall codec_free(s_codec *codec);
void __stdcall codec_set_up_channels(s_codec *codec);
dword __stdcall float_truncate(float value);
void __stdcall codec_set_band_edges(s_codec *codec);
long __stdcall codec_set_up_noise(s_codec *codec);
long __stdcall codec_set_up(s_codec *codec, dword version, long frame_samples, dword sample_rate, word channels,
	dword byte_rate, dword superframe_size, word options, word must_be_zero);

// ---- bit_reader.c
void __stdcall bits_initialize(s_bit_reader *bits, dword has_headers);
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
long __stdcall block_read_filters(s_decoder *decoder, dword *bits_counted);
long __stdcall block_read_noise_bands(s_decoder *decoder, dword *bits_counted);
void __stdcall block_noise_levels(s_decoder *decoder);
long __stdcall block_read_header(s_decoder *decoder, dword *bits_counted);

// ---- values.c
long __stdcall channel_read_pair(s_decoder *decoder, s_channel *channel, dword *bits_counted);
long __stdcall channel_read_values_to(s_decoder *decoder, s_channel *channel, long unused, long end, dword *bits_counted);
long __stdcall channel_read_values(s_decoder *decoder, s_channel *channel, dword *bits_counted);
long __stdcall block_read_values(s_decoder *decoder, s_channel *channels, dword *bits_counted);
long __stdcall channel_read_spectrum(s_codec *codec, s_decoder *decoder, s_channel *channel, dword *bits_counted);

// ---- spectrum.c, the two functions in src/dsound/audio_decoder.c, and channel_band_factor, which is in values.c
float __stdcall decoder_gain_factor(long gain);
float __stdcall channel_band_factor(s_codec *codec, s_channel *channel, long band);
#define k_noise_unit 1.862645149e-9f            // 2 ^ -29: brings the random numbers of get_noise to about -2.5 .. 2.5
// how loud the noise is that is mixed into values, against a value of 1: in streams with exponents, and in those with filters
#define k_noise_share         0.02f
#define k_noise_share_filters 0.04f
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
long __stdcall filter_to_weights(s_codec *codec, float *coefficients, s_channel *channel);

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
long __stdcall write_samples(s_codec *codec, short *to, short *count, dword unused);
long __stdcall channel_write_samples(s_codec *codec, s_channel *channel, short *to, short *count, long unused);
long __stdcall channel_save_overlap(s_codec *codec, s_channel *channel, long unused);
long __stdcall write_samples_16(s_codec *codec, short *to, short *count, dword unused);
long __stdcall channel_write_samples_16(s_codec *codec, s_channel *channel, short *to, short *count, dword unused);
long __stdcall stereo_write_samples_16(s_codec *codec, short *to, short *count, dword unused);

#ifdef __cplusplus
}
#endif
