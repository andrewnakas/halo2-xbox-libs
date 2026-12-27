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

// Appends the bits of the superframe just coded to the buffer, with the bit for speech or music and, for a superframe that is
// not full, its count of samples in front. k_wmav_fail if the buffer has no room.
// @retail 0x3391ea
HRESULT encoder_append_superframe(s_wmav_encoder *encoder, int speech, s_wmav_superframe *info)
{
	int bits, i, k;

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
	for (k = -1; k < encoder->time_stamp_count - 1; k++)
	{
		if (info->output_position < encoder->time_stamps[k + 1].sample)
			break;
	}
	encoder->superframe_times[encoder->superframe_count] = (info->output_position - encoder->time_stamps[k].sample) * 10000000 / encoder->samples_per_second + encoder->time_stamps[k].time;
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
			bits_put(encoder->buffer, encoder->buffer_bits, info->short_samples, 12);
			encoder->buffer_bits += 12;
			encoder->superframe_samples[encoder->superframe_count] = info->short_samples;
		}
	}
	bits_move(encoder->coded, encoder->coded_read, encoder->buffer, encoder->buffer_bits, bits);
	encoder->buffer_bits += bits;
	if (encoder->buffer_bits >= encoder->buffer_size * 8)
		return k_wmav_fail;
	return k_wmav_ok;
}

// Fills a packet: its head, the bits left over from the last superframe, then the first bits of the buffer. The rest of a
// superframe that does not fit waits in left_buffer for the next packet. k_wmav_fail if the left over bits are more than the head
// can tell.
// @retail 0x3393a2
HRESULT encoder_write_packet(s_wmav_encoder *encoder, byte *packet, dword size, dword *written, int *samples, int64 *time)
{
	int extra = 0;
	int extra_position = 0;
	int room = size * 8 - encoder->header_bits;
	int number, i, count, next, max, width, used;
	dword bytes;
	int *bits;

	room = MIN(encoder->buffer_bits + encoder->left_bits, room);
	if (encoder->left_bits + encoder->header_bits > (int)(size * 8))
	{
		extra = encoder->left_bits + encoder->header_bits - size * 8;
		extra_position = size * 8 - encoder->header_bits;
		encoder->left_bits = extra_position;
	}
	number = encoder->packet_number++;
	if (encoder->packet_number >= 1 << encoder->packet_number_width)
		encoder->packet_number = 0;
	count = 0;
	width = encoder->packet_number_width;
	max = (1 << encoder->superframe_count_width) - 1;
	room -= encoder->left_bits;
	if (room < 0)
		return k_wmav_fail;
	if (encoder->left_bits >= 1 << encoder->left_bits_width)
		return k_wmav_fail;
	for (i = 0; i < k_wmav_most_superframes; i++)
	{
		if (encoder->superframe_bits[i] == -1 || encoder->superframe_bits[i] >= room)
			break;
		count++;
		if (count == max - 1)
			break;
	}
	*samples = 0;
	next = i;
	width += encoder->joint_lsf_width + encoder->left_bits_width + encoder->superframe_count_width;
	if ((dword)width > 32)
		return k_wmav_fail;
	number = (number << encoder->joint_lsf_width) + 1;
	number = (number << encoder->superframe_count_width) + count;
	number = (number << encoder->left_bits_width) + encoder->left_bits;
	bits_put(packet, 0, number, width);
	bits_move(encoder->left_buffer, 0, packet, width, encoder->left_bits);
	width += encoder->left_bits;
	bits_move(encoder->buffer, 0, packet, width, room);
	used = width + room;
	bytes = (dword)used >> 3;
	if (bytes < size)
	{
		int rest = bytes * 8 + 8 - width - room;

		if (rest > 0)
			bits_put(packet, used, 0, rest);
		bytes++;
		for (; bytes < size; bytes++)
			packet[bytes] = 0;
	}
	*written = size;
	if (count == max - 1)
		next = i + 1;
	bits = &encoder->superframe_bits[next];
	if (*bits == -1)
	{
		if (encoder->buffer_bits <= room)
		{
			encoder->buffer_bits = 0;
			encoder->left_bits = 0;
			next = -1;
		}
		else
		{
			bits_move(encoder->buffer, room, encoder->left_buffer, 0, encoder->buffer_bits - room);
			encoder->left_bits = encoder->buffer_bits - room;
			encoder->buffer_bits = 0;
			next = -1;
		}
	}
	else if (count == max - 1)
	{
		if (*bits <= room)
		{
			bits_move(encoder->buffer, *bits, encoder->buffer, 0, encoder->buffer_bits - *bits);
			encoder->buffer_bits -= *bits;
			encoder->left_bits = 0;
		}
		else
		{
			bits_move(encoder->buffer, room, encoder->left_buffer, 0, *bits - room);
			bits_move(encoder->buffer, *bits, encoder->buffer, 0, encoder->buffer_bits - *bits);
			encoder->left_bits = *bits - room;
			encoder->buffer_bits -= *bits;
		}
	}
	else
	{
		bits_move(encoder->buffer, room, encoder->left_buffer, 0, *bits - room);
		bits_move(encoder->buffer, *bits, encoder->buffer, 0, encoder->buffer_bits - *bits);
		encoder->left_bits = *bits - room;
		encoder->buffer_bits -= *bits;
	}
	if ((dword)encoder->left_bits > 0)
	{
		encoder->left_samples = encoder->superframe_samples[count - 1];
		for (i = 0; i < count; i++)
			*samples += encoder->superframe_samples[i];
	}
	else
	{
		encoder->left_samples = 0;
		for (i = 0; i < count; i++)
			*samples += encoder->superframe_samples[i];
	}
	*time = encoder->superframe_times[0];
	if (extra != 0)
	{
		encoder->left_bits = extra;
		bits_move(encoder->left_buffer, extra_position, encoder->left_buffer, 0, extra);
	}
	if (next == -1)
	{
		for (i = 0; i < k_wmav_most_superframes; i++)
			encoder->superframe_bits[i] = -1;
		encoder->superframe_times[0] = (int64)(dword)encoder->superframe_samples[count - 1] * 10000000 / encoder->samples_per_second
			+ encoder->superframe_times[count - 1];
	}
	else
	{
		int first = encoder->superframe_bits[next];
		int to = 0;

		for (i = next; i < k_wmav_most_superframes; i++)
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

// Remembers the time that the caller gives for the first sample of its input.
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

// The input moves on by one packet: counts the noted times from the new start, and forgets those in front of it except the last
// one.
// @retail 0x3397f6
void encoder_shift_input_times(s_wmav_encoder *encoder)
{
	int count = encoder->packet_superframes * encoder->superframe_frames * encoder->frame_samples;
	word first = encoder->time_stamp_count;
	word i, from;

	for (i = 0; i < encoder->time_stamp_count; i++)
	{
		if (encoder->time_stamps[i].sample - count >= 0)
		{
			first = i;
			break;
		}
	}
	encoder->time_stamps[-1].sample = encoder->time_stamps[first - 1].sample - count;
	encoder->time_stamps[-1].time = encoder->time_stamps[first - 1].time;
	for (i = 0, from = first; from < encoder->time_stamp_count; i++, from++)
	{
		encoder->time_stamps[i].sample = encoder->time_stamps[from].sample - count;
		encoder->time_stamps[i].time = encoder->time_stamps[from].time;
	}
	encoder->time_stamp_count -= first;
	for (; i < encoder->time_stamp_capacity; i++)
	{
		encoder->time_stamps[i].sample = 0;
		encoder->time_stamps[i].time = 0;
	}
}

// Codes one superframe and appends its bits to the buffer. Fails as its steps do.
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

// Takes samples until a packet and what the encoder must see behind it are there; then codes the packet. Without enough input
// it writes 0 bytes and succeeds.
// @retail 0x339a62
HRESULT __stdcall speech_encoder_encode(void *handle, const void *samples_in, dword input_size, dword *used, int64 time, byte *packet, dword packet_size,
	dword *written, int *samples, int64 *packet_time, short *output, dword output_size, dword *output_written, void *reserved)
{
	s_wmav_encoder *encoder = handle;
	const short *input = samples_in;
	HRESULT result;
	int count, superframes, packet_samples, size, first;
	dword i;

	if (encoder == 0 || input == 0 || used == 0 || packet == 0 || written == 0 || output != 0 && output_written == 0)
		return k_wmav_bad_argument;
	if (!encoder->ready)
		return k_wmav_fail;
	encoder->real_fft = fourier_transform_real;
	encoder->complex_fft = fourier_inverse_real;
	if (cpu_has_sse())
		FLUSH_TO_ZERO();
	if (encoder->order != 10 && encoder->order != 16)
		return k_wmav_fail;
	count = encoder->packet_samples;
	encoder_note_input_time(encoder, time);
	for (i = 0; i < input_size / encoder->sample_bytes && encoder->input_count + i < encoder->lookahead_samples + count; i++)
	{
		encoder->input[encoder->input_count + i] = input[i];
		encoder->raw_input[encoder->input_count + i] = encoder->input[encoder->input_count + i];
	}
	encoder->input_count += i;
	*used = i * encoder->sample_bytes;
	if (encoder->input_count < encoder->lookahead_samples + count)
	{
		*written = 0;
		if (samples)
			*samples = 0;
		if (output)
			*output_written = 0;
		return k_wmav_ok;
	}
	encoder->wants_output = 1;
	if (output == 0)
		encoder->wants_output = 0;
	encoder_filter_input(encoder);
	result = encoder_analyse_parts(encoder);
	if (result != 0)
		return result;
	superframes = encoder_cut_superframes(encoder);
	encoder_blend_input_at_transitions(encoder);
	for (first = 0; first < superframes; first++)
	{
		result = encoder_encode_superframe(encoder, first);
		if (result != 0)
			return result;
	}
	encoder->input_position = encoder->superframes[superframes].input_position;
	encoder->output_position = encoder->superframes[superframes].output_position;
	encoder->packets++;
	if (encoder->packets > 0x7fff)
		encoder->packets = 0x7fff;
	encoder->calls++;
	if (encoder->calls > 0xffffffff)
		encoder->calls = 0xffffffff;
	encoder_keep_last_superframe(encoder, superframes);
	result = encoder_write_packet(encoder, packet, packet_size, written, &packet_samples, &time);
	if (result != 0)
		return result;
	if (samples)
		*samples = packet_samples;
	if (packet_time)
		*packet_time = time;
	if (output)
	{
		if ((short)output_size < (short)encoder->sample_bytes * (short)count)
			return k_wmav_fail;
		samples_to_short(encoder->output, output, count);
		*output_written = encoder->sample_bytes * count;
	}
	memcpy(encoder->raw_input_buffer, encoder->raw_input_buffer + count, (encoder->input_count - count + encoder->history) * sizeof(short));
	memcpy(encoder->input_buffer, encoder->input_buffer + count, (encoder->input_count - count + encoder->history) * sizeof(short));
	memcpy(encoder->filtered_buffer, encoder->filtered_buffer + count, (encoder->history + encoder->lookahead_samples) * sizeof(float));
	size = MAX(encoder->order + encoder->history_samples, encoder->music_samples);
	first = count - size;
	memcpy(encoder->output + first - count, encoder->output + first, (encoder->output_position - first) * sizeof(float));
	if (encoder->output_position < count || encoder->input_position < count || encoder->input_count < (dword)count)
		return k_wmav_fail;
	encoder->input_count -= count;
	encoder->output_position -= count;
	encoder->input_position -= count;
	size = encoder->packet_superframes * encoder->frame_parts * encoder->superframe_frames;
	for (i = 0; i < (dword)(encoder->part_analysis_count - size); i++)
		encoder->part_analyses[i] = encoder->part_analyses[i + size];
	encoder_shift_input_times(encoder);
	if (encoder->state == k_encoder_new)
		encoder->state = k_encoder_running;
	return k_wmav_ok;
}

// At the end of the input: codes the next packet, with silence behind the last sample. Writes 0 bytes when nothing is left.
// @retail 0x339e42
HRESULT __stdcall speech_encoder_flush(void *handle, byte *packet, dword packet_size, dword *written, int *samples, int64 *packet_time,
	short *output, int output_size, dword *output_written, void *reserved)
{
	s_wmav_encoder *encoder = handle;
	HRESULT result;
	int count, superframes, packet_samples, i, rest, size, index;
	dword done;
	int64 time;

	if (encoder == 0 || packet == 0 || written == 0 || output != 0 && output_written == 0)
		return k_wmav_bad_argument;
	if (!encoder->ready)
		return k_wmav_fail;
	encoder->real_fft = fourier_transform_real;
	encoder->complex_fft = fourier_inverse_real;
	if (cpu_has_sse())
		FLUSH_TO_ZERO();
	count = encoder->packet_samples;
	encoder->wants_output = 1;
	if (output == 0)
		encoder->wants_output = 0;
	if (encoder->state != k_encoder_flushing)
	{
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
	if (encoder->planned_superframes == 0)
	{
		if (encoder->left_bits + encoder->buffer_bits != 0)
		{
			result = encoder_write_packet(encoder, packet, packet_size, written, &packet_samples, &time);
			if (result != 0)
				return result;
			if (samples)
				*samples = packet_samples;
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
		result = encoder_write_packet(encoder, packet, packet_size, written, &packet_samples, &time);
		if (result != 0)
			return result;
		if (samples)
			*samples = packet_samples;
		if (packet_time)
			*packet_time = time;
	}
	rest = MIN(encoder->input_count, (dword)count);
	done = MIN((dword)encoder->output_position, (dword)rest);
	if (output && done > 0)
	{
		size = done;
		if (size > encoder->input_end)
			size = encoder->input_end;
		if (output_size < encoder->sample_bytes * size)
			return k_wmav_fail;
		samples_to_short(encoder->output, output, size);
		*output_written = encoder->sample_bytes * size;
	}
	encoder->input_position -= (short)MIN(encoder->input_position, (int)done);
	encoder->output_position -= (short)done;
	encoder->state = k_encoder_flushing;
	if (encoder->planned_superframes != 0 || encoder->output_position != 0)
	{
		for (i = 0; i < (int)(encoder->history - count + encoder->input_count); i++)
		{
			encoder->raw_input_buffer[i] = encoder->raw_input_buffer[count + i];
			encoder->input_buffer[i] = encoder->input_buffer[count + i];
		}
		for (i = 0; i < (int)(encoder->history + encoder->lookahead_samples); i++)
			encoder->filtered_buffer[i] = encoder->filtered_buffer[count + i];
		size = MAX(encoder->order + encoder->history_samples, encoder->music_samples);
		for (i = done - size; i < encoder->output_position; i++)
			encoder->output[(int)(i - done)] = encoder->output[i];
		encoder->input_count -= done;
		encoder->input_end -= done;
		size = encoder->packet_superframes * encoder->frame_parts * encoder->superframe_frames;
		for (i = 0; i < encoder->part_analysis_count - size; i++)
			encoder->part_analyses[i] = encoder->part_analyses[i + size];
		encoder_shift_input_times(encoder);
	}
	return k_wmav_ok;
}
