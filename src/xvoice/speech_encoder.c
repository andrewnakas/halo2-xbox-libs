// The work of an encoder from samples to packets: begin with speech_encoder_encode, and with speech_encoder_flush for the end of the input.
// encoder_encode_superframe hands each superframe to encoder_encode_speech (speech_encode_frames.c).
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memcpy(void *, const void *, unsigned int);

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) < (b) ? (a) : (b))

// Denormal numbers count as zero in the SSE unit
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

void fourier_transform_real();
void fourier_inverse_real();
int cpu_has_sse( void);
void encoder_filter_input(s_wmav_encoder *encoder);
HRESULT encoder_analyse_parts(s_wmav_encoder *encoder);
int encoder_cut_superframes(s_wmav_encoder *encoder);
void encoder_blend_input_at_transitions(s_wmav_encoder *encoder);
void encoder_keep_last_superframe(s_wmav_encoder *encoder, int count);
void samples_to_short(const float *from, short *to, int count);
void encoder_collect_filters(s_wmav_encoder *encoder, int superframe);
HRESULT encoder_classify_frames(s_wmav_encoder *encoder, int superframe);
HRESULT encoder_reset_last_lsf(s_wmav_encoder *encoder);
HRESULT encoder_quantize_lsf(s_wmav_encoder *encoder);
HRESULT encoder_prime_speech(s_wmav_encoder *encoder);
HRESULT encoder_music_buffer_room(s_wmav_encoder *encoder, int superframe);
HRESULT rate_control_plan_superframe(s_wmav_encoder *encoder, int superframe);
HRESULT encoder_encode_speech(s_wmav_encoder *encoder, int superframe);

// Appends the bits of the superframe just coded to the buffer: a bit for speech (1) or music, for speech a bit that says whether the
// superframe is short, then for a short one its count of samples, then the coded bits. Notes where the superframe begins and its time.
// k_wmav_fail if the buffer has no room.
// @retail 0x3391ea
HRESULT encoder_append_superframe(s_wmav_encoder *encoder, int speech, s_wmav_superframe *info)
{
	int bits, i, stamp;

	// the first free place of the list
	encoder->superframe_count = 0;
	bits = encoder->coded_bits;
	encoder->coded_written = (short)encoder->coded_bits;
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
	// the last noted time in front of the superframe, and from there on by the count of samples
	for (stamp = -1; stamp < encoder->time_stamp_count - 1; stamp++)
	{
		if (info->output_position < encoder->time_stamps[stamp + 1].sample)
			break;
	}
	encoder->superframe_times[encoder->superframe_count] = (info->output_position - encoder->time_stamps[stamp].sample) * k_time_units_per_second / encoder->samples_per_second + encoder->time_stamps[stamp].time;
	bits_put(encoder->buffer, encoder->buffer_bits, speech, 1);
	encoder->buffer_bits++;
	if (speech == 1)
	{
		int flag = 0;

		if (info->short_samples >= 0)
			flag = 1;
		bits_put(encoder->buffer, encoder->buffer_bits, flag, 1);
		encoder->buffer_bits++;
		if (flag)
		{
			bits_put(encoder->buffer, encoder->buffer_bits, info->short_samples, k_short_samples_width);
			encoder->buffer_bits += k_short_samples_width;
			encoder->superframe_samples[encoder->superframe_count] = info->short_samples;
		}
	}
	bits_move(encoder->coded, encoder->coded_read, encoder->buffer, encoder->buffer_bits, bits);
	encoder->buffer_bits += bits;
	if (encoder->buffer_bits >= encoder->buffer_size * 8)
		return k_wmav_fail;
	return k_wmav_ok;
}

// Fills a packet: its head, the bits left over from the last superframe, then the first bits of the buffer. The rest of a superframe that
// does not fit waits in left_buffer for the next packet. `samples` receives how many samples the superframes that begin in the packet have,
// `time` the time of the first one. k_wmav_fail if the left over bits are more than the head can tell, or if the head has more than 32
// bits.
// @retail 0x3393a2
HRESULT encoder_write_packet(s_wmav_encoder *encoder, byte *packet, dword size, dword *written, int *samples, int64 *time)
{
	int still_left = 0;
	int still_left_position = 0;
	int new_bits = size * 8 - encoder->header_bits;
	int head, i, begin_count, next_superframe, most_count, position, end;
	dword bytes;
	int *next_bits;

	new_bits = MIN(encoder->buffer_bits + encoder->left_bits, new_bits);
	if (encoder->left_bits + encoder->header_bits > (int)(size * 8))
	{
		// the left over bits alone are more than a packet: the last of them wait once more
		still_left = encoder->left_bits + encoder->header_bits - size * 8;
		still_left_position = size * 8 - encoder->header_bits;
		encoder->left_bits = still_left_position;
	}
	// the number of the packet is the first part of the head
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
	// how many superframes begin in the packet; the highest value of the count would mean that more follow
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
	// head: packet number, 1 for shared line spectral frequencies, count of superframes, count of left over bits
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
	// what is behind the packet: the rest of the superframe that was cut goes to left_buffer, the other superframes to the start of the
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
			bits_move(encoder->buffer, new_bits, encoder->left_buffer, 0, *next_bits - new_bits);
			bits_move(encoder->buffer, *next_bits, encoder->buffer, 0, encoder->buffer_bits - *next_bits);
			encoder->left_bits = *next_bits - new_bits;
			encoder->buffer_bits -= *next_bits;
		}
	}
	else
	{
		bits_move(encoder->buffer, new_bits, encoder->left_buffer, 0, *next_bits - new_bits);
		bits_move(encoder->buffer, *next_bits, encoder->buffer, 0, encoder->buffer_bits - *next_bits);
		encoder->left_bits = *next_bits - new_bits;
		encoder->buffer_bits -= *next_bits;
	}
	// as in the original: both ways count the same, and with no superframe in the packet left_samples is read in front of the list
	if ((dword)encoder->left_bits > 0)
	{
		encoder->left_samples = encoder->superframe_samples[begin_count - 1];
		for (i = 0; i < begin_count; i++)
			*samples += encoder->superframe_samples[i];
	}
	else
	{
		encoder->left_samples = 0;
		for (i = 0; i < begin_count; i++)
			*samples += encoder->superframe_samples[i];
	}
	*time = encoder->superframe_times[0];
	if (still_left != 0)
	{
		encoder->left_bits = still_left;
		bits_move(encoder->left_buffer, still_left_position, encoder->left_buffer, 0, still_left);
	}
	// the list of superframes moves on too
	if (next_superframe == -1)
	{
		for (i = 0; i < k_wmav_most_superframes; i++)
			encoder->superframe_bits[i] = -1;
		encoder->superframe_times[0] = (int64)(dword)encoder->superframe_samples[begin_count - 1] * k_time_units_per_second / encoder->samples_per_second
			+ encoder->superframe_times[begin_count - 1];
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

// Remembers the time that the caller gives for the first sample of its input, if it lies behind the last noted one and at least a
// superframe of samples has come since.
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

// The input moves on by one packet: counts the noted times from the new start, and forgets those in front of it except the last one, which
// goes to time_stamps[-1].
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

// Codes one superframe of the list and appends its bits to the buffer. Fails as its steps do. A superframe of music would only get its bit
// for the kind here; its data are not made in this build.
// @retail 0x33995a
HRESULT encoder_encode_superframe(s_wmav_encoder *encoder, int index)
{
	HRESULT result;
	byte last_type = encoder->superframes[index - 1].type;
	int frame;

	if (encoder->superframes[index].type == k_superframe_speech)
	{
		frame = encoder->superframes[index].input_position / encoder->superframe_length;
		encoder_collect_filters(encoder, frame);
		result = encoder_classify_frames(encoder, frame);
		if (result != 0)
			return result;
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
		result = encoder_music_buffer_room(encoder, index);
		if (result != 0)
			return result;
		result = rate_control_plan_superframe(encoder, index);
		if (result != 0)
			return result;
		result = encoder_encode_speech(encoder, frame);
		if (result != 0)
			return result;
		result = encoder_append_superframe(encoder, 1, &encoder->superframes[index]);
		if (result != 0)
			return result;
	}
	else if (encoder->superframes[index].type == k_superframe_music)
	{
		if (encoder->superframes[index].samples != 0)
		{
			result = encoder_music_buffer_room(encoder, index);
			if (result != 0)
				return result;
			result = rate_control_plan_superframe(encoder, index);
			if (result != 0)
				return result;
			result = encoder_append_superframe(encoder, 0, &encoder->superframes[index]);
			if (result != 0)
				return result;
		}
	}
	return k_wmav_ok;
}

// Takes samples until a packet and what the encoder must see behind it are there; then codes the packet. `used` receives the bytes taken
// from the input. Without enough input it writes 0 bytes and succeeds. `output` may be null; else it receives what the decoder will make of
// the packet. k_wmav_bad_argument for a null pointer, k_wmav_fail for an encoder that is not set up or too little room for the output; else
// fails as the steps do.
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
	encoder->forward_fft = fourier_transform_real;
	encoder->inverse_fft = fourier_inverse_real;
	if (cpu_has_sse())
		FLUSH_TO_ZERO();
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
	// 2. Analyse them, and code the superframes that begin in the packet
	encoder->wants_output = 1;
	if (output == 0)
		encoder->wants_output = 0;
	encoder_filter_input(encoder);
	result = encoder_analyse_parts(encoder);
	if (result != 0)
		return result;
	superframes = encoder_cut_superframes(encoder);
	encoder_blend_input_at_transitions(encoder);
	for (position = 0; position < superframes; position++)
	{
		result = encoder_encode_superframe(encoder, position);
		if (result != 0)
			return result;
	}
	// 3. Write the packet. The superframe behind the last one tells where the next packet begins.
	encoder->input_position = encoder->superframes[superframes].input_position;
	encoder->output_position = encoder->superframes[superframes].output_position;
	encoder->packets++;
	if (encoder->packets > 0x7fff)
		encoder->packets = 0x7fff;
	encoder->calls++;
	// as in the original: never true
	if (encoder->calls > 0xffffffff)
		encoder->calls = 0xffffffff;
	encoder_keep_last_superframe(encoder, superframes);
	result = encoder_write_packet(encoder, packet, packet_size, written, &samples_written, &time);
	if (result != 0)
		return result;
	if (samples)
		*samples = samples_written;
	if (packet_time)
		*packet_time = time;
	if (output)
	{
		// as in the original: compared as 16-bit numbers
		if ((short)output_size < (short)encoder->sample_bytes * (short)packet_samples)
			return k_wmav_fail;
		samples_to_short(encoder->output, output, packet_samples);
		*output_written = encoder->sample_bytes * packet_samples;
	}
	// 4. Everything moves on by one packet: inputs with their history, output with what the filters need of it, positions, analysed parts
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

// At the end of the input: codes the next packet, with silence behind the last sample. To be called until it writes 0 bytes: then nothing
// is left. The arguments and errors are those of speech_encoder_encode, without input.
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
	encoder->forward_fft = fourier_transform_real;
	encoder->inverse_fft = fourier_inverse_real;
	if (cpu_has_sse())
		FLUSH_TO_ZERO();
	packet_samples = encoder->packet_samples;
	encoder->wants_output = 1;
	if (output == 0)
		encoder->wants_output = 0;
	if (encoder->state != k_encoder_flushing)
	{
		// the first call: the input ends here, the rest of the buffer becomes silence
		encoder->input_end = encoder->input_count;
		if (encoder->input_count < encoder->input_size - encoder->history)
		{
			rest = encoder->input_size - encoder->history - encoder->input_count;
			for (i = 0; i < rest; i++)
			{
				encoder->input[encoder->input_count + i] = 0;
				encoder->raw_input[encoder->input_count + i] = 0;
			}
			encoder->input_count += rest;
		}
		encoder_filter_input(encoder);
		result = encoder_analyse_parts(encoder);
		if (result != 0)
			return result;
	}
	else if (encoder->input_count >= encoder->lookahead_samples - encoder->history)
	{
		if (encoder->input_count < encoder->input_size - encoder->history)
		{
			rest = encoder->input_size - encoder->history - encoder->input_count;
			for (i = 0; i < rest; i++)
			{
				encoder->input[encoder->input_count + i] = 0;
				encoder->raw_input[encoder->input_count + i] = 0;
			}
		}
		encoder_filter_input(encoder);
		result = encoder_analyse_parts(encoder);
		if (result != 0)
			return result;
	}
	// no superframe left: only bits may wait still
	if (encoder->planned_superframes == 0)
	{
		if (encoder->left_bits + encoder->buffer_bits != 0)
		{
			result = encoder_write_packet(encoder, packet, packet_size, written, &samples_written, &time);
			if (result != 0)
				return result;
			if (samples)
				*samples = samples_written;
			if (packet_time)
				*packet_time = time;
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
		superframes = encoder_cut_superframes(encoder);
		encoder_blend_input_at_transitions(encoder);
		for (index = 0; index < superframes; index++)
		{
			result = encoder_encode_superframe(encoder, index);
			if (result != 0)
				return result;
		}
		encoder->input_position = encoder->superframes[superframes].input_position;
		encoder->output_position = encoder->superframes[superframes].output_position;
		encoder_keep_last_superframe(encoder, superframes);
		if (encoder->planned_superframes == encoder->ready_superframes)
			encoder->planned_superframes = 0;
		result = encoder_write_packet(encoder, packet, packet_size, written, &samples_written, &time);
		if (result != 0)
			return result;
		if (samples)
			*samples = samples_written;
		if (packet_time)
			*packet_time = time;
	}
	// how far everything moves on: a packet, or less at the very end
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
	// as at the end of speech_encoder_encode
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
