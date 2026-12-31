// Runs the two voice codecs as the voice engine does (src/xvoice/voice_codecs.cpp). A case begins with a number that says which part runs:
//   0  the encoder of the chat codec, for frames of 320 samples
//   1  its decoder, for packets that the test sends
//   2  the encoder of the speech codec, in one of its formats
//   3  its decoder, for blocks that the test sends
//   4  functions that the codecs have, but never call with the settings of the voice engine
#include "message.h"
#include "rounding.h"
#include "compare_values.h"
#include "chat_codec.h"
#undef MIN
#undef MAX
#include "wmav_lib.h"

// What a port gives: memory. The sources clear it themselves where they need zeros.
void *XMemAlloc(unsigned long size, unsigned long attributes)
{
	void *block = malloc(size);

	(void)attributes;
	if (block != NULL)
		memset(block, 0xcd, size);
	return block;
}

void XMemFree(void *memory, unsigned long attributes)
{
	(void)attributes;
	free(memory);
}

int chat_encoder_create(s_chat_codec **codec, dword mode);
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
	chat_encoder_delete(&codec);
	put_number(errors);
	put_block(packets, count * k_packet);
	free(mask);
	free(samples);
	free(packets);
}

// The message: whether the parameters of the frames are wanted, and the packets. Decodes them one after the other. The answer: the samples, the
// parameters if they are wanted, and the sum of the results.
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
	put_number((uint32_t)chat_decoder_create(&codec, want_parameters));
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
	chat_decoder_delete(&codec);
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

// The message: the format, the most samples that may come, and the blocks. A block may be shorter than the format says at the end. As the voice
// engine does it, the decoder is asked to give what it still holds when all blocks are used up.
static void run_speech_decoder(void)
{
	uint32_t size, most, piece, taken = 0, heard = 0, steps = 0;       // piece: 0, or how many bytes the caller has room for in each call; taken: in the last
	s_wmav_format *format = (s_wmav_format *)take_block(&size);
	unsigned char *blocks;
	short *output;
	s_wmav_decoder *decoder = NULL;          // else speech_decoder_create would free what it points to
	uint32_t at = 0, chunk = 0;
	int is_ending = 0, is_new = 0;
	HRESULT result;

	most = take_number();
	piece = take_number();
	blocks = take_block(&size);
	output = (short *)calloc(most + 2048, sizeof(short));
	put_number((uint32_t)speech_decoder_create(&decoder));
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
				if (taken)          // the caller's room is full: it comes back later, as c_mail_decoder::decode does
					break;
			}
		} while (result != k_wmav_nothing_left && result != k_wmav_need_data && heard < most);
	}
	put_number((uint32_t)result);
	put_number(steps);
	put_block(output, heard * 2);
	speech_decoder_delete(decoder);
	free(format);
	free(blocks);
	free(output);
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

int main(void)
{
	static void (*const parts[])(void) = { run_chat_encoder, run_chat_decoder, run_speech_encoder, run_speech_decoder, run_what_nothing_calls };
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
