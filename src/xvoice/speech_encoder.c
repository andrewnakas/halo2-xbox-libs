// Turns samples into packets: begin with speech_encoder_encode, and with speech_encoder_flush for the end of the input.
// encoder_encode_superframe hands each superframe to encoder_encode_speech (speech_encode_frames.c); encoder_write_packet
// cuts the coded bits into packets.
// @flags /O1 /Oi
#include "wmav_functions.h"

void *memcpy(void *, const void *, unsigned int);

// Makes the SSE unit write 0 for numbers so small that they would slow it down (denormal ones). The macros below use the locals of
// speech_encoder_encode and speech_encoder_flush.
#define FLUSH_TO_ZERO() \
	__asm push eax \
	__asm push eax \
	__asm stmxcsr [esp] \
	__asm pop eax \
	__asm or eax, 0x8000 \
	__asm push eax \
	__asm ldmxcsr [esp] \
	__asm pop eax \
	__asm pop eax

// Writes the packet, and tells the caller of speech_encoder_encode or speech_encoder_flush its samples and its time, if they are wanted.
#define WRITE_PACKET \
	result = encoder_write_packet(encoder, packet, packet_size, written, &samples_written, &time); \
	if (result != 0) \
		return result; \
	if (samples) \
		*samples = samples_written; \
	if (packet_time) \
		*packet_time = time;

// Filters the input and analyzes its parts.
#define ANALYZE_INPUT \
	encoder_filter_input(encoder); \
	result = encoder_analyze_parts(encoder); \
	if (result != 0) \
		return result;

// Cuts the samples that a packet stands for into superframes and codes them; encoder_write_packet decides how many of them begin in the packet.
// The one after them in the list tells where the input goes on.
#define CODE_SUPERFRAMES(index) \
	superframes = encoder_cut_superframes(encoder); \
	encoder_blend_input_at_transitions(encoder); \
	for (index = 0; index < superframes; index++) \
	{ \
		result = encoder_encode_superframe(encoder, index); \
		if (result != 0) \
			return result; \
	} \
	encoder->input_position = encoder->superframes[superframes].input_position; \
	encoder->output_position = encoder->superframes[superframes].output_position;

// Sets the two Fourier transforms, which the post filter of the encoder's own decoder calls. With SSE very small numbers count as 0 from now
// on, which is quicker.
#define PREPARE_TRANSFORMS \
	encoder->forward_fft = fourier_transform_real; \
	encoder->inverse_fft = fourier_inverse_real; \
	if (cpu_has_sse()) \
		FLUSH_TO_ZERO();

// Makes the free end of both inputs silent.
#define FILL_WITH_SILENCE \
	rest = encoder->input_size - encoder->history - encoder->input_count; \
	for (i = 0; i < rest; i++) \
	{ \
		encoder->input[encoder->input_count + i] = 0; \
		encoder->raw_input[encoder->input_count + i] = 0; \
	}

// Appends the bits of the superframe just coded to the buffer: a bit for the kind (`speech`: 1 for speech, 0 for music), for
// speech a bit that tells whether the superframe is short, for a short one its count of samples, then the coded bits. Notes where
// the superframe begins and its time. Returns k_wmav_fail if the buffer is full. As in the original the test for room in the
// buffer forgets the 12 bits for the count of samples of a short superframe, and a second test comes only after the bits are
// written: if the buffer is that full, the end of the superframe lands behind it before the error is returned.
// @retail 0x3391ea
HRESULT encoder_append_superframe(s_wmav_encoder *encoder, int speech, s_wmav_superframe *info)
{
	int bits, i, stamp;

	// 1. The first free place of the list
	encoder->superframe_count = 0;
	bits = encoder->coded_bits;
	encoder->coded.bits = (short)encoder->coded_bits;
	for (i = 0; i < k_wmav_most_superframes; i++)
	{
		if (encoder->superframe_bits[i] == -1)
			break;
		encoder->superframe_count++;
	}
	encoder->superframe_bits[encoder->superframe_count] = encoder->buffer_bits;
	encoder->superframe_samples[encoder->superframe_count] = info->samples;
	if (speech)
	{
		if (encoder->buffer_bits + bits + 2 >= encoder->buffer_size * 8)
			return k_wmav_fail;
	}
	else
	{
		if (encoder->buffer_bits + bits + 1 >= encoder->buffer_size * 8)
			return k_wmav_fail;
	}
	// 2. The time of the superframe: from the last noted time in front of it on by the count of samples
	for (stamp = -1; stamp < encoder->time_stamp_count - 1; stamp++)
	{
		if (info->output_position < encoder->time_stamps[stamp + 1].sample)
			break;
	}
	encoder->superframe_times[encoder->superframe_count] = (info->output_position - encoder->time_stamps[stamp].sample) * k_time_units_per_second
		/ encoder->samples_per_second + encoder->time_stamps[stamp].time;
	// 3. The bits
	bits_put(encoder->buffer, encoder->buffer_bits, speech, 1);
	encoder->buffer_bits++;
	if (speech == 1)
	{
		int has_short_samples = 0;

		if (info->short_samples >= 0)
			has_short_samples = 1;
		bits_put(encoder->buffer, encoder->buffer_bits, has_short_samples, 1);
		encoder->buffer_bits++;
		if (has_short_samples)
		{
			bits_put(encoder->buffer, encoder->buffer_bits, info->short_samples, k_short_samples_width);
			encoder->buffer_bits += k_short_samples_width;
			encoder->superframe_samples[encoder->superframe_count] = info->short_samples;
		}
	}
	bits_move(encoder->coded.data, encoder->coded.read, encoder->buffer, encoder->buffer_bits, bits);
	encoder->buffer_bits += bits;
	if (encoder->buffer_bits >= encoder->buffer_size * 8)
		return k_wmav_fail;
	return k_wmav_ok;
}

// The packet ends within a superframe: its other bits go to left_buffer, the superframes after it to the start of the buffer.
#define CUT_SUPERFRAME \
	bits_move(encoder->buffer, new_bits, encoder->left_buffer, 0, *next_bits - new_bits); \
	bits_move(encoder->buffer, *next_bits, encoder->buffer, 0, encoder->buffer_bits - *next_bits); \
	encoder->left_bits = *next_bits - new_bits; \
	encoder->buffer_bits -= *next_bits;

// `samples` gets how many samples the superframes that begin in the packet have.
#define COUNT_PACKET_SAMPLES \
	for (i = 0; i < begin_count; i++) \
		*samples += encoder->superframe_samples[i];

// Finds out how many bits the superframe may have.
#define PLAN_SUPERFRAME(index) \
	result = encoder_update_music_buffer_bytes(encoder, index); \
	if (result != 0) \
		return result; \
	result = rate_control_plan_superframe(encoder, index); \
	if (result != 0) \
		return result;

// Fills a packet: its head, the bits left over from the superframe that the last packet cut, then the first bits of the buffer. The rest of a
// superframe that does not fit goes to left_buffer for the next packet, or for several. `samples` receives how many samples the superframes
// that begin in the packet have, and `time` the time of the first one; if none begins there `samples` is 0, and `time` is still the first one
// in the list.
// Returns k_wmav_fail if the head has no room for the count of left over bits, if it has more than 32 bits, or if the count of new bits is
// below 0.
// @retail 0x3393a2
HRESULT encoder_write_packet(s_wmav_encoder *encoder, byte *packet, dword size, dword *written, int *samples, int64 *time)
{
	int still_left = 0;
	int still_left_position = 0;               // in left_buffer
	int new_bits = size * 8 - encoder->header_bits;
	int head, i, begin_count, next_superframe, most_count, position, end;
	dword bytes;
	int *next_bits;

	new_bits = MIN(encoder->buffer_bits + encoder->left_bits, new_bits);
	if (encoder->left_bits + encoder->header_bits > (int)(size * 8))
	{
		// The left over bits alone are more than a packet: the last of them wait once more
		still_left = encoder->left_bits + encoder->header_bits - size * 8;
		still_left_position = size * 8 - encoder->header_bits;
		encoder->left_bits = still_left_position;
	}
	// 1. The number of the packet, the first part of the head
	head = encoder->packet_number++;
	if (encoder->packet_number >= 1 << encoder->packet_number_width)
		encoder->packet_number = 0;
	begin_count = 0;
	position = encoder->packet_number_width;
	most_count = (1 << encoder->superframe_count_width) - 1;
	new_bits -= encoder->left_bits;
	if (new_bits < 0)
		return k_wmav_fail;
	if (encoder->left_bits >= 1 << encoder->left_bits_width)
		return k_wmav_fail;
	// 2. How many superframes begin in the packet. The highest value of the count would mean that a second count follows, so it stays below
	for (i = 0; i < k_wmav_most_superframes; i++)
	{
		if (encoder->superframe_bits[i] == -1 || encoder->superframe_bits[i] >= new_bits)
			break;
		begin_count++;
		if (begin_count == most_count - 1)
			break;
	}
	*samples = 0;
	next_superframe = i;
	// 3. The head: packet number, 1 for line spectral frequencies that are coded together for a superframe, count of superframes, count of
	// left over bits. After it the bits, and zeros up to the end
	position += encoder->joint_lsf_width + encoder->left_bits_width + encoder->superframe_count_width;
	if ((dword)position > 32)
		return k_wmav_fail;
	head = (head << encoder->joint_lsf_width) + 1;
	head = (head << encoder->superframe_count_width) + begin_count;
	head = (head << encoder->left_bits_width) + encoder->left_bits;
	bits_put(packet, 0, head, position);
	bits_move(encoder->left_buffer, 0, packet, position, encoder->left_bits);
	position += encoder->left_bits;
	bits_move(encoder->buffer, 0, packet, position, new_bits);
	end = position + new_bits;
	bytes = (dword)end >> 3;
	if (bytes < size)
	{
		int rest = bytes * 8 + 8 - position - new_bits;

		if (rest > 0)
			bits_put(packet, end, 0, rest);
		bytes++;
		for (; bytes < size; bytes++)
			packet[bytes] = 0;
	}
	// 4. What lies after the packet: the rest of the superframe that was cut goes to left_buffer, the other superframes to the start of the
	// buffer
	*written = size;
	if (begin_count == most_count - 1)
		next_superframe = i + 1;
	next_bits = &encoder->superframe_bits[next_superframe];
	if (*next_bits == -1)
	{
		if (encoder->buffer_bits <= new_bits)
		{
			encoder->buffer_bits = 0;
			encoder->left_bits = 0;
			next_superframe = -1;
		}
		else
		{
			bits_move(encoder->buffer, new_bits, encoder->left_buffer, 0, encoder->buffer_bits - new_bits);
			encoder->left_bits = encoder->buffer_bits - new_bits;
			encoder->buffer_bits = 0;
			next_superframe = -1;
		}
	}
	else if (begin_count == most_count - 1)
	{
		if (*next_bits <= new_bits)
		{
			bits_move(encoder->buffer, *next_bits, encoder->buffer, 0, encoder->buffer_bits - *next_bits);
			encoder->buffer_bits -= *next_bits;
			encoder->left_bits = 0;
		}
		else
		{
			CUT_SUPERFRAME
		}
	}
	else
	{
		CUT_SUPERFRAME
	}
	// 5. The samples and the time. Both branches count the same, and nothing reads left_samples
	if ((dword)encoder->left_bits > 0)
	{
		encoder->left_samples = encoder->superframe_samples[begin_count - 1];
		COUNT_PACKET_SAMPLES
	}
	else
	{
		encoder->left_samples = 0;
		COUNT_PACKET_SAMPLES
	}
	*time = encoder->superframe_times[0];
	if (still_left != 0)
	{
		encoder->left_bits = still_left;
		bits_move(encoder->left_buffer, still_left_position, encoder->left_buffer, 0, still_left);
	}
	// 6. The list of superframes moves on too. As in the original, if no superframe is left in the list, the time of the next
	// packet (the end of this one) is worked out from the last superframe that began in this one, even if none did: then it comes
	// from the last entry of superframe_bits and from time_stamp_count, which lie in front of the two lists, and makes no sense;
	// but the caller sees it only if yet another packet has nothing but the rest of a superframe
	if (next_superframe == -1)
	{
		for (i = 0; i < k_wmav_most_superframes; i++)
			encoder->superframe_bits[i] = -1;
		encoder->superframe_times[0] = (int64)(dword)encoder->superframe_bits_and_samples[k_wmav_most_superframes + begin_count - 1]
			* k_time_units_per_second / encoder->samples_per_second + encoder->superframe_times_from_1[begin_count];
	}
	else
	{
		int first = encoder->superframe_bits[next_superframe];
		int to = 0;

		for (i = next_superframe; i < k_wmav_most_superframes; i++)
		{
			if (encoder->superframe_bits[i] == -1)
				break;
			encoder->superframe_samples[to] = encoder->superframe_samples[i];
			encoder->superframe_times[to] = encoder->superframe_times[i];
			encoder->superframe_bits[to] = encoder->superframe_bits[i] - first;
			to++;
		}
		for (i = to; i < k_wmav_most_superframes; i++)
		{
			if (encoder->superframe_bits[i] == -1)
				break;
			encoder->superframe_bits[i] = -1;
		}
	}
	return k_wmav_ok;
}

// Notes the time that the caller gives for the first of its new samples, if it is later than the last noted one and at least
// a superframe of samples has come since.
// @retail 0x33975f
void encoder_note_input_time(s_wmav_encoder *encoder, int64 time)
{
	word *count = &encoder->time_stamp_count;

	if (time > encoder->time_stamps[*count - 1].time
		&& (int)encoder->input_count >= encoder->time_stamps[*count - 1].sample + encoder->superframe_frames * encoder->frame_samples)
	{
		encoder->time_stamps[*count].time = time;
		encoder->time_stamps[*count].sample = encoder->input_count;
		(*count)++;
	}
}

// Moves the noted times on by a packet, as the input moves: counts them from its new start and forgets those in front of it,
// except the last one, which goes to time_stamps[-1].
// @retail 0x3397f6
void encoder_shift_input_times(s_wmav_encoder *encoder)
{
	int packet_samples = encoder->packet_superframes * encoder->superframe_frames * encoder->frame_samples;
	word first = encoder->time_stamp_count;
	word i, from;

	for (i = 0; i < encoder->time_stamp_count; i++)
	{
		if (encoder->time_stamps[i].sample - packet_samples >= 0)
		{
			first = i;
			break;
		}
	}
	encoder->time_stamps[-1].sample = encoder->time_stamps[first - 1].sample - packet_samples;
	encoder->time_stamps[-1].time = encoder->time_stamps[first - 1].time;
	for (i = 0, from = first; from < encoder->time_stamp_count; i++, from++)
	{
		encoder->time_stamps[i].sample = encoder->time_stamps[from].sample - packet_samples;
		encoder->time_stamps[i].time = encoder->time_stamps[from].time;
	}
	encoder->time_stamp_count -= first;
	for (; i < encoder->time_stamp_capacity; i++)
	{
		encoder->time_stamps[i].sample = 0;
		encoder->time_stamps[i].time = 0;
	}
}

// Codes one superframe of the list and appends its bits to the buffer; returns the first error of its steps. A superframe of
// music would go through the rate control only and get what is in encoder->coded; this build never makes one.
// @retail 0x33995a
HRESULT encoder_encode_superframe(s_wmav_encoder *encoder, int index)
{
	HRESULT result;
	byte last_type = encoder->superframes[index - 1].type;
	int input_superframe;           // counted from the start of the input, not in the list

	if (encoder->superframes[index].type == k_superframe_speech)
	{
		// 1. What the analysis has found: filters, classes and pitches of the frames
		input_superframe = encoder->superframes[index].input_position / encoder->superframe_length;
		encoder_collect_filters(encoder, input_superframe);
		result = encoder_classify_frames(encoder, input_superframe);
		if (result != 0)
			return result;
		// 2. The line spectral frequencies; after music there are no old ones to go on from
		if (last_type == k_superframe_music)
		{
			result = encoder_reset_last_lsf(encoder);
			if (result != 0)
				return result;
		}
		result = encoder_quantize_lsf(encoder);
		if (result != 0)
			return result;
		encoder->speech_position = encoder->superframes[index].output_position;
		if (last_type == k_superframe_music)
		{
			result = encoder_prime_speech(encoder);
			if (result != 0)
				return result;
		}
		// 3. How many bits each frame may have, then the search for the best code, and its bits into the buffer
		PLAN_SUPERFRAME(index)
		result = encoder_encode_speech(encoder, input_superframe);
		if (result != 0)
			return result;
		result = encoder_append_superframe(encoder, k_superframe_speech, &encoder->superframes[index]);
		if (result != 0)
			return result;
	}
	else if (encoder->superframes[index].type == k_superframe_music)
	{
		if (encoder->superframes[index].samples != 0)
		{
			PLAN_SUPERFRAME(index)
			result = encoder_append_superframe(encoder, k_superframe_music, &encoder->superframes[index]);
			if (result != 0)
				return result;
		}
	}
	return k_wmav_ok;
}

// Takes samples until there are enough for a packet and for the lookahead after it, then codes the packet. `input_size` and
// `used` count bytes; `time` is the time of the first sample in units of 100 ns. Without enough samples it succeeds and
// `written` is 0; the samples stay with the encoder.
//
// `samples` (how many samples the superframes that begin in the packet have) and `packet_time` (the time of the first one) may be null.
// `output` may be null too, else it receives as many samples as a packet stands for, as the decoder will make them, and `output_written` their
// bytes. These need not be those that `samples` counts, since a superframe may lie in two packets.
//
// Returns k_wmav_bad_argument for another null pointer, but output_written is needed only with `output`, and nothing reads
// `reserved`. Returns k_wmav_fail for an encoder that is not set up, or if there is too little room for the output, which is
// noticed only after the packet is written; else the error of a step.
// @retail 0x339a62
HRESULT __stdcall speech_encoder_encode(void *handle, const void *samples_in, dword input_size, dword *used, int64 time, byte *packet, dword packet_size,
	dword *written, int *samples, int64 *packet_time, short *output, dword output_size, dword *output_written, void *reserved)
{
	s_wmav_encoder *encoder = handle;
	const short *input = samples_in;
	HRESULT result;
	int packet_samples, superframes, samples_written, size, position;
	dword i;

	if (encoder == 0 || input == 0 || used == 0 || packet == 0 || written == 0 || output != 0 && output_written == 0)
		return k_wmav_bad_argument;
	if (!encoder->ready)
		return k_wmav_fail;
	PREPARE_TRANSFORMS
	if (encoder->order != 10 && encoder->order != 16)
		return k_wmav_fail;
	packet_samples = encoder->packet_samples;
	// 1. Take samples
	encoder_note_input_time(encoder, time);
	for (i = 0; i < input_size / encoder->sample_bytes && encoder->input_count + i < encoder->lookahead_samples + packet_samples; i++)
	{
		encoder->input[encoder->input_count + i] = input[i];
		encoder->raw_input[encoder->input_count + i] = encoder->input[encoder->input_count + i];
	}
	encoder->input_count += i;
	*used = i * encoder->sample_bytes;
	if (encoder->input_count < encoder->lookahead_samples + packet_samples)
	{
		*written = 0;
		if (samples)
			*samples = 0;
		if (output)
			*output_written = 0;
		return k_wmav_ok;
	}
	// 2. Analyze them, and code the superframes that begin in this packet's worth of input
	encoder->wants_output = 1;
	if (output == 0)
		encoder->wants_output = 0;
	ANALYZE_INPUT
	CODE_SUPERFRAMES(position)
	// 3. Write the packet
	encoder->packets++;
	if (encoder->packets > 0x7fff)
		encoder->packets = 0x7fff;
	encoder->calls++;
	// As in the original the limit for `calls`, a count of packets, does nothing, because no 32-bit count is above 0xffffffff:
	// one packet later it begins again at 0, which harms nobody, since nothing reads it
	if (encoder->calls > 0xffffffff)
		encoder->calls = 0xffffffff;
	encoder_keep_last_superframe(encoder, superframes);
	WRITE_PACKET
	if (output)
	{
		// As in the original the size of the output is cut to a signed 16-bit number, so a buffer of 32768 to 65535 bytes counts
		// as negative and is refused as too small, though the packet is written by then; speech_encoder_flush compares the size
		// in full
		if ((short)output_size < (short)encoder->sample_bytes * (short)packet_samples)
			return k_wmav_fail;
		samples_to_short(encoder->output, output, packet_samples);
		*output_written = encoder->sample_bytes * packet_samples;
	}
	// 4. Everything moves on by one packet: inputs with their history, output with what the filters need of it, positions, analyzed parts
	// and times
	memcpy(encoder->raw_input_buffer, encoder->raw_input_buffer + packet_samples, (encoder->input_count - packet_samples + encoder->history) * sizeof(short));
	memcpy(encoder->input_buffer, encoder->input_buffer + packet_samples, (encoder->input_count - packet_samples + encoder->history) * sizeof(short));
	memcpy(encoder->filtered_buffer, encoder->filtered_buffer + packet_samples, (encoder->history + encoder->lookahead_samples) * sizeof(float));
	size = MAX(encoder->order + encoder->history_samples, encoder->music_samples);
	position = packet_samples - size;
	memcpy(encoder->output + position - packet_samples, encoder->output + position, (encoder->output_position - position) * sizeof(float));
	if (encoder->output_position < packet_samples || encoder->input_position < packet_samples || encoder->input_count < (dword)packet_samples)
		return k_wmav_fail;
	encoder->input_count -= packet_samples;
	encoder->output_position -= packet_samples;
	encoder->input_position -= packet_samples;
	size = encoder->packet_superframes * encoder->frame_parts * encoder->superframe_frames;
	for (i = 0; i < (dword)(encoder->part_analysis_count - size); i++)
		encoder->part_analyses[i] = encoder->part_analyses[i + size];
	encoder_shift_input_times(encoder);
	if (encoder->state == k_encoder_new)
		encoder->state = k_encoder_running;
	return k_wmav_ok;
}

// Codes the next packet at the end of the input, with silence after the last sample. Call it until `written` is 0, then no bits are left; even
// that last call may still give samples to `output`, but it leaves `samples` and `packet_time` as they were. The arguments and errors are
// those of speech_encoder_encode, without input; here `output_size` is compared in full. As in the original *output_written stays as it
// was if superframes were coded, but no sample can be given out yet, as in the first call for an empty stream.
// @retail 0x339e42
HRESULT __stdcall speech_encoder_flush(void *handle, byte *packet, dword packet_size, dword *written, int *samples, int64 *packet_time,
	short *output, int output_size, dword *output_written, void *reserved)
{
	s_wmav_encoder *encoder = handle;
	HRESULT result;
	int packet_samples, superframes, samples_written, i, rest, size, index;
	dword moved;
	int64 time;

	if (encoder == 0 || packet == 0 || written == 0 || output != 0 && output_written == 0)
		return k_wmav_bad_argument;
	if (!encoder->ready)
		return k_wmav_fail;
	PREPARE_TRANSFORMS
	packet_samples = encoder->packet_samples;
	encoder->wants_output = 1;
	if (output == 0)
		encoder->wants_output = 0;
	// 1. Silence after the input, and the analysis of what has come new into the buffer by it
	if (encoder->state != k_encoder_flushing)
	{
		// The first call: the input ends here, the rest of the buffer becomes silence
		encoder->input_end = encoder->input_count;
		if (encoder->input_count < encoder->input_size - encoder->history)
		{
			FILL_WITH_SILENCE
			encoder->input_count += rest;
		}
		ANALYZE_INPUT
	}
	else if (encoder->input_count >= encoder->lookahead_samples - encoder->history)
	{
		if (encoder->input_count < encoder->input_size - encoder->history)
		{
			FILL_WITH_SILENCE
		}
		ANALYZE_INPUT
	}
	// 2. The packet. No superframe is left, but bits may still wait; or the next superframes are coded
	if (encoder->planned_superframes == 0)
	{
		if (encoder->left_bits + encoder->buffer_bits != 0)
		{
			WRITE_PACKET
			if (output)
				*output_written = 0;
		}
		else
		{
			*written = 0;
			if (output)
				*output_written = 0;
		}
	}
	else
	{
		CODE_SUPERFRAMES(index)
		encoder_keep_last_superframe(encoder, superframes);
		if (encoder->planned_superframes == encoder->ready_superframes)
			encoder->planned_superframes = 0;
		WRITE_PACKET
	}
	// 3. How far everything moves on: a packet, or less at the very end. So many samples of output are given out, without those after the
	// end of the input
	rest = MIN(encoder->input_count, (dword)packet_samples);
	moved = MIN((dword)encoder->output_position, (dword)rest);
	if (output && moved > 0)
	{
		size = moved;
		if (size > encoder->input_end)
			size = encoder->input_end;
		if (output_size < encoder->sample_bytes * size)
			return k_wmav_fail;
		samples_to_short(encoder->output, output, size);
		*output_written = encoder->sample_bytes * size;
	}
	encoder->input_position -= (short)MIN(encoder->input_position, (int)moved);
	encoder->output_position -= (short)moved;
	encoder->state = k_encoder_flushing;
	// 4. Move everything on: the input, its analysis and its times by a packet, the output and the counts by `moved`
	if (encoder->planned_superframes != 0 || encoder->output_position != 0)
	{
		for (i = 0; i < (int)(encoder->history - packet_samples + encoder->input_count); i++)
		{
			encoder->raw_input_buffer[i] = encoder->raw_input_buffer[packet_samples + i];
			encoder->input_buffer[i] = encoder->input_buffer[packet_samples + i];
		}
		for (i = 0; i < (int)(encoder->history + encoder->lookahead_samples); i++)
			encoder->filtered_buffer[i] = encoder->filtered_buffer[packet_samples + i];
		size = MAX(encoder->order + encoder->history_samples, encoder->music_samples);
		for (i = moved - size; i < encoder->output_position; i++)
			encoder->output[(int)(i - moved)] = encoder->output[i];
		encoder->input_count -= moved;
		encoder->input_end -= moved;
		size = encoder->packet_superframes * encoder->frame_parts * encoder->superframe_frames;
		for (i = 0; i < encoder->part_analysis_count - size; i++)
			encoder->part_analyses[i] = encoder->part_analyses[i + size];
		encoder_shift_input_times(encoder);
	}
	return k_wmav_ok;
}
