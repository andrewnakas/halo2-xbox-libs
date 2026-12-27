// Shared declarations of the audio decoder library (src/wmadec): the stream file (header, packets, payloads),
// the reader interface between the file object and the parser, and the decoder's state.
#pragma once
#ifndef __cplusplus
#define inline __inline
#endif
#include "xl.h"

#ifdef __cplusplus
extern "C" {
#endif

void *__cdecl memcpy(void *, const void *, unsigned int);
void *__cdecl memset(void *, int, unsigned int);
int __cdecl memcmp(const void *, const void *, unsigned int);
void *__cdecl malloc(unsigned int);
void __cdecl free(void *);

// rounds to the nearest integer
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

typedef struct s_overlapped
{
	dword internal;
	dword internal_high;
	dword offset;
	dword offset_high;
	void *event;
} s_overlapped;

dword __stdcall SetFilePointer(void *file, long distance, long *distance_high, dword method);
int __stdcall ReadFile(void *file, void *buffer, dword size, dword *read, s_overlapped *overlapped);
int __stdcall GetOverlappedResult(void *file, s_overlapped *overlapped, dword *transferred, int wait);
dword __stdcall GetFileSize(void *file, dword *size_high);
int __stdcall CloseHandle(void *handle);
dword __stdcall GetLastError(void);
dword __stdcall WaitForSingleObject(void *handle, dword time);
int __stdcall SwitchToThread(void);
int __stdcall function_2d61cb(void *event);                 // signals the event
void __stdcall function_2d6426(dword time);                 // sleeps
void *__stdcall function_012280(dword size, dword tag);     // allocates
void __stdcall function_0122c0(void *memory, dword tag);    // frees

// ---- the parser of the stream file

// what the file object keeps of the stream's header (function_38812a)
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
	dword field_20;
	dword bit_rate;              // 0x24
} s_stream_info;

typedef struct s_stream s_stream;
typedef struct s_decoder s_decoder;
typedef struct s_codec s_codec;
typedef struct s_channel s_channel;

typedef struct s_decoder_handle { s_decoder *decoder; } s_decoder_handle;

#pragma pack(push, 2)
typedef struct s_attribute       // 0xe bytes
{
	short name_size;
	word *name;                  // 0x2
	short type;                  // 0x6
	short value_size;            // 0x8
	byte *value;                 // 0xa
} s_attribute;

typedef struct s_attribute_list  // 0x6 bytes
{
	short count;
	s_attribute *items;          // 0x2
} s_attribute_list;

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
#pragma pack(pop)

typedef struct s_packet_header   // 0x48 bytes, at 0xdc of the stream (function_3899c3)
{
	dword has_opaque_data;       // 0xdc
	dword parse_offset;          // 0xe0
	dword has_correction;        // 0xe4
	byte correction_size;        // 0xe8
	byte packet_length_type;     // 0xe9
	word unknown_ea;
	dword flags_offset;          // 0xec
	byte padding_type;           // 0xf0
	byte sequence_type;          // 0xf1
	word unknown_f2;
	dword has_many_payloads;     // 0xf4
	byte offset_size;            // 0xf8
	byte offset_type;            // 0xf9
	word unknown_fa;
	dword length_offset;         // 0xfc
	dword packet_length;         // 0x100
	dword sequence_offset;       // 0x104
	dword sequence;              // 0x108
	dword padding_offset;        // 0x10c
	dword padding;               // 0x110
	dword send_time;             // 0x114
	word send_duration;          // 0x118
	byte payload_length_type;    // 0x11a
	byte payload_length_size;    // 0x11b
	dword payload_flags_offset;  // 0x11c
	dword payload_count;         // 0x120
} s_packet_header;

typedef struct s_payload_header  // 0x24 bytes, at 0x124 of the stream (function_389dcb)
{
	word payload_offset;         // 0x124
	word payload_header_size;    // 0x126
	byte payload_stream;         // 0x128
	byte object_number;          // 0x129
	word unknown_12a;
	dword object_offset;         // 0x12c
	dword object_size;           // 0x130
	dword object_time;           // 0x134
	byte replicated_size;        // 0x138
	byte unknown_139;
	word payload_size;           // 0x13a
	word sub_payload_used;       // 0x13c
	word sub_payload_total;      // 0x13e
	byte sub_payload_state;      // 0x140
	byte is_compressed;          // 0x141
	byte sub_payload_size;       // 0x142
	byte unknown_143;
	word sub_payload_left;       // 0x144
	word unknown_146;
} s_payload_header;

struct s_stream                  // 0x160 bytes
{
	dword packet;                // 0x0: position of the current packet
	dword next_packet;           // 0x4
	dword first_packet;          // 0x8
	dword packet_size;           // 0xc
	dword field_10;
	dword packet_count;          // 0x14
	dword duration;              // 0x18
	dword preroll;               // 0x1c
	dword data_start;            // 0x20
	dword last_packet;           // 0x24
	word version;                // 0x28
	word unknown_2a;
	dword sample_rate;           // 0x2c
	dword byte_rate;             // 0x30
	dword block_size;            // 0x34
	word channels;               // 0x38
	word unknown_3a;
	dword block_samples;         // 0x3c
	word options;                // 0x40
	byte secret[0x64 - 0x42];    // 0x42
	dword secret_size;           // 0x64
	char protection[0x10];       // 0x68
	byte key_id[0x98 - 0x78];    // 0x78
	dword texts;                 // 0x98: position of the texts
	word title_size;             // 0x9c
	word author_size;            // 0x9e
	word copyright_size;         // 0xa0
	word description_size;       // 0xa2
	word rating_size;            // 0xa4
	word unknown_a6;
	s_attribute_list *attributes;   // 0xa8
	byte unknown_ac[0xb4 - 0xac];
	dword extra_size;            // 0xb4
	byte *extra;                 // 0xb8
	word stream_number;          // 0xbc
	word unknown_be;
	void *header_reader;         // 0xc0
	void *packet_reader;         // 0xc4
	dword state;                 // 0xc8
	dword read_position;         // 0xcc
	dword object_left;           // 0xd0
	dword is_new_block;          // 0xd4
	dword block_left;            // 0xd8

	s_packet_header header;      // 0xdc
	s_payload_header payload;    // 0x124
	dword payload_index;         // 0x148
	word data_offset;            // 0x14c
	word unknown_14e;
	dword is_protected;          // 0x150
	dword samples_done;          // 0x154
	s_decoder_handle *decoder;   // 0x158
	byte field_15c;
	byte field_15d;
	byte field_15e;
	byte unknown_15f;
};

dword __stdcall function_387cea(s_stream *stream, void *reader, dword position, dword size, byte **out);
dword __stdcall function_387ff7(s_stream **stream);
dword __stdcall function_3880de(s_stream **stream, void *reader);
dword __stdcall function_38812a(s_stream *stream, s_stream_info *info);
dword __stdcall function_388205(s_stream *stream, s_texts *texts);
dword __stdcall function_388463(s_stream *stream, dword time);
dword __stdcall function_388533(s_stream *stream);
dword __stdcall function_3886b0(s_stream *stream, short *left, short *right, dword count);
long __stdcall function_388777(byte **data, dword *size, void *stream, byte *copy);
dword __stdcall function_388aa9(s_stream *stream);
dword __stdcall function_388bb6(s_stream *stream, dword position, dword size, byte *to);
dword __stdcall function_3899c3(s_stream *stream);
dword __stdcall function_389dcb(s_stream *stream);

// ---- the decoder

typedef long (__stdcall *data_callback)(byte **data, dword *size, void *context, byte *copy);

typedef struct s_bit_reader s_bit_reader;

struct s_bit_reader              // 0x138 bytes
{
	data_callback read;          // 0x0
	void *context;               // 0x4
	s_decoder *decoder;          // 0x8
	dword packet_header;         // 0xc
	byte *packet;                // 0x10: the packet as the reader gave it
	long packet_size;            // 0x14
	byte *data;                  // 0x18
	long size;                   // 0x1c
	dword bits;                  // 0x20: the lowest bits_left bits are not read yet
	dword bits_left;             // 0x24
	long number;                 // 0x28: of the packet, 0 to 15
	dword has_packet_headers;    // 0x2c
	dword is_first;              // 0x30: the next packet may have any number
	byte buffer[0x100];          // 0x34
	long (__stdcall *get_bits)(s_bit_reader *bits, dword count, dword *value);   // 0x134
};

typedef struct s_blocks          // 0xd0 bytes: how a frame is cut into blocks
{
	long count;                  // 0x0
	long sizes[16];              // 0x4
	long starts[16];             // 0x44
	long field_84;
	long field_88;
	dword field_8c;
	union { dword field_90; long is_coded[16]; };   // 0x90: 1 = the block has its own exponents
} s_blocks;

struct s_channel                 // 0x70 bytes
{
	short *field_0;              // the values as they were read
	long *field_4;
	byte *field_8;
	dword *field_c;
	dword *field_10;
	const word *code_lengths;    // 0x14: the code tree
	const word *table_18;        // the run and the level of each code
	const word *table_1c;
	dword field_20;
	dword is_coded;              // 0x24
	dword field_28;
	long *field_2c;
	float *spectrum;             // 0x30
	dword field_34;
	short position;              // 0x38
	word unknown_3a;
	float *spectrum_middle;      // 0x3c
	short *samples;              // 0x40
	short *overlap;              // 0x44
	short *field_48;
	union                        // the oscillator behind the window (function_38baf0)
	{
		struct { dword field_4c, field_50, field_54, field_58, field_5c; };
		struct { float sine, cosine, old_sine, old_cosine, step; };   // 0x4c
	};
	float *output;               // 0x60
	dword *field_64;
	long *field_68;
	float field_6c;
};

typedef struct s_block_ratio     // the block that brought the exponents, against the block being decoded
{
	long ratio;                  // 0x0: 64 = the same size
	long log;                    // 0x4: log2 of it
	long bands;                  // 0x8: bands of the older block
} s_block_ratio;

struct s_codec
{
	float gain;                  // 0x0
	long packet_number;          // 0x4
	long field_8;
	long field_0c;               // 0xc: field_8 + 11
	long field_10;               // 0x10: field_0c / 32 and % 32
	long field_14;
	dword packet_bits;           // 0x18
	long run;                    // 0x1c: zeros before the value just read
	short level;                 // 0x20: size of the value just read
	word unknown_22;
	dword is_negative;           // 0x24
	long last_index;             // 0x28
	long band_end;               // 0x2c: last line of the band
	dword field_30;
	float bits_per_sample;       // 0x34
	float bits_per_line;         // 0x38: the same, more for two channels
	dword noise_bits;            // 0x3c: 9 to 13
	dword noise_mask;            // 0x40
	dword field_44;
	dword status;                // 0x48
	dword field_4c, field_50;
	long sample_rate;            // 0x54
	word channel_count;          // 0x58
	word unknown_5a;
	long sample_size;            // 0x5c: 2
	long block_samples;          // 0x60
	dword has_packet_headers;    // 0x64
	dword field_68;
	dword field_6c;
	long block_index;            // 0x70
	short field_74;
	word unknown_76;
	dword field_78;
	long field_7c;
	long max_blocks;             // 0x80: blocks in a frame at most
	long field_84, field_88, field_8c;   // the smallest block: twice, once, half
	long size_count;             // 0x90: number of block sizes
	long size_index;             // 0x94: 0 = the whole frame, 1 = half of it ...
	long field_98;               // twice the block
	long field_9c;               // the block
	long field_a0;               // half the block
	s_blocks blocks;             // 0xa4
	s_blocks next_blocks;        // 0x174
	s_blocks later_blocks;       // 0x244
	long frame_bits;             // 0x314: log2 of the frame
	long field_318;              // twice the frame
	long frame_samples;          // 0x31c
	long field_320;              // half the frame
	long first_line;             // 0x324
	long last_line;              // 0x328
	long frame_first_line;       // 0x32c: both for a block as long as the frame
	long frame_last_line;        // 0x330
	dword field_334;
	dword field_338;
	dword table_index;           // 0x33c
	float field_340;
	dword field_344;
	float field_348;
	float scale;                 // 0x34c
	long field_350;
	long *band_edges;            // 0x354: of the block's size
	union
	{
		struct { dword field_358, field_35c, field_360, field_364, field_368; };
		struct { float sine, cosine, old_sine, old_cosine, step; };   // 0x358
	};
	float field_36c, field_370, field_374, field_378, field_37c;
	long field_380;              // sizes of the block before, this block and the one behind it
	long field_384;
	long field_388;
	long field_38c;              // where the overlap with the block before begins and ends
	long field_390;
	long field_394;
	long field_398;
	void *field_39c;
	s_channel *channels;         // 0x3a0
	float *spectra;              // 0x3a4
	long *field_3a8;
	long *band_counts;           // 0x3ac: for each block size
	long *all_band_edges;        // 0x3b0: 26 for each block size
	short *samples;              // 0x3b4
	long samples_to_drop;        // 0x3b8
	float noise_frequency;       // 0x3bc: where the noise begins
	long field_3c0;
	long field_3c4;
	long field_3c8;
	long *field_3cc;             // first band with noise for each block size
	byte *field_3d0;
	dword *field_3d4;
	dword *field_3d8;
	dword *field_3dc;
	dword field_3e0;
	long *field_3e4;
	dword frame_count;           // 0x3e8
	long (__stdcall *dequantize)(s_codec *codec, s_channel *channel, long *values);   // 0x3ec
	dword field_3f0;
	long (__stdcall *field_3f4)(s_decoder *decoder, s_channel *channel, dword *size);   // reads run and level
	long (__stdcall *field_3f8)(s_codec *codec, short *to, short *count, dword);
	long (__stdcall *transform)(s_codec *codec, float *values, float scale, long *);  // 0x3fc
	void (__stdcall *field_400)(float *values, long bits);   // 0x400
	dword field_404;
	union { qword field_408; struct { long last_noise, noise_seed; }; };   // 0x408
	const float *windows[6];     // 0x410: for each block size
	const float *window;         // 0x428
	const float *old_window;     // 0x42c
};

struct s_decoder                 // 0x1a0 bytes
{
	s_codec *codec;              // 0x0
	dword is_packet_lost;        // 0x4
	short frames_left;           // 0x8
	word unknown_0a;
	dword *data;                 // 0xc
	word data_size;              // 0x10
	word unknown_12;
	long state;                  // 0x14
	long block_state;            // 0x18
	long header_state;           // 0x1c
	dword field_20;
	short channel;               // 0x24
	short field_26;
	long is_at_end;              // 0x28
	dword is_frame_done;         // 0x2c
	s_bit_reader bits;           // 0x30
	dword field_168, field_16c, field_170, field_174, field_178, field_17c, field_180;
	dword field_184, field_188, field_18c, field_190, field_194;
	long (__stdcall *decode_block)(s_decoder *decoder, dword *size);   // 0x198
	long (__stdcall *read_values)(s_decoder *decoder, s_channel *channels, dword *size);   // 0x19c
};

// the interface to the parser
long __stdcall function_38a0c5(s_decoder_handle **out, void *context, data_callback read, word version, word block_samples,
	word sample_rate, word channels, word byte_rate, word block_size, word options, dword field_28);
long __stdcall function_38a13f(s_decoder_handle **handle);
long __stdcall function_38a16b(s_decoder_handle *handle);
long __stdcall function_38a189(s_decoder_handle *handle);
long __stdcall function_38a1a7(s_decoder_handle *handle);
long __stdcall function_38a1cc(s_decoder_handle *handle, word *count, short *to, dword size);
dword __stdcall function_3901a2(float value);

void __stdcall function_38a1f6(s_decoder *decoder);
s_decoder *__stdcall function_38a21a(dword, dword);
void __stdcall function_38a2d3(s_codec *codec);
long __stdcall function_38a4af(s_decoder *decoder);
long __stdcall function_38a4e3(s_decoder *decoder);
long __stdcall function_38a6bd(s_decoder *decoder, word *count);
long __stdcall function_38a855(s_decoder *decoder, word *count, short *to, dword size);
long __stdcall function_38a886(s_decoder *decoder, dword *size);
long __stdcall function_38aaef(s_decoder *decoder, long size, long first, long second);
long __stdcall function_38abac(s_decoder *decoder, dword *size);
long __stdcall function_38ae2a(byte **data, dword *size, void *context, byte *copy);
long __stdcall function_38ae77(s_decoder *decoder, dword version, dword block_samples, dword sample_rate, word channels,
	dword byte_rate, dword block_size, word options, dword field_28, data_callback read, void *context, dword *out);
long __stdcall function_38b086(long sample_rate, dword bit_rate, long channels, long version);

dword function_38b17f(void);
void __stdcall function_38b182(dword, dword, dword);
void *__stdcall function_38b185(dword size);
void __stdcall function_38b192(void *memory);
s_codec *function_38b19f(void);
void __stdcall function_38b43f(s_codec *codec);
void __stdcall function_38b555(s_codec *codec);
long __stdcall function_38baf0(s_codec *codec, s_channel *channel, short *to, short *count, long unused);
void __stdcall function_38c440(s_codec *codec);
void __stdcall function_38c4c0(s_codec *codec, word *count, word size, byte *to);
float __stdcall decoder_gain_factor(long step);
float __stdcall function_38c146(s_codec *codec, s_channel *channel, long band);
long __stdcall function_38c180(s_codec *codec, s_decoder *decoder, s_channel *channel, dword *size);
void __stdcall function_38c519(short *values, long count, s_channel *channel, dword);
void __stdcall function_38c557(float *spectrum, long count, s_channel *channel, dword);
void __stdcall function_38c773(s_codec *codec, word *count);
long __stdcall function_38ca58(s_codec *codec, word *count, short *to, dword size);
long __stdcall function_38caf0(s_codec *codec, dword version, long frame_samples, dword sample_rate, word channels,
	dword byte_rate, dword block_size, word options, dword field_28);
void __stdcall function_38ce1a(s_bit_reader *bits, dword has_packet_headers);
void __stdcall function_38ce55(s_bit_reader *bits);
long __stdcall function_38ce6e(s_bit_reader *bits, dword *left);
void __stdcall function_38cffa(s_bit_reader *bits);
long __stdcall function_38d1cd(s_bit_reader *bits, dword count);
long __stdcall function_38d3c3(s_codec *codec, s_channel *channel, long unused);
long __stdcall function_38fb92(s_decoder *decoder, dword *size);
long __stdcall function_38d059(s_bit_reader *bits, dword count, dword *value);
long __stdcall function_38d0da(s_bit_reader *bits, dword count, dword *value);
long __stdcall function_38ddff(s_codec *codec, s_channel *channel, short *to, short *count, dword);
long __stdcall function_38ca0c(s_codec *codec, short *to, short *count, dword);
long __stdcall function_38d15e(s_bit_reader *bits, dword count);
long __stdcall function_38d2e5(s_bit_reader *bits, dword count, dword *value);
long __stdcall function_38bdfe(s_codec *codec);
void __stdcall function_38c069(s_codec *codec, long);
long __stdcall function_38f400(s_codec *codec, short *to, short *count, dword);
long __stdcall function_38f46b(s_decoder *decoder, s_channel *channel, dword *size);
long __stdcall function_38f5c2(s_decoder *decoder, s_channel *channel, long first, long end, dword *size);
void __stdcall function_38f63f(s_decoder *decoder, s_channel *channel);
long __stdcall function_38f70e(s_decoder *decoder, dword *size);
long __stdcall function_38f83c(s_decoder *decoder, dword *size);
void __stdcall function_38fa5c(s_decoder *decoder);
long __stdcall function_390118(s_decoder *decoder, s_channel *channel, dword *size);
long __stdcall function_390138(s_decoder *decoder, s_channel *channels, dword *size);
void __stdcall function_3901ab(s_codec *codec, s_channel *channel, long *edges, long *old_edges, s_block_ratio ratio);
long __stdcall function_390507(s_codec *codec);
void __stdcall function_390887(s_codec *codec, s_channel *channel);
long __stdcall function_39091b(s_codec *codec, s_channel *channel, long *values);
void __stdcall function_390ef1(float *values, long bits);
void __stdcall function_3911d1(float *values, long bits);
long __stdcall function_3913cd(s_codec *codec, float *values, float scale, long *);
void __stdcall function_391656(s_codec *codec, float *a, float *b, float *to, long count);
void __stdcall function_3916ae(s_codec *codec, float *a, long a_count, float *b, long b_count, float *to, long *count);
void __stdcall function_3917c1(s_codec *codec, float *a, long a_count, float *b, long b_count, float *to, long *count);
void __stdcall function_3918c0(s_codec *codec, byte *indices, float *sums, float *differences, long count);
void __stdcall function_3919e6(s_codec *codec, byte *indices, float *to, long count);
void __stdcall function_391a1c(s_codec *codec);
void __stdcall function_391a77(long i, const float *filter, float *to, long n, float x, float y);
long __stdcall function_391ca6(s_codec *codec, float *values, s_channel *channel);
long __stdcall function_392447(const word *tree, s_bit_reader *bits, dword *length, dword *value, dword *rest);

#ifdef __cplusplus
}
#endif
