// Speech codec "wmav": releasing an encoder, encoding a superframe, and writing the packets.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memset(void *, int, unsigned int);
void *memcpy(void *, const void *, unsigned int);

void prvDeletePCP(s_wmav_pcp *pcp);
void WMAVoiceRealForwFFT();
void wmsCcsFft();
int g_SupportSSE1();
void prvHighPassFilter(s_wmav_encoder *encoder);
HRESULT prvPitchClassParameters(s_wmav_encoder *encoder);
int function_34077e(s_wmav_encoder *encoder);
void prvGenerateMusicInputForTransitions(s_wmav_encoder *encoder);
void prvShiftPacketStructureInfo(s_wmav_encoder *encoder, int count);
void prvCopySamplesOut(const float *from, short *to, int count);
void prvLPCAnalysis(s_wmav_encoder *encoder, int frame);
HRESULT prvPitchClass(s_wmav_encoder *encoder, int frame);
HRESULT prvInitializePrevLSFInt(s_wmav_encoder *encoder);
HRESULT prvSuperframeLSPQuantization(s_wmav_encoder *encoder);
HRESULT prvGhostSpeechEncoder(s_wmav_encoder *encoder);
HRESULT prvRealignWMABitstreamBuffer(s_wmav_encoder *encoder, int index);
HRESULT prvBitRateControl(s_wmav_encoder *encoder, int index);
HRESULT prvExcitationEncoding(s_wmav_encoder *encoder, int frame);

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define FREE(p) if (p) function_33e157(p)

// denormal numbers count as zero in the SSE unit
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

void __stdcall wmavencDelete(s_wmav_encoder *encoder)
{
	word i;

	if (encoder == 0)
		return;
	FREE(encoder->field_4748);
	FREE(encoder->field_4750);
	FREE(encoder->field_475c);
	for (i = 0; i < encoder->field_10; i++)
	{
		if (encoder->field_5804 && encoder->field_5804[i])
			function_33e157(encoder->field_5804[i]);
		if (encoder->field_5808 && encoder->field_5808[i])
			function_33e157(encoder->field_5808[i]);
		if (encoder->field_580c && encoder->field_580c[i])
			function_33e157(encoder->field_580c[i]);
		if (encoder->field_5814 && encoder->field_5814[i])
			function_33e157(encoder->field_5814[i]);
		if (encoder->field_5810 && encoder->field_5810[i])
			function_33e157(encoder->field_5810[i]);
	}
	FREE(encoder->field_5804);
	FREE(encoder->field_5808);
	FREE(encoder->field_580c);
	FREE(encoder->field_5814);
	FREE(encoder->field_5810);
	FREE(encoder->sub_pcp);
	FREE(encoder->field_5960);
	FREE(encoder->field_5970);
	FREE(encoder->field_5968);
	FREE(encoder->field_4784);
	FREE(encoder->buffer);
	FREE(encoder->field_4710);
	FREE(encoder->field_470c);
	FREE(encoder->field_4708);
	FREE(encoder->field_4704);
	FREE(encoder->left_buffer);
	FREE(encoder->field_715c);
	FREE(encoder->field_4638);
	if (encoder->field_20 != 1)
	{
		int count = encoder->sub_pcp_count + 1;

		FREE(encoder->field_4664);
		FREE(encoder->field_4660);
		FREE(encoder->field_465c);
		FREE(encoder->field_463c);
		FREE(encoder->field_4640);
		FREE(encoder->field_4644);
		FREE(encoder->field_4648);
		FREE(encoder->field_464c);
		FREE(encoder->field_4658);
		FREE(encoder->field_4654);
		FREE(encoder->field_4668);
		encoder->field_5988 -= count / 2;
		FREE(encoder->field_5988);
		encoder->field_596c -= count / 2;
		FREE(encoder->field_596c);
	}
	FREE(encoder->field_4634);
	FREE(encoder->field_7150);
	FREE(encoder->rate_control);
	FREE(encoder->mode_bits);
	encoder->superframes--;
	FREE(encoder->superframes);
	if (encoder->field_20 != 1)
	{
		if (encoder->music_encoder && encoder->music.free)
		{
			encoder->music.free(encoder->music_encoder);
			encoder->music_encoder = 0;
		}
		FREE(encoder->field_9230);
	}
	encoder->time_stamps--;
	FREE(encoder->time_stamps);
	prvDeletePCP(&encoder->pcp);
	encoder->ready = 0;
	memset(encoder, 0, sizeof(s_wmav_encoder));
	function_33e157(encoder);
}

// appends the bits of a superframe to the buffer
HRESULT prvPutEncodingBits(s_wmav_encoder *encoder, int speech, s_wmav_packet_info *info)
{
	int bits, i, k;
	s_wmav_time_stamp *stamp;

	encoder->superframe_count = 0;
	bits = encoder->field_327c;
	encoder->field_460c = (short)bits;
	for (i = 0; i < 0x640; i++)
	{
		if (encoder->superframe_bits[i] == -1)
			break;
		encoder->superframe_count++;
	}
	encoder->superframe_bits[encoder->superframe_count] = encoder->buffer_bits;
	encoder->superframe_samples[encoder->superframe_count] = info->field_c;
	if (speech)
	{
		if (encoder->buffer_bits + bits + 2 >= encoder->buffer_size * 8)
			return WMAV_FAIL;
	}
	else
	{
		if (encoder->buffer_bits + bits + 1 >= encoder->buffer_size * 8)
			return WMAV_FAIL;
	}
	for (k = -1; k < encoder->time_stamp_count - 1; k++)
	{
		if (info->field_8 < encoder->time_stamps[k + 1].sample)
			break;
	}
	stamp = &encoder->time_stamps[k];
	encoder->superframe_times[encoder->superframe_count] = (info->field_8 - stamp->sample) * 10000000 / encoder->samples_per_second + stamp->time;
	prvInsertBits(encoder->buffer, encoder->buffer_bits, speech, 1);
	encoder->buffer_bits++;
	if (speech == 1)
	{
		int flag = 0;

		if (info->field_18 >= 0)
			flag = 1;
		prvInsertBits(encoder->buffer, encoder->buffer_bits, flag, 1);
		encoder->buffer_bits++;
		if (flag)
		{
			prvInsertBits(encoder->buffer, encoder->buffer_bits, info->field_18, 12);
			encoder->buffer_bits += 12;
			encoder->superframe_samples[encoder->superframe_count] = info->field_18;
		}
	}
	prvMoveBits(encoder->field_3280, encoder->field_4608, encoder->buffer, encoder->buffer_bits, bits);
	encoder->buffer_bits += bits;
	return encoder->buffer_bits < encoder->buffer_size * 8 ? WMAV_OK : WMAV_FAIL;
}

// fills a packet with the first bits of the buffer
HRESULT prvOutputPacketBits(s_wmav_encoder *encoder, byte *packet, dword size, dword *written, int *samples, int64 *time)
{
	int extra = 0;
	int extra_position = 0;
	int room = size * 8 - encoder->header_bits;
	int number, i, count, next, max, width, used;
	dword bytes;

	room = MIN(encoder->buffer_bits + encoder->left_bits, room);
	if (encoder->left_bits + encoder->header_bits > (int)(size * 8))
	{
		extra = encoder->left_bits + encoder->header_bits - size * 8;
		extra_position = size * 8 - encoder->header_bits;
		encoder->left_bits = extra_position;
	}
	number = encoder->packet_number++;
	if (encoder->packet_number >= 1 << encoder->field_50)
		encoder->packet_number = 0;
	count = 0;
	width = encoder->field_50;
	max = (1 << encoder->field_58) - 1;
	room -= encoder->left_bits;
	if (room < 0 || encoder->left_bits >= 1 << encoder->field_64)
		return WMAV_FAIL;
	for (i = 0; i < 0x640; i++)
	{
		if (encoder->superframe_bits[i] == -1 || encoder->superframe_bits[i] >= room)
			break;
		count++;
		if (count == max - 1)
			break;
	}
	*samples = 0;
	next = i;
	width += encoder->field_5c + encoder->field_64 + encoder->field_58;
	if ((dword)width > 32)
		return WMAV_FAIL;
	number = (number << encoder->field_5c) + 1;
	number = (number << encoder->field_58) + count;
	number = (number << encoder->field_64) + encoder->left_bits;
	prvInsertBits(packet, 0, number, width);
	prvMoveBits(encoder->left_buffer, 0, packet, width, encoder->left_bits);
	width += encoder->left_bits;
	prvMoveBits(encoder->buffer, 0, packet, width, room);
	used = width + room;
	bytes = (dword)used >> 3;
	if (bytes < size)
	{
		int rest = bytes * 8 + 8 - width - room;

		if (rest > 0)
			prvInsertBits(packet, used, 0, rest);
		bytes++;
		if (bytes < size)
			memset(packet + bytes, 0, size - bytes);
	}
	*written = size;
	if (count == max - 1)
		next = i + 1;
	if (encoder->superframe_bits[next] == -1)
	{
		if (encoder->buffer_bits <= room)
		{
			encoder->buffer_bits = 0;
			encoder->left_bits = 0;
			next = -1;
		}
		else
		{
			prvMoveBits(encoder->buffer, room, encoder->left_buffer, 0, encoder->buffer_bits - room);
			encoder->left_bits = encoder->buffer_bits - room;
			encoder->buffer_bits = 0;
			next = -1;
		}
	}
	else if (count == max - 1)
	{
		if (encoder->superframe_bits[next] <= room)
		{
			prvMoveBits(encoder->buffer, encoder->superframe_bits[next], encoder->buffer, 0, encoder->buffer_bits - encoder->superframe_bits[next]);
			encoder->buffer_bits -= encoder->superframe_bits[next];
			encoder->left_bits = 0;
		}
		else
		{
			prvMoveBits(encoder->buffer, room, encoder->left_buffer, 0, encoder->superframe_bits[next] - room);
			prvMoveBits(encoder->buffer, encoder->superframe_bits[next], encoder->buffer, 0, encoder->buffer_bits - encoder->superframe_bits[next]);
			encoder->left_bits = encoder->superframe_bits[next] - room;
			encoder->buffer_bits -= encoder->superframe_bits[next];
		}
	}
	else
	{
		prvMoveBits(encoder->buffer, room, encoder->left_buffer, 0, encoder->superframe_bits[next] - room);
		prvMoveBits(encoder->buffer, encoder->superframe_bits[next], encoder->buffer, 0, encoder->buffer_bits - encoder->superframe_bits[next]);
		encoder->left_bits = encoder->superframe_bits[next] - room;
		encoder->buffer_bits -= encoder->superframe_bits[next];
	}
	if ((dword)encoder->left_bits > 0)
	{
		encoder->field_74 = encoder->superframe_samples[count - 1];
		for (i = 0; i < count; i++)
			*samples += encoder->superframe_samples[i];
	}
	else
	{
		encoder->field_74 = 0;
		for (i = 0; i < count; i++)
			*samples += encoder->superframe_samples[i];
	}
	*time = encoder->superframe_times[0];
	if (extra != 0)
	{
		encoder->left_bits = extra;
		prvMoveBits(encoder->left_buffer, extra_position, encoder->left_buffer, 0, extra);
	}
	if (next == -1)
	{
		for (i = 0; i < 0x640; i++)
			encoder->superframe_bits[i] = -1;
		encoder->superframe_times[0] = (int64)(dword)encoder->superframe_samples[count - 1] * 10000000 / encoder->samples_per_second
			+ encoder->superframe_times[count - 1];
	}
	else
	{
		int first = encoder->superframe_bits[next];
		int to = 0;

		for (i = next; i < 0x640; i++)
		{
			if (encoder->superframe_bits[i] == -1)
				break;
			encoder->superframe_samples[to] = encoder->superframe_samples[i];
			encoder->superframe_times[to] = encoder->superframe_times[i];
			encoder->superframe_bits[to] = encoder->superframe_bits[i] - first;
			to++;
		}
		for (i = to; i < 0x640; i++)
		{
			if (encoder->superframe_bits[i] == -1)
				break;
			encoder->superframe_bits[i] = -1;
		}
	}
	return WMAV_OK;
}

void prvSaveInputTimeStamp(s_wmav_encoder *encoder, int64 time)
{
	if (time > encoder->time_stamps[encoder->time_stamp_count - 1].time
		&& (int)encoder->input_count >= encoder->time_stamps[encoder->time_stamp_count - 1].sample + encoder->field_10 * encoder->field_e)
	{
		encoder->time_stamps[encoder->time_stamp_count].time = time;
		encoder->time_stamps[encoder->time_stamp_count].sample = encoder->input_count;
		encoder->time_stamp_count++;
	}
}

// the input moved on by one superframe
void prvShiftInputTimeStamp(s_wmav_encoder *encoder)
{
	int count = encoder->field_12 * encoder->field_10 * encoder->field_e;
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
	for (; i < encoder->field_461c; i++)
	{
		encoder->time_stamps[i].sample = 0;
		encoder->time_stamps[i].time = 0;
	}
}

HRESULT prvEncodeSuperframe(s_wmav_encoder *encoder, int index)
{
	HRESULT result;
	byte last_type = encoder->superframes[index - 1].type;
	int frame;

	if (encoder->superframes[index].type == 1)
	{
		frame = encoder->superframes[index].field_4 / encoder->field_9244;
		prvLPCAnalysis(encoder, frame);
		result = prvPitchClass(encoder, frame);
		if (result != 0)
			return result;
		if (last_type == 0)
		{
			result = prvInitializePrevLSFInt(encoder);
			if (result != 0)
				return result;
		}
		result = prvSuperframeLSPQuantization(encoder);
		if (result != 0)
			return result;
		encoder->field_4630 = encoder->superframes[index].field_8;
		if (last_type == 0)
		{
			result = prvGhostSpeechEncoder(encoder);
			if (result != 0)
				return result;
		}
		result = prvRealignWMABitstreamBuffer(encoder, index);
		if (result != 0)
			return result;
		result = prvBitRateControl(encoder, index);
		if (result != 0)
			return result;
		result = prvExcitationEncoding(encoder, frame);
		if (result != 0)
			return result;
		result = prvPutEncodingBits(encoder, 1, &encoder->superframes[index]);
		if (result != 0)
			return result;
	}
	else if (encoder->superframes[index].type == 0)
	{
		if (encoder->superframes[index].field_c != 0)
		{
			result = prvRealignWMABitstreamBuffer(encoder, index);
			if (result != 0)
				return result;
			result = prvBitRateControl(encoder, index);
			if (result != 0)
				return result;
			result = prvPutEncodingBits(encoder, 0, &encoder->superframes[index]);
			if (result != 0)
				return result;
		}
	}
	return WMAV_OK;
}

HRESULT __stdcall wmavencEncode(void *handle, const void *samples_in, dword input_size, dword *used, int64 time, byte *packet, dword packet_size,
	dword *written, int *samples, int64 *packet_time, short *output, dword output_size, dword *output_written, void *reserved)
{
	s_wmav_encoder *encoder = handle;
	const short *input = samples_in;
	HRESULT result;
	int count, superframes, packet_samples, size, first;
	dword i;

	if (encoder == 0 || input == 0 || used == 0 || packet == 0 || written == 0 || output != 0 && output_written == 0)
		return WMAV_BAD_ARGUMENT;
	if (!encoder->ready)
		return WMAV_FAIL;
	encoder->real_fft = WMAVoiceRealForwFFT;
	encoder->complex_fft = wmsCcsFft;
	if (g_SupportSSE1())
		FLUSH_TO_ZERO();
	if (encoder->order != 10 && encoder->order != 16)
		return WMAV_FAIL;
	count = encoder->field_4620;
	prvSaveInputTimeStamp(encoder, time);
	for (i = 0; i < input_size / encoder->field_c && encoder->input_count + i < encoder->field_1c + count; i++)
	{
		encoder->field_4754[encoder->input_count + i] = input[i];
		encoder->field_474c[encoder->input_count + i] = encoder->field_4754[encoder->input_count + i];
	}
	encoder->input_count += i;
	*used = i * encoder->field_c;
	if (encoder->input_count < encoder->field_1c + count)
	{
		*written = 0;
		if (samples)
			*samples = 0;
		if (output)
			*output_written = 0;
		return WMAV_OK;
	}
	encoder->field_2c = 1;
	if (output == 0)
		encoder->field_2c = 0;
	prvHighPassFilter(encoder);
	result = prvPitchClassParameters(encoder);
	if (result != 0)
		return result;
	superframes = function_34077e(encoder);
	prvGenerateMusicInputForTransitions(encoder);
	for (first = 0; first < superframes; first++)
	{
		result = prvEncodeSuperframe(encoder, first);
		if (result != 0)
			return result;
	}
	encoder->field_38 = encoder->superframes[superframes].field_4;
	encoder->field_3c = encoder->superframes[superframes].field_8;
	encoder->field_34++;
	if (encoder->field_34 > 0x7fff)
		encoder->field_34 = 0x7fff;
	encoder->field_30++;
	if (encoder->field_30 > 0xffffffff)
		encoder->field_30 = 0xffffffff;
	prvShiftPacketStructureInfo(encoder, superframes);
	result = prvOutputPacketBits(encoder, packet, packet_size, written, &packet_samples, &time);
	if (result != 0)
		return result;
	if (samples)
		*samples = packet_samples;
	if (packet_time)
		*packet_time = time;
	if (output)
	{
		if ((short)output_size < (short)encoder->field_c * (short)count)
			return WMAV_FAIL;
		prvCopySamplesOut(encoder->output, output, count);
		*output_written = encoder->field_c * count;
	}
	memcpy(encoder->field_4748, encoder->field_4748 + count, (encoder->input_count - count + encoder->history) * sizeof(short));
	memcpy(encoder->field_4750, encoder->field_4750 + count, (encoder->input_count - count + encoder->history) * sizeof(short));
	memcpy(encoder->field_475c, encoder->field_475c + count, (encoder->history + encoder->field_1c) * sizeof(float));
	size = MAX(encoder->order + encoder->field_5994, encoder->field_9248);
	first = count - size;
	memcpy(encoder->output + first - count, encoder->output + first, (encoder->field_3c - first) * sizeof(float));
	if (encoder->field_3c < count || encoder->field_38 < count || encoder->input_count < (dword)count)
		return WMAV_FAIL;
	encoder->input_count -= count;
	encoder->field_3c -= count;
	encoder->field_38 -= count;
	size = encoder->field_12 * encoder->field_14 * encoder->field_10;
	for (i = 0; i < (dword)(encoder->sub_pcp_count - size); i++)
		encoder->sub_pcp[i] = encoder->sub_pcp[i + size];
	prvShiftInputTimeStamp(encoder);
	if (encoder->field_24 == 3)
		encoder->field_24 = 1;
	return WMAV_OK;
}

HRESULT __stdcall wmavencFlush(void *handle, byte *packet, dword packet_size, dword *written, int *samples, int64 *packet_time,
	short *output, int output_size, dword *output_written, void *reserved)
{
	s_wmav_encoder *encoder = handle;
	HRESULT result;
	int count, superframes, packet_samples, i, rest, size, index;
	dword done;
	int64 time;

	if (encoder == 0 || packet == 0 || written == 0 || output != 0 && output_written == 0)
		return WMAV_BAD_ARGUMENT;
	if (!encoder->ready)
		return WMAV_FAIL;
	encoder->real_fft = WMAVoiceRealForwFFT;
	encoder->complex_fft = wmsCcsFft;
	if (g_SupportSSE1())
		FLUSH_TO_ZERO();
	count = encoder->field_4620;
	encoder->field_2c = 1;
	if (output == 0)
		encoder->field_2c = 0;
	if (encoder->field_24 != 2)
	{
		encoder->field_4740 = encoder->input_count;
		if (encoder->input_count < encoder->input_size - encoder->history)
		{
			rest = encoder->input_size - encoder->history - encoder->input_count;
			for (i = 0; i < rest; i++)
			{
				encoder->field_4754[encoder->input_count + i] = 0;
				encoder->field_474c[encoder->input_count + i] = 0;
			}
			encoder->input_count += rest;
		}
		prvHighPassFilter(encoder);
		result = prvPitchClassParameters(encoder);
		if (result != 0)
			return result;
	}
	else if (encoder->input_count >= encoder->field_1c - encoder->history)
	{
		if (encoder->input_count < encoder->input_size - encoder->history)
		{
			rest = encoder->input_size - encoder->history - encoder->input_count;
			for (i = 0; i < rest; i++)
			{
				encoder->field_4754[encoder->input_count + i] = 0;
				encoder->field_474c[encoder->input_count + i] = 0;
			}
		}
		prvHighPassFilter(encoder);
		result = prvPitchClassParameters(encoder);
		if (result != 0)
			return result;
	}
	if (encoder->field_4614 == 0)
	{
		if (encoder->left_bits + encoder->buffer_bits != 0)
		{
			result = prvOutputPacketBits(encoder, packet, packet_size, written, &packet_samples, &time);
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
		superframes = function_34077e(encoder);
		prvGenerateMusicInputForTransitions(encoder);
		for (index = 0; index < superframes; index++)
		{
			result = prvEncodeSuperframe(encoder, index);
			if (result != 0)
				return result;
		}
		encoder->field_38 = encoder->superframes[superframes].field_4;
		encoder->field_3c = encoder->superframes[superframes].field_8;
		prvShiftPacketStructureInfo(encoder, superframes);
		if (encoder->field_4614 == encoder->field_4618)
			encoder->field_4614 = 0;
		result = prvOutputPacketBits(encoder, packet, packet_size, written, &packet_samples, &time);
		if (result != 0)
			return result;
		if (samples)
			*samples = packet_samples;
		if (packet_time)
			*packet_time = time;
	}
	rest = MIN(encoder->input_count, (dword)count);
	done = MIN((dword)encoder->field_3c, (dword)rest);
	if (output && done > 0)
	{
		size = done;
		if (size > encoder->field_4740)
			size = encoder->field_4740;
		if (output_size < encoder->field_c * size)
			return WMAV_FAIL;
		prvCopySamplesOut(encoder->output, output, size);
		*output_written = encoder->field_c * size;
	}
	encoder->field_38 -= (short)MIN(encoder->field_38, (int)done);
	encoder->field_3c -= (short)done;
	encoder->field_24 = 2;
	if (encoder->field_4614 != 0 || encoder->field_3c != 0)
	{
		for (i = 0; i < (int)(encoder->history - count + encoder->input_count); i++)
		{
			encoder->field_4748[i] = encoder->field_4748[count + i];
			encoder->field_4750[i] = encoder->field_4750[count + i];
		}
		for (i = 0; i < (int)(encoder->history + encoder->field_1c); i++)
			encoder->field_475c[i] = encoder->field_475c[count + i];
		size = MAX(encoder->order + encoder->field_5994, encoder->field_9248);
		for (i = done - size; i < encoder->field_3c; i++)
			encoder->output[(int)(i - done)] = encoder->output[i];
		encoder->input_count -= done;
		encoder->field_4740 -= done;
		size = encoder->field_12 * encoder->field_14 * encoder->field_10;
		for (i = 0; i < encoder->sub_pcp_count - size; i++)
			encoder->sub_pcp[i] = encoder->sub_pcp[i + size];
		prvShiftInputTimeStamp(encoder);
	}
	return WMAV_OK;
}
