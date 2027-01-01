// The program about the coder of the ticket messages (ASN.1, src/xonline/asn1_*.cpp) by itself. The messages of a logon have few kinds of values, and none at the
// limits where one takes a byte more. So here are values on both sides of each limit: they are written, noted as bytes, and read again. Begin with coded_values.
#include "made_up_service.h"
#include "xonline_asn1.h"

enum { k_enough = 0x900, k_short = 300 };              // bytes: room for each message here; longer strings than k_short go into a buffer of that size
static byte g_room[0x8000];                            // for the coder and for what it writes
static s_arena g_arena;
static s_asn_module g_module;
static s_encoder *g_encoder;
static s_decoder *g_decoder;

// Begins a new message by these rules. size: of a buffer of our own for it, or 0 for one that the coder makes.
static void begin(dword rules, dword size)
{
	static byte own[k_enough];
	const s_arena arena = { g_room, g_room + sizeof(g_room), g_room };
	g_arena = arena;
	memset(g_room, 0xcd, sizeof(g_room));
	asn1_init_module(&g_module, 0, rules, 0, 0, 0, 0, 0, 0, 0);
	if (asn1_encoder_create(&g_arena, &g_module, &g_encoder, size != 0 ? own : 0, size, 0) != 0)
		note("there is no encoder");
}

// Notes what was written, and gets ready to read it.
static void end_writing(const char *what, long good)
{
	char text[64];
	dword size;
	asn1_finish_encoding(g_encoder);
	size = g_encoder->length;
	strcpy(text, what);
	note("%s: %u, error %x, %u bytes, room for %u", what, good, g_encoder->error, size, g_encoder->size);
	if (size <= 24)
		note_bytes(text, g_encoder->buffer, size);
	else
		note_digest(text, g_encoder->buffer, size);
	if (asn1_decoder_create(&g_arena, &g_module, &g_decoder, g_encoder->buffer, size, 0) != 0)
		note("there is no decoder");
}

// Notes how the reading has ended.
static void end_reading(long good)
{
	asn1_finish_decoding(g_decoder);
	note("read: %u, error %x, %u bytes", good, g_decoder->error, g_decoder->length);
}

// ---- tags

static void tags()
{
	static const dword k_numbers[] = { 0, 1, 30, 31, 32, 127, 128, 129, 0x3fff, 0x4000, 0x4001, 0x1fffff, 0x200000, 0x200001, 0xfffffff };
	static const dword k_classes[] = { 0, 0x40000000, 0x80000000, 0xc0000000, 0x80000000 | k_tag_constructed };
	for (dword kind : k_classes)
		for (dword number : k_numbers)
		{
			dword found = 1;
			long constructed = -1, good;
			begin(k_rules_der, 0);
			good = asn1_write_tag(g_encoder, kind | number) && asn1_write_length(g_encoder, 0);
			end_writing("a tag", good);
			good = asn1_peek_tag(g_decoder, &found);
			note("the next tag: %u, %x", good, found);
			good = asn1_read_tag(g_decoder, kind | number, number & 1 ? &constructed : 0);
			note("this one: %u, constructed %x", good, constructed);
			g_decoder->at = g_decoder->buffer;
			end_reading(asn1_read_tag(g_decoder, kind | (number ^ 1), 0));             // another one is wanted
		}
}

// ---- numbers

static void numbers()
{
	for (dword bits = 0; bits <= 32; bits++)
		for (long beside = -1; beside <= 1; beside++)
			for (long sign = 1; sign >= -1; sign -= 2)
			{
				dword value = (bits < 32 ? 1u << bits : 0) + beside, found = 0x55555555;
				long signed_value = sign * (long)value, signed_found = 0x55555555;
				begin(k_rules_der, 0);
				asn1_write_unsigned(g_encoder, k_tag_integer, value);
				asn1_write_int(g_encoder, k_tag_integer, signed_value);
				end_writing("two numbers", asn1_write_bool(g_encoder, k_tag_boolean, (byte)beside));
				long good = asn1_read_unsigned(g_decoder, k_tag_integer, &found) && asn1_read_int(g_decoder, k_tag_integer, &signed_found);
				note("%u and %d", found, signed_found);
				end_reading(good);
			}
}

// Lengths by themselves, also those of contents that would never fit into a message here.
static void lengths()
{
	static const dword k_lengths[] = { 0, 127, 128, 255, 256, 0xffff, 0x10000, 0xffffff, 0x1000000, 0x12345678, 0xfedcba98 };
	for (dword length : k_lengths)
		for (dword bytes = length < 0x80 ? 1 : length < 0x100 ? 2 : length < 0x10000 ? 3 : length < 0x1000000 ? 4 : 5; bytes <= 5; bytes++)
		{
			begin(k_rules_der, 0);
			long good = asn1_encoder_reserve(g_encoder, 8);
			asn1_put_length(g_encoder, length, bytes);
			end_writing("a length", good);
		}
}

// ---- bytes, by all three rules

// As many bytes of a made-up text.
static const byte *some_bytes(dword size)
{
	static byte data[2100];
	for (dword i = 0; i < size; i++)
		data[i] = (byte)(1 + (i * 7 ^ i >> 5) % 250);
	return data;
}

static void strings()
{
	static const dword k_sizes[] = { 0, 1, 2, 3, 4, 126, 127, 128, 129, 254, 255, 256, 257, 999, 1000, 1001, 1900 };
	static const dword k_rules[] = { k_rules_der, k_rules_ber, k_rules_cer };
	for (dword rules : k_rules)
		for (dword size : k_sizes)
		{
			s_bytes bytes = { 0x55, 0 };
			char *text = 0;
			dword mark = 0;
			byte *end = 0;
			s_decoder *inner = 0;
			const dword room = size > k_short ? k_enough : 0;
			begin(rules, room);
			long good = asn1_begin_structure(g_encoder, k_tag_sequence, &mark) && asn1_write_bytes(g_encoder, k_tag_octet_string, size, some_bytes(size))
				&& asn1_end_structure(g_encoder, mark);
			end_writing("a structure", good);
			good = asn1_open_structure(g_decoder, k_tag_sequence, &inner, &end) && asn1_read_bytes(inner, k_tag_octet_string, &bytes);
			note_digest("its bytes", bytes.data, good ? bytes.length : 0);
			if (good)
				note("is there more: %u", asn1_has_more(inner, end));
			end_reading(good && asn1_close_structure(g_decoder, inner, end));

			begin(rules, room);                                // longer ones go in parts
			end_writing("a long string", asn1_write_long_bytes(g_encoder, k_tag_octet_string, size, some_bytes(size)));
			good = asn1_read_byte_string(g_decoder, k_tag_octet_string, &bytes, 0);
			note_digest("joined", bytes.data, good ? bytes.length : 0);
			end_reading(good);
			g_decoder->at = g_decoder->buffer;
			good = asn1_read_byte_string(g_decoder, k_tag_octet_string, &bytes, 1);           // the first part, where it lies in the message
			note_digest("in its place", bytes.data, good ? bytes.length : 0);
			end_reading(good);

			begin(rules, room);
			end_writing("a text", asn1_write_bytes(g_encoder, k_tag_general_string, size, some_bytes(size)));
			good = asn1_read_string(g_decoder, k_tag_general_string, &text);
			note("its letters: %u", good ? asn1_string_length(text) : 0);
			end_reading(good);
		}
	// into a buffer of our own, which is just large enough, or one byte too small
	for (dword size = 9; size <= 12; size++)
	{
		begin(k_rules_der, size);
		long good = asn1_write_bytes(g_encoder, k_tag_octet_string, 8, some_bytes(8));
		note("into %u bytes: %u, error %x", size, good, g_encoder->error);
	}
}

// ---- bits

static void bits()
{
	static const dword k_counts[] = { 1, 2, 7, 8, 9, 15, 16, 17, 31, 32, 33, 1000 };
	// a string in parts: each begins where the last one has ended, anywhere in a byte. By these rules a structure of open length can hold them
	for (dword first : k_counts)
		for (dword second : k_counts)
		{
			s_bits found = { 0x55, 0 };
			dword mark = 0;
			begin(k_rules_der, 0);
			long good = asn1_begin_structure(g_encoder, k_tag_bit_string, &mark) && asn1_write_bits(g_encoder, k_tag_bit_string, first, some_bytes(200))
				&& asn1_write_bits(g_encoder, k_tag_bit_string, second, some_bytes(200) + 1) && asn1_end_structure(g_encoder, mark);
			end_writing("bits in parts", good);
			good = asn1_read_bit_string(g_decoder, k_tag_bit_string, &found, 0);
			note_digest("joined", found.data, good ? (found.length + 7) / 8 : 0);
			note("%u bits", found.length);
			end_reading(good);
			g_decoder->at = g_decoder->buffer;
			good = asn1_read_bit_string(g_decoder, k_tag_bit_string, &found, 1);
			note_digest("in their place", found.data, good ? (found.length + 7) / 8 : 0);
			end_reading(good);
			begin(k_rules_der, 0);
			end_writing("bits", asn1_write_bits(g_encoder, k_tag_bit_string, first, some_bytes(200)));
			good = asn1_read_bits(g_decoder, k_tag_bit_string, &found);
			note_digest("the same", found.data, good ? (found.length + 7) / 8 : 0);
			end_reading(good);
		}
	// from any place to any other one
	for (dword to = 0; to < 18; to++)
	{
		byte out[0x400];
		memset(out, 0, sizeof(out));
		for (dword from = 0; from < 18; from++)
			for (dword count = 0; count < 27; count++)
				asn1_copy_bits(out + (from * 27 + count) % 100 * 8, to, some_bytes(16), from, count);
		note_digest("moved bits", out, sizeof(out));
	}
}

// ---- times

static void times()
{
	static const s_asn1_time k_times[] = {
		{ 2004, 11, 9, 0, 0, 0, 0, 1, 0 }, { 1999, 12, 31, 23, 59, 59, 999, 1, 0 }, { 2005, 1, 1, 1, 1, 1, 100, 0, 0 }, { 2005, 1, 1, 1, 1, 1, 120, 0, 60 },
		{ 2005, 1, 1, 1, 1, 1, 123, 0, 90 }, { 2005, 1, 1, 1, 1, 1, 10, 0, -60 }, { 2005, 1, 1, 1, 1, 1, 1, 0, -90 }, { 2005, 1, 1, 1, 1, 1, 0, 0, 59 },
		{ 2005, 1, 1, 1, 1, 1, 0, 0, -1 }, { 2005, 1, 1, 1, 1, 1, 0, 0, 840 } };
	static const char *const k_texts[] = { "2004110923", "200411092359", "20041109235958", "2004110923Z", "2004110923.5Z", "2004110923,25", "200411092359.75+01",
		"200411092359.1234567Z", "20041109235958.1234Z", "20041109235958.12-0130", "20041109235958+0530", "20041109235958x", "200411092", "2004110923.123456789",
		"20041109235958.5Zx" };
	for (const s_asn1_time &time : k_times)
	{
		s_asn1_time found;
		memset(&found, 0, sizeof(found));
		begin(k_rules_der, 0);
		end_writing("a time", asn1_write_time(g_encoder, k_tag_generalized_time, &time));
		long good = asn1_read_time(g_decoder, k_tag_generalized_time, &found);
		note_bytes("it is", &found, sizeof(found));
		end_reading(good);
	}
	for (const char *text : k_texts)
	{
		s_asn1_time found;
		char copy[32] = "";                            // with zeros behind the text
		strcpy(copy, text);
		memset(&found, 0, sizeof(found));
		note("%s: %u", text, asn1_text_to_time(&found, copy));
		note_bytes("it is", &found, sizeof(found));
	}
}

void coded_values()
{
	tags();
	numbers();
	lengths();
	strings();
	bits();
	times();
}
