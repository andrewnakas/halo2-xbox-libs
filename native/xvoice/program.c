// Runs the two voice codecs as the voice engine does (src/xvoice/voice_codecs.cpp). A case begins with a number that says which part runs:
//   0  the encoder of the chat codec, for frames of 160 or 320 samples
//   1  its decoder, for packets that the test sends
//   2  the encoder of the speech codec, in one of its formats
//   3  its decoder, for blocks that the test sends
//   4  functions that the codecs have, but never call with the settings of the voice engine
//   5  one function of the list in program_calls.cpp
//   6  a codec is made while there is not enough memory
//   7  the chat codec is tested with both accepted and refused arguments
//   8  whether the runs of the speech codec behind this one also tell all memory that the codec has, see put_kept
//   9  frame and packet sizes for voice mail
//  10  collect speech before the first packet and read empty packets
#include "message.h"
#include "rounding.h"
#include "compare_values.h"
#include "chat_codec.h"
#undef MIN
#undef MAX
#include "wmav_lib.h"

// Blocks that were given out and have not come back, and how many more requests there are up to the one that is refused; 0: none is.
static uint32_t g_blocks, g_until_refusal, g_noise_bytes;
static void *g_given_out[256];                 // their addresses, the oldest first
static uint32_t g_sizes[256];                  // and their sizes
static uint32_t g_tells_kept;                  // see part 8

// What a port gives: memory. The sources clear it themselves where they need zeros.
void *XMemAlloc(unsigned long size, unsigned long attributes)
{
	void *block;

	if ((attributes & 0xffff) == k_chat_memory_noise)
		g_noise_bytes = size;
	if (g_until_refusal != 0 && --g_until_refusal == 0)
		return NULL;
	block = malloc(size);
	if (block == NULL || g_blocks >= 256)
		give_up("no memory");
	memset(block, 0xcd, size);
	g_sizes[g_blocks] = size;
	g_given_out[g_blocks++] = block;
	return block;
}

// Addresses at which there is no block are only counted: the speech codec has some if it could not be made.
static uint32_t g_strange_addresses;

void XMemFree(void *memory, unsigned long attributes)
{
	uint32_t i;

	(void)attributes;
	for (i = 0; i < g_blocks && g_given_out[i] != memory; i++)
		;
	if (i == g_blocks)
	{
		g_strange_addresses += memory != NULL;
		return;
	}
	g_blocks--;
	memmove(&g_given_out[i], &g_given_out[i + 1], (g_blocks - i) * sizeof(g_given_out[0]));
	memmove(&g_sizes[i], &g_sizes[i + 1], (g_blocks - i) * sizeof(g_sizes[0]));
	free(memory);
}

// Answers with all blocks that are in use, if the test wants that: their number, the address and the size of each, and what is in them. The test knows by these
// addresses which words of a block are addresses, too.
static void put_kept(void)
{
	uint32_t i, size = sizeof(uint32_t), *kept;
	unsigned char *to;

	if (!g_tells_kept)
		return;
	for (i = 0; i < g_blocks; i++)
		size += 2 * sizeof(uint32_t) + g_sizes[i];
	kept = (uint32_t *)malloc(size);
	if (kept == NULL)
		give_up("no memory");
	kept[0] = g_blocks;
	to = (unsigned char *)&kept[1 + 2 * g_blocks];
	for (i = 0; i < g_blocks; i++)
	{
		kept[1 + 2 * i] = (uint32_t)(size_t)g_given_out[i];
		kept[2 + 2 * i] = g_sizes[i];
		memcpy(to, g_given_out[i], g_sizes[i]);
		to += g_sizes[i];
	}
	put_block(kept, size);
	free(kept);
}

void call_single(void);
int chat_encoder_create(s_chat_codec **codec, dword mode);
int __stdcall chat_decoder_open(s_chat_codec **codec, dword want_parameters);
int __stdcall chat_encoder_close(s_chat_codec **codec);
int __stdcall chat_decoder_close(s_chat_codec **codec);
int chat_codec_get_info(s_chat_codec_info *info);

HRESULT speech_encoder_create(s_wmav_encoder **out);
HRESULT speech_encoder_init_format(s_wmav_format *format, dword samples_per_second, word channels, dword bytes_per_second, word buffer_packets, int mode);
HRESULT speech_encoder_set_up(void *handle, s_wmav_format *format);
HRESULT speech_encoder_encode(void *handle, const void *samples_in, dword input_size, dword *used, int64 time, byte *packet, dword packet_size,
	dword *written, int *samples, int64 *packet_time, short *output, dword output_size, dword *output_written, void *reserved);
HRESULT speech_encoder_flush(void *handle, byte *packet, dword packet_size, dword *written, int *samples, int64 *packet_time, short *output,
	int output_size, dword *output_written, void *reserved);
void speech_encoder_delete(s_wmav_encoder *encoder);
HRESULT speech_decoder_create(s_wmav_decoder **out);
HRESULT speech_decoder_init(s_wmav_decoder *decoder, s_wmav_format *format);
HRESULT speech_decoder_decode(s_wmav_decoder *decoder, byte *data, dword size, dword *used, int new_packet, int64 time, dword *samples);
HRESULT speech_decoder_get_samples(s_wmav_decoder *decoder, dword *samples, short *out, dword size, dword *written, int64 *time);
HRESULT speech_decoder_begin_flush(s_wmav_decoder *decoder);
HRESULT __stdcall speech_decoder_reset(s_wmav_decoder *decoder);
void speech_decoder_delete(s_wmav_decoder *decoder);
dword speech_samples_to_bits(dword samples, dword samples_per_second, dword bits_per_second);
void lag_search_candidates(const float *target, const float *excitation, const float *filter, int count, int low, int high, float *lags, int number,
	float *values);
void correlate_with_response(float *out, const float *target, const float *impulse, short count);
void window_two_pulses(short code, short size, float *out);

#define k_packet 8                        // bytes of a frame of the chat codec
#define k_most_parameters 25

// Answers with the numbers of an effect that a mask can change; EFFECT_VALUES in tests/test_xvoice.py has their places.
static void put_effect(const s_voice_effect_block *effect)
{
	const float values[] = { effect->pitch_factor, effect->envelope_scale, effect->robot_frequency, effect->robot_factor, effect->whisper_voicing };

	put_block(values, sizeof(values));
}

// The message: whether there is a voice mask, whether a frame has only the 160 samples that the codec itself works with, the four numbers of the mask
// (floats), and the samples.
static void run_chat_encoder(void)
{
	uint32_t has_mask = take_number(), is_8khz = take_number(), size, count, i, errors = 0;
	uint32_t frame = is_8khz ? k_chat_codec_frame : 2 * k_chat_codec_frame;
	uint32_t *mask = (uint32_t *)take_block(&size);
	unsigned char *samples = take_block(&size), *packets;
	s_voice_effect_block effect;
	s_chat_codec *codec;

	count = size / (frame * sizeof(short));
	packets = (unsigned char *)calloc(count + 1, k_packet);
	memset(&effect, 0, sizeof(effect));
	put_number(has_mask ? voice_effect_from_mask(&effect, (const s_voice_mask *)mask) : 0);
	put_effect(&effect);
	put_number((uint32_t)chat_encoder_create(&codec, 1));
	for (i = 0; i < count; i++)
	{
		s_chat_codec_io io;

		memset(&io, 0, sizeof(io));
		io.samples = samples + i * frame * sizeof(short);
		io.bits = packets + i * k_packet;
		io.size = k_packet;
		errors += (is_8khz ? chat_codec_encode : chat_codec_encode_16khz)(codec, &io, &effect);
	}
	chat_encoder_close(&codec);
	put_number(errors);
	put_block(packets, count * k_packet);
	free(mask);
	free(samples);
	free(packets);
}

// The message: whether the parameters of the frames are wanted, and the packets. Decodes them one after the other. The answer gives the creation result,
// the sum of the decode results, the samples and any requested parameters.
static void run_chat_decoder(void)
{
	uint32_t want_parameters = take_number(), size, count, errors = 0, i;
	unsigned char *packets = take_block(&size);
	s_chat_codec *codec;
	short *samples;
	float *parameters;

	count = size / k_packet;
	samples = (short *)calloc(count + 1, k_chat_codec_frame * sizeof(short));
	parameters = (float *)calloc(count + 1, k_most_parameters * sizeof(float));
	put_number((uint32_t)chat_decoder_open(&codec, want_parameters));
	for (i = 0; i < count; i++)
	{
		unsigned char ring[k_packet + 1];
		s_chat_codec_io io;

		// the codec takes the packet for a ring, in which one byte has to stay free
		memcpy(ring, packets + i * k_packet, k_packet);
		ring[k_packet] = 0;
		memset(&io, 0, sizeof(io));
		io.samples = samples + i * k_chat_codec_frame;
		io.bits = ring;
		io.write_byte = k_packet;
		io.size = k_packet + 1;
		errors += chat_codec_decode(codec, &io, parameters + i * k_most_parameters);
	}
	chat_decoder_close(&codec);
	put_number(errors);
	put_block(samples, count * k_chat_codec_frame * sizeof(short));
	if (want_parameters)
		put_block(parameters, count * k_most_parameters * sizeof(float));
	free(packets);
	free(samples);
	free(parameters);
}

// The message: samples per second, bytes per second, packets of the encoder's buffer, how many samples are given at once, whether the output of the
// encoder is wanted, and the samples.
static void run_speech_encoder(void)
{
	uint32_t rate = take_number(), bytes_per_second = take_number(), buffer_packets = take_number(), at_once = take_number();
	uint32_t want_output = take_number(), size, room, done = 0, at = 0, heard = 0;
	unsigned char *samples = take_block(&size), *blocks;
	short *output;
	s_wmav_encoder *encoder;
	s_wmav_format format;
	HRESULT result;

	memset(&format, 0, sizeof(format));
	put_number((uint32_t)speech_encoder_init_format(&format, rate, 1, bytes_per_second, (word)buffer_packets, k_wmav_speech_only));
	put_block(&format, sizeof(format));
	put_number((uint32_t)speech_encoder_create(&encoder));
	put_number((uint32_t)(result = speech_encoder_set_up(encoder, &format)));
	room = size + 64 * (format.packet_size + 1u);
	blocks = (unsigned char *)calloc(room, 1);
	output = (short *)calloc(size + 65536, 1);
	while (result >= 0 && at < size)
	{
		dword used = 0, written = 0, output_written = 0;
		uint32_t part = size - at < at_once * 2 ? size - at : at_once * 2;

		result = speech_encoder_encode(encoder, samples + at, part, &used, 0, blocks + done, format.packet_size, &written, 0, 0,
			want_output ? output + heard / 2 : 0, 32000, &output_written, 0);
		if (result < 0 || (used == 0 && written == 0))
			break;
		at += used;
		done += written;
		heard += output_written;
	}
	put_kept();
	while (result >= 0 && done + format.packet_size <= room)
	{
		dword written = 0, output_written = 0;

		result = speech_encoder_flush(encoder, blocks + done, format.packet_size, &written, 0, 0, want_output ? output + heard / 2 : 0, 32000,
			&output_written, 0);
		done += written;
		heard += output_written;
		if (written == 0)
			break;
	}
	put_number((uint32_t)result);
	put_number(at);
	put_block(blocks, done);
	put_block(output, heard);
	speech_encoder_delete(encoder);
	free(samples);
	free(blocks);
	free(output);
}

// Decodes blocks with a decoder that is there, stopping after a call reaches or passes `most` samples. piece: 0, or how many bytes the caller has room for in
// each call.
static void decode_blocks(s_wmav_decoder *decoder, s_wmav_format *format, unsigned char *blocks, uint32_t size, uint32_t most, uint32_t piece)
{
	uint32_t taken = 0, heard = 0, steps = 0;       // taken: how many bytes the caller has got in the last call
	short *output = (short *)calloc(most + 2048, sizeof(short));
	uint32_t at = 0, chunk = 0;
	int is_ending = 0, is_new = 0;
	HRESULT result;

	put_number((uint32_t)(result = speech_decoder_init(decoder, format)));
	if (result != k_wmav_ok)
		result = k_wmav_fail;
	while (result != k_wmav_fail && heard < most)
	{
		dword used = 0, samples = 0, written = 0;

		if (chunk == 0)
		{
			is_new = 0;
			if (at < size)
			{
				is_new = 1;
				chunk = size - at < format->packet_size ? size - at : format->packet_size;
			}
			else if (!is_ending)
			{
				is_ending = 1;
				result = speech_decoder_begin_flush(decoder);
				if (result == k_wmav_nothing_left || result == k_wmav_fail)
					break;
			}
			else if (!taken)
				break;
		}
		taken = 0;
		do
		{
			result = speech_decoder_decode(decoder, blocks + at, chunk, &used, is_new, 0, &samples);
			steps++;
			if (result == k_wmav_fail)
				break;
			at += used;
			chunk -= used;
			is_new = 0;
			if (samples)
			{
				uint32_t room = (most + 2048 - heard) * 2;
				int64 time = 0;
				HRESULT copied = speech_decoder_get_samples(decoder, &samples, output + heard, piece && piece < room ? piece : room, &written,
					piece ? &time : 0);

				heard += written / 2;
				if (piece)
				{
					taken = written;
					put_block(&time, sizeof(time));
				}
				if (copied != 0)
				{
					result = copied;
					break;
				}
				if (taken)          // a nonempty piece ends this round, even if there was room for more
					break;
			}
		} while (result != k_wmav_nothing_left && result != k_wmav_need_data && heard < most);
	}
	put_number((uint32_t)result);
	put_number(steps);
	put_block(output, heard * 2);
	free(output);
}

// The message: the format, the sample count to reach, the piece size in bytes and the blocks. A block may be shorter than the format says at
// the end. As the voice engine does it, the decoder is asked to give what it still holds when all blocks are used up. If the test wants to see
// what the decoder keeps, the decoder is set up again and gets the same blocks once more: that it begins anew then is its own work.
static void run_speech_decoder(void)
{
	uint32_t size, most, piece;
	s_wmav_format *format = (s_wmav_format *)take_block(&size);
	unsigned char *blocks;
	s_wmav_decoder *decoder = NULL;          // else speech_decoder_create would free what it points to

	most = take_number();
	piece = take_number();
	blocks = take_block(&size);
	put_number((uint32_t)speech_decoder_create(&decoder));
	decode_blocks(decoder, format, blocks, size, most, piece);
	put_kept();
	if (g_tells_kept)
	{
		decode_blocks(decoder, format, blocks, size, most, piece);
		put_kept();
	}
	speech_decoder_delete(decoder);
	free(format);
	free(blocks);
}

// Takes a block of floats.
static float *take_floats(void)
{
	uint32_t size;

	return (float *)take_block(&size);
}

// The message: three numbers for speech_samples_to_bits; how many blocks of a voice there are, and for each the number of harmonics, their distance (a
// float), whether it is a restart, and the phases, levels and offsets; for the search of a pitch lag the number of samples, the range and how many lags
// are wanted, then the target, the old excitation with that of the part, and the impulse response; and at last a list of codes with two pulses.
static void run_what_nothing_calls(void)
{
	uint32_t samples = take_number(), rate = take_number(), bits = take_number(), blocks = take_number(), i, count, low, high, wanted, size;
	s_harmonic_phases phases = { 0, 0, 0, 0, 5.0f };         // no phases yet, and a distance to begin with
	s_chat_codec_info info;
	float *target, *excitation, *filter, *out;
	uint32_t *codes;

	// the chat codec's words about itself, and how many bits some samples take
	memset(&info, 0, sizeof(info));
	put_number(chat_codec_get_info(&info));
	put_block(&info, sizeof(info));
	put_number(speech_samples_to_bits(samples, rate, bits));
	// the phases of a voice, block by block
	for (i = 0; i < blocks; i++)
	{
		uint32_t harmonics = take_number(), spacing = take_number(), restart = take_number();
		float *own = take_floats(), *levels = take_floats(), *offsets = take_floats(), distance, found[2];

		memcpy(&distance, &spacing, sizeof(distance));
		harmonics_make_phases(&phases, own, distance, levels, offsets, harmonics, &found[0], &found[1], 0, k_chat_codec_block, restart);
		put_block(found, sizeof(found));
		put_block(own, harmonics * sizeof(float));
		free(own);
		free(levels);
		free(offsets);
	}
	// the search for a pitch lag, and the correlation without SSE
	count = take_number(), low = take_number(), high = take_number(), wanted = take_number();
	target = take_floats(), excitation = take_floats(), filter = take_floats();
	out = (float *)calloc(2 * wanted + count, sizeof(float));
	lag_search_candidates(target, excitation + high, filter, count, low, high, out, wanted, out + wanted);
	put_block(out, wanted * sizeof(float));
	put_block(out + wanted, wanted * sizeof(float));
	correlate_with_response(out, target, filter, count);
	put_block(out, count * sizeof(float));
	// codes of two pulses
	codes = (uint32_t *)take_block(&size);
	for (i = 0; i < size / sizeof(uint32_t); i++)
	{
		window_two_pulses((short)codes[i], count, out);
		put_block(out, count * sizeof(float));
	}
	free(target);
	free(excitation);
	free(filter);
	free(out);
	free(codes);
}

// The message: which codec (0 the encoder of the chat codec, 1 its decoder, 2 the encoder of the speech codec, 3 its decoder), and which of its requests for
// memory is refused. The answer: the results, how many blocks are in use then, and when the codec is gone, and how many times something else was given back.
static void run_without_memory(void)
{
	uint32_t which = take_number(), result, set_up = 0;
	s_chat_codec *chat = NULL;
	s_wmav_encoder *encoder = NULL;
	s_wmav_decoder *decoder = NULL;
	s_wmav_format format;

	memset(&format, 0, sizeof(format));
	speech_encoder_init_format(&format, 8000, 1, 625, 5, k_wmav_speech_only);
	format.tag = k_wmav_tag;
	g_until_refusal = take_number();
	g_strange_addresses = 0;
	if (which == 0)
		result = chat_encoder_create(&chat, 1);
	else if (which == 1)
		result = chat_decoder_create(&chat, 0);
	else if (which == 2)
	{
		result = speech_encoder_create(&encoder);
		if (encoder != NULL)
			set_up = speech_encoder_set_up(encoder, &format);
	}
	else
	{
		result = speech_decoder_create(&decoder);
		if (decoder != NULL)
			set_up = speech_decoder_init(decoder, &format);
	}
	g_until_refusal = 0;
	put_number(result);
	put_number(set_up);
	put_number(g_blocks);
	if (which == 0 && result == 0)
		chat_encoder_delete(&chat);
	else if (which == 1 && result == 0)
		chat_decoder_delete(&chat);
	speech_encoder_delete(encoder);
	speech_decoder_delete(decoder);
	put_number(g_blocks);
	put_number(g_strange_addresses);
}

// The message: the function (0 to encode samples as the codec has them, 1 at twice their rate, 2 to decode), the codec (0 the right one, 1 the other one, 2
// none), the effect (0 none, 1 one that changes nothing, 2 one with a wrong check sum), whether there are samples and bits, and the numbers of an
// s_chat_codec_io. The answer gives the result, ring positions and both deletion results.
static void run_refusal(void)
{
	uint32_t function = take_number(), which = take_number(), effect_kind = take_number(), has_samples = take_number(), has_bits = take_number(), i;
	static short samples[2 * k_chat_codec_frame];
	static unsigned char bits[32];
	s_voice_effect_block effect;
	s_chat_codec *codecs[3] = { NULL, NULL, NULL }, *codec;
	s_chat_codec_io io;

	memset(&io, 0, sizeof(io));
	memset(&effect, 0, sizeof(effect));
	effect.check_sum = effect_kind == 2;
	io.samples = has_samples ? samples : NULL;
	io.bits = has_bits ? bits : NULL;
	io.size = (word)take_number();
	io.read_byte = (word)take_number();
	io.read_bit = (byte)take_number();
	io.write_byte = (word)take_number();
	io.write_bit = (byte)take_number();
	chat_encoder_create(&codecs[0], 1);
	chat_decoder_create(&codecs[1], 0);
	codec = which == 2 ? NULL : codecs[(function == 2) ^ which];
	if (function == 2)
		i = chat_codec_decode(codec, &io, NULL);
	else
		i = (function == 0 ? chat_codec_encode : chat_codec_encode_16khz)(codec, &io, effect_kind == 0 ? NULL : &effect);
	put_number(i);
	put_number(io.read_byte << 16 | io.write_byte);
	put_number(chat_encoder_delete(&codecs[which == 1]));        // the wrong one stays
	put_number(chat_decoder_delete(&codecs[which != 1]));
	if (which == 1)
	{
		chat_encoder_delete(&codecs[0]);
		chat_decoder_delete(&codecs[1]);
	}
}

// A function of the list in program_calls.cpp, with the tables of the transforms, which a codec makes when it is created.
static void run_single_function(void)
{
	fft_create_tables();
	call_single();
	fft_free_tables();
}

static void run_tells_kept(void)
{
	g_tells_kept = take_number();
}

// Report sizes for an 8 kHz mono mail stream. No samples need encoding.
static void run_formats(void)
{
	s_wmav_format mail = { 0 };
	uint32_t packets = take_number(), samples = take_number();
	HRESULT result;

	result = speech_encoder_init_format(&mail, 8000, 1, 625, packets, k_wmav_speech_only);
	put_number(result);
	if (result == 0)
	{
		put_number(mail.frame_samples);
		put_number(mail.superframe_frames);
		put_number(mail.packet_superframes);
		put_number(mail.packet_size);
		put_number(mail.buffer_packets);
		put_number(mail.lookahead_samples);
		put_number(mail.flags);
		put_number(speech_check_format(&mail));
		put_number(speech_samples_to_bits(samples, mail.samples_per_second, mail.bytes_per_second * 8));
	}
}

// The caller can stop recording while the encoder is still collecting input. A new decoder can receive
// packets that start no superframes. Report the counts and whether both objects gave back their storage.
static void run_mail_buffers(void)
{
	s_wmav_encoder *encoder = NULL;
	s_wmav_decoder *decoder = NULL;
	s_chat_codec *chat = NULL;
	s_wmav_format format = { 0 };
	byte packet[150] = { 0 };
	short input[11520] = { 0 };
	dword used = 7, written = 7, count = take_number();
	int i;

	if (count >= 11520)
		give_up("too many samples");
	put_number(speech_encoder_init_format(&format, 8000, 1, 625, 5, k_wmav_speech_only));
	put_number(speech_encoder_create(&encoder));
	put_number(speech_encoder_set_up(encoder, &format));
	put_number(speech_encoder_encode(encoder, input, count * 2, &used, 0, packet, sizeof(packet), &written, NULL, NULL, NULL, 0, NULL, NULL));
	put_number(used);
	put_number(written);
	speech_encoder_delete(encoder);

	format.tag = k_wmav_tag;
	put_number(speech_decoder_create(&decoder));
	put_number(speech_decoder_init(decoder, &format));
	for (i = 0; i < 2; i++)
	{
		packet[0] = i << 4;
		put_number(speech_decoder_decode(decoder, packet, sizeof(packet), &used, 1, 0, &written));
		put_number(used);
		put_number(written);
	}
	put_number(speech_decoder_begin_flush(decoder));
	put_number(speech_decoder_reset(decoder));
	speech_decoder_delete(decoder);
	put_number(g_blocks);
	put_number(g_strange_addresses);
	// The decoder keeps one spectrum for concealing gaps. Observe the tag and size at the application allocator.
	g_noise_bytes = 0;
	put_number(chat_decoder_open(&chat, 0));
	put_number(g_noise_bytes);
	chat_decoder_close(&chat);
}

int main(void)
{
	static void (*const parts[])(void) = { run_chat_encoder, run_chat_decoder, run_speech_encoder, run_speech_decoder, run_what_nothing_calls,
		run_single_function, run_without_memory, run_refusal, run_tells_kept, run_formats, run_mail_buffers };
	uint32_t part;

	round_as_the_console();
	values_read_or_end();
	while (read_number(&part))
	{
		if (part == (uint32_t)k_compare_values)
		{
			compare_values();
			continue;
		}
		if (part >= sizeof(parts) / sizeof(parts[0]))
			give_up("there is no such part");
		parts[part]();
	}
	return 0;
}
