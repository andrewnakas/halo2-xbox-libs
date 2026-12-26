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

	// the header of a packet (function_3899c3)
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

	// the header of a payload (function_389dcb)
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
	dword payload_index;         // 0x148
	word data_offset;            // 0x14c
	word unknown_14e;
	dword is_protected;          // 0x150
	dword samples_done;          // 0x154
	s_decoder *decoder;          // 0x158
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
dword __stdcall function_388b7d(dword low, dword high);
dword __stdcall function_388bb6(s_stream *stream, dword position, dword size, byte *to);
dword __stdcall function_3899c3(s_stream *stream);
dword __stdcall function_389dcb(s_stream *stream);

// ---- the decoder's interface (38a0c5 ... 38a1f6)

typedef long (__stdcall *data_callback)(byte **data, dword *size, void *context, byte *copy);

long __stdcall function_38a0c5(s_decoder **out, void *context, data_callback read, word version, word block_samples,
	word sample_rate, word channels, word byte_rate, word block_size, word options, dword field_28);
long __stdcall function_38a13f(s_decoder **decoder);
long __stdcall function_38a16b(s_decoder *decoder);
long __stdcall function_38a189(s_decoder *decoder);
long __stdcall function_38a1a7(s_decoder *decoder);
long __stdcall function_38a1cc(s_decoder *decoder, word *count, short *to, dword size);
dword __stdcall function_3901a2(float value);

#ifdef __cplusplus
}
#endif
