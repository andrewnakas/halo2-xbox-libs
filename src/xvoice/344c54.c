// Speech codec "wmav": filtering the input where music and speech meet, pitch and class of the frames, modes of the encoder,
// and the first half of the decoder's frame: spectrum, header, windows, pitch, post filter and output.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memcpy(void *, const void *, unsigned int);
void *memset(void *, int, unsigned int);
double fabs(double);
#pragma intrinsic(memcpy, memset, fabs)

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

double absv(double value);
void dspLatticeFilterWithPoleZero(const short *in, float *out, float *state, const float *k, const float *v, int count, int order);
void dspClassSmooth(s_wmav_encoder *encoder, s_wmav_sub_pcp *sub);
void dspPitchSmooth(s_wmav_encoder *encoder, s_wmav_sub_pcp *sub);
void prvCheckConditionForUnvoiced(s_wmav_encoder *encoder, int superframe, int frame);
void prvStabilizeLSP_WMSP(float *lsp, dword samples_per_second, word count);
void prvLibInterpolLSPs(float *out, const float *from, const float *to, float weight, word order);
void dspLSPtoLPC_WMSP(const float *lsp, float *filter, int order);
void apf(const float *in, float *out, const float *filter, float *state, word gain, word count, word mode, word order, word lag, word min_lag,
	word max_lag, word field_716c, int field_7168, byte field_716e, void *real_fft, void *complex_fft, word *field_7180, int field_7164,
	float field_717c);
HRESULT prvDequantLSP16Indep(void *stream, int *position, float *lsp);
HRESULT prvDequantLSP16Resid(void *stream, int *position, float *lsp, const float *difference, float *residual, float *prediction, word mode);
HRESULT prvDequantLSP10Indep(void *stream, int *position, float *lsp);
HRESULT prvDequantLSP10Resid(void *stream, int *position, float *lsp, const float *difference, float *residual, float *prediction, word mode);
HRESULT prvVarBitModeDec(const void *table, int count, short *code, void *stream, int *position, int size);
HRESULT prvExtractVectorBits(void *stream, int *position, int size, short *value, int first, dword mask, int count);

extern const float data_4197b0[][5], data_41aa84[5], data_41aa98[][5], data_41b40c[5], data_41b420[][5], data_41b6b4[5], data_41b6c8[][5],
	data_41b95c[5];                     // high-pass filters that fade in and out
extern const s_wmav_speech_mode data_42aea8[];
extern const float data_42d5b8[4][16];
extern const word data_430058[];        // places of the first window
extern const byte data_436474[];
extern const s_wmav_decoder_mode data_4364b0[17];

static int data_4847c0;                 // the processor was asked
static int data_4847c4, data_4847c8, data_4847cc, data_4847d0;
static dword data_4847d4, data_4847d8, data_4847dc;

void prvGenerateMusicInputForTransitions(s_wmav_encoder *encoder)
{
	int music = encoder->field_9248;
	int samples = encoder->field_9244;
	const float *k, *v, *filter;
	const s_wmav_packet_info *info;
	const short *in;
	short *converted, *first_converted;
	float *out, *first_out;
	float state[7];
	int steps, step, rest;
	int both, direction, count;
	int i, j, n, index;

	switch (encoder->samples_per_second)
	{
	case 22050:
		steps = 240;
		k = data_41aa84;
		v = data_4197b0[0];
		break;
	case 16000:
		steps = 120;
		k = data_41b40c;
		v = data_41aa98[0];
		break;
	case 11025:
		k = data_41b6b4;
		v = data_41b420[0];
		steps = 32;
		break;
	case 8000:
		k = data_41b95c;
		v = data_41b6c8[0];
		steps = 32;
		break;
	default:
		k = data_41b95c;
		v = data_41b6c8[0];
		steps = 32;
		break;
	}
	step = samples / steps;
	rest = samples % steps;
	for (i = 0; i < encoder->field_4618; i++)
	{
		const s_wmav_packet_info *here = &encoder->superframes[i];

		both = 0;
		if (encoder->superframes[i].field_14 == 1)
		{
			first_converted = encoder->field_4754 + here->field_4;
			first_out = encoder->field_4760 + here->field_4;
			count = music;
			both = 1;
			index = i + 1;
			direction = 5;
			filter = v;
		}
		else
		{
			int after_music, next;

			if (here->field_10 < 0)
				continue;
			after_music = here[-1].field_14 == 1;
			next = here[1].type;
			if (after_music == 1 && next == 1)
			{
				converted = encoder->field_4754 + here->field_4;
				out = encoder->field_4760 + here->field_4;
				count = music * 2;
				goto convert;
			}
			if (after_music == 1)
				continue;
			if (next == 0)
				count = music * 2 - here[1].field_c;
			else
				count = music * 2 - here->field_c;
			index = i;
			filter = v + steps * 5;
			direction = -5;
		}
		info = &encoder->superframes[index];
		in = encoder->field_474c + (info->field_4 + info->field_10) - samples / 2;
		out = encoder->field_4760 + (info->field_4 + info->field_10);
		memset(state, 0, sizeof(state));
		dspLatticeFilterWithPoleZero(in, out, state, k, filter, samples / 2, 4);
		in += samples / 2;
		converted = encoder->field_4754 + (info->field_4 + info->field_10);
		filter += direction;
		for (n = 0; n < steps; n++)
		{
			dspLatticeFilterWithPoleZero(in, out, state, k, filter, step, 4);
			for (j = 0; j < step; j++)
				converted[j] = (short)out[j];
			filter += direction;
			in += step;
			out += step;
			converted += step;
		}
		if (both)
		{
			converted = first_converted;
			out = first_out;
		}
convert:
		for (j = 0; j < count; j++)
			converted[j] = (short)out[j];
	}
}

HRESULT prvPitchClass(s_wmav_encoder *encoder, int superframe)
{
	int last_class = encoder->field_5974;
	float last_pitch = encoder->field_595c;
	int total = encoder->field_12 * encoder->field_14 * encoder->field_10;
	int frame, first, i;
	float larger;

	if (encoder->field_24 == 3)
	{
		for (frame = 0; frame < encoder->field_10; frame++)
		{
			first = (superframe * encoder->field_10 + frame) * encoder->field_14;
			for (i = 0; i < encoder->field_14; i++)
			{
				dspClassSmooth(encoder, &encoder->sub_pcp[first + i]);
				dspPitchSmooth(encoder, &encoder->sub_pcp[first + i]);
			}
		}
	}
	for (frame = 0; frame < encoder->field_10; frame++)
	{
		first = (superframe * encoder->field_10 + frame) * encoder->field_14;
		for (i = 0; i < encoder->field_14; i++)
		{
			dspClassSmooth(encoder, &encoder->sub_pcp[first + total + i]);
			dspPitchSmooth(encoder, &encoder->sub_pcp[first + total + i]);
		}
		encoder->field_5970[frame] = 0;
		for (i = 0; i < encoder->field_14; i++)
		{
			if (encoder->sub_pcp[first + i].type == 3)
			{
				encoder->field_5970[frame] = 3;
				break;
			}
			else if (encoder->sub_pcp[first + i].type == 2)
				encoder->field_5970[frame] = 2;
			else if (encoder->sub_pcp[first + i].type == 1)
			{
				if (encoder->field_5970[frame] != 2)
					encoder->field_5970[frame] = 1;
			}
		}
		if (encoder->field_14 == 1)
		{
			encoder->field_5960[frame] = encoder->sub_pcp[first].pitch;
			encoder->field_5968[frame] = encoder->sub_pcp[first].correlation;
		}
		else if (encoder->field_14 == 2)
		{
			encoder->field_5960[frame] = encoder->sub_pcp[first + 1].pitch;
			encoder->field_5968[frame] = encoder->sub_pcp[first + 1].correlation;
			if (encoder->sub_pcp[first + 1].correlation + 0.4f < encoder->sub_pcp[first].correlation)
			{
				if (fabs(encoder->sub_pcp[first].pitch - encoder->sub_pcp[first + 1].pitch) > 15.0)
				{
					encoder->field_5960[frame] = encoder->sub_pcp[first].pitch;
					encoder->field_5968[frame] = encoder->sub_pcp[first].correlation;
				}
				else
				{
					encoder->field_5960[frame] = (encoder->sub_pcp[first + 1].pitch + encoder->sub_pcp[first].pitch) * 0.5f;
					encoder->field_5968[frame] = (float)(encoder->sub_pcp[first].correlation * 0.5f) + (float)(encoder->sub_pcp[first].correlation * 0.5f);
				}
			}
		}
		else
			return (HRESULT)0x80010004;
		prvCheckConditionForUnvoiced(encoder, superframe, frame);
		if (encoder->field_5974 == 2 && encoder->field_5970[frame] == 2)
		{
			larger = MAX(encoder->field_595c, encoder->field_5960[frame]);
			if (fabs(encoder->field_595c - encoder->field_5960[frame]) / larger > 0.2)
				encoder->field_5970[frame] = 3;
		}
		if ((encoder->field_5974 == 2 || encoder->field_5974 == 3) && encoder->field_5970[frame] == 2)
		{
			larger = MAX(encoder->field_595c, encoder->field_5960[frame]);
			if (fabs(encoder->field_595c - encoder->field_5960[frame]) / larger > 0.1)
				encoder->field_5970[frame] = 3;
		}
		encoder->field_5974 = encoder->field_5970[frame];
		encoder->field_595c = encoder->field_5960[frame];
		for (i = 0; i < encoder->field_14; i++)
			encoder->sub_pcp[first + i].type = encoder->field_5970[frame];
	}
	encoder->field_5974 = last_class;
	encoder->field_595c = last_pitch;
	return WMAV_OK;
}

void prvLoadModeDependentParams(s_wmav_search *search, short mode)
{
	word i;

	search->field_1474 = data_42aea8[mode].field_0;
	search->field_1988 = data_42aea8[mode].field_1a;
	search->field_1468 = data_42aea8[mode].field_2;
	search->field_1450 = data_42aea8[mode].field_4;
	search->field_1454 = data_42aea8[mode].field_c;
	search->field_146c = data_42aea8[mode].field_10;
	search->field_1470 = data_42aea8[mode].field_14;
	search->field_2d38 = data_42aea8[mode].field_18;
	search->field_1452 = data_42aea8[mode].field_6;
	search->field_3fa4 = search->mode_bits[mode].field_6;
	search->field_3fa6 = search->mode_bits[mode].field_4;
	for (i = 0; i < search->field_1474; i++)
	{
		search->field_1458s[i] = data_42aea8[mode].field_8;
		search->field_2d28[i] = data_42aea8[mode].field_a;
		search->field_1978[i] = search->field_8 / search->field_1474;
	}
}

void prvExEBlockIntPitch(s_wmav_search *search)
{
	word position = 0;
	word parts = search->field_1474;
	float last = search->field_1c;
	float difference = (float)absv(search->pitch - last);
	float share;
	word i;

	if (search->field_18 == 1 || search->field_18 == 0 || difference / ((last + search->pitch) * 0.5f) > 0.1f)
		last = search->pitch;
	for (i = 0; i < parts; i++)
	{
		word count = search->field_1978[i];

		position += count;
		share = (float)(position - count / 2) / search->field_8;
		search->field_143cs[i] = (word)((float)(1.0 - share) * search->pitch + share * last + 0.5f);
	}
}

void prvUpdatePitchClass(s_wmav_search *to, const s_wmav_search *from)
{
	to->field_18 = from->type;
	if (from->field_1468 == 0)
		to->field_1c = 0.0f;
	else if (from->field_1468 == 2)
		to->field_1c = from->pitches[from->field_1474];
	else
		to->field_1c = from->pitch;
}

void prvCopySamplesOut(const float *from, short *to, int count)
{
	float value;

	while (count--)
	{
		value = *from;
		if (value < -32768.0f)
			value = -32768.0f;
		else if (value > 32767.0f)
			value = 32767.0f;
		from++;
		*to++ = (short)value;
	}
}

void function_34551b(void)
{
	if (data_4847c0 == 0)
	{
		__asm
		{
			push eax
			push ebx
			push ecx
			push edx
			pushfd
			pop eax
			mov ecx, eax
			xor eax, 0x200000
			push eax
			popfd
			pushfd
			pop eax
			xor eax, ecx
			je too_old
			mov eax, 0
			cpuid
			mov data_4847c4, eax
			mov data_4847c8, ebx
			mov data_4847cc, edx
			mov data_4847d0, ecx
			cmp eax, 1
			jl done
			mov eax, 1
			cpuid
			mov data_4847d4, eax
			mov data_4847d8, edx
			mov data_4847dc, ebx
			jmp done
		too_old:
			jmp done
		done:
			pop edx
			pop ecx
			pop ebx
			pop eax
		}
		data_4847c0 = 1;
	}
}

int g_SupportSSE1(void)
{
	function_34551b();
	return data_4847d8 >> 25 & 1;
}

short prvGetSpeechFrameExcitationBits(s_wmav_decoder *decoder, word mode)
{
	const s_wmav_decoder_mode *entry;
	short i;
	word bits;

	for (i = 0; i < 17; i++)
	{
		if (data_4364b0[i].field_0 == mode)
			break;
	}
	if (i >= 17)
		return -1;
	entry = &data_4364b0[i];
	bits = (word)(entry->field_8 + entry->field_6) * entry->field_2;
	if (entry->field_4 == 1)
		bits += decoder->field_1b0;
	else if (entry->field_4 == 2)
		bits += (entry->field_2 - 1) * decoder->field_1b4 + decoder->field_1b2;
	return bits;
}

HRESULT prvExtractSpeechLSPBits(s_wmav_decoder *decoder)
{
	float difference[16];
	float residual[2 * 16];
	float prediction[2 * 16];
	void *stream = decoder->field_8c;
	float *first, *second, *last;
	int bits;
	short row, i;

	if (decoder->field_b4)
	{
		bits = decoder->field_19c;
		first = decoder->field_114[0];
		second = decoder->field_114[1];
		last = decoder->field_114[2];
	}
	else
	{
		bits = decoder->field_19e;
		last = decoder->field_114[decoder->field_d8];
	}
	if ((dword)decoder->field_94 < (dword)(decoder->field_98 + bits))
		return WMAV_NEED_DATA;
	switch (decoder->order)
	{
	case 10:
		if (decoder->field_1a2 != 0)
			row = 1;
		else
			row = 0;
		break;
	case 16:
		if (decoder->field_1a2 != 0)
			row = 3;
		else
			row = 2;
		break;
	default:
		return WMAV_FAIL;
	}
	if (decoder->field_c0 == 0)
	{
		for (i = 0; i < decoder->order; i++)
			difference[i] = 0.0f;
	}
	else
	{
		for (i = 0; i < decoder->order; i++)
			difference[i] = decoder->field_118[i] - data_42d5b8[row][i];
	}
	switch (decoder->order)
	{
	case 10:
		if (decoder->field_b4)
		{
			if (prvDequantLSP10Indep(stream, &decoder->field_98, last))
				return WMAV_FAIL;
			if (prvDequantLSP10Resid(stream, &decoder->field_98, last, difference, residual, prediction, decoder->field_1a0))
				return WMAV_FAIL;
		}
		else if (prvDequantLSP10Indep(stream, &decoder->field_98, last))
			return WMAV_FAIL;
		break;
	case 16:
		if (decoder->field_b4)
		{
			if (prvDequantLSP16Indep(stream, &decoder->field_98, last))
				return WMAV_FAIL;
			if (prvDequantLSP16Resid(stream, &decoder->field_98, last, difference, residual, prediction, decoder->field_1a0))
				return WMAV_FAIL;
		}
		else if (prvDequantLSP16Indep(stream, &decoder->field_98, last))
			return WMAV_FAIL;
		break;
	default:
		return WMAV_FAIL;
	}
	if (decoder->field_b4)
	{
		for (i = 0; i < decoder->order; i++)
		{
			first[i] = data_42d5b8[row][i] - prediction[2 * i] + residual[i];
			second[i] = residual[decoder->order + i] + data_42d5b8[row][i] - prediction[2 * i + 1];
			last[i] += data_42d5b8[row][i];
		}
		prvStabilizeLSP_WMSP(first, decoder->samples_per_second, decoder->order);
		prvStabilizeLSP_WMSP(second, decoder->samples_per_second, decoder->order);
		prvStabilizeLSP_WMSP(last, decoder->samples_per_second, decoder->order);
	}
	else
	{
		for (i = 0; i < decoder->order; i++)
			last[i] += data_42d5b8[row][i];
		prvStabilizeLSP_WMSP(last, decoder->samples_per_second, decoder->order);
	}
	for (i = 0; i < decoder->order; i++)
		decoder->field_118[i] = last[i];
	return WMAV_OK;
}

HRESULT prvExcDecSpeechFrameHeader(s_wmav_decoder *decoder)
{
	short code = 0;
	const s_wmav_decoder_mode *entry;
	word mode;
	short i;

	if (prvVarBitModeDec(data_436474, 8, &code, decoder->field_8c, &decoder->field_98, decoder->field_94))
		return WMAV_FAIL;
	mode = decoder->mode_tree[code];
	for (i = 0; i < 17; i++)
	{
		if (data_4364b0[i].field_0 == mode)
			break;
	}
	if (i >= 17)
		return WMAV_FAIL;
	entry = &data_4364b0[i];
	decoder->field_d4 = entry->field_a;
	decoder->field_1e4 = entry->field_4;
	decoder->field_d0 = entry->field_2;
	decoder->field_1e6 = entry->field_c;
	decoder->field_1e8 = entry->field_e;
	decoder->field_d2 = decoder->field_a / decoder->field_d0;
	return WMAV_OK;
}

HRESULT prvExtractWindowPositions(s_wmav_decoder *decoder)
{
	short half = decoder->field_a >> 1;
	short code, more, index;
	word flag;
	short starts[11], centers[11];
	short position, center, count, i;
	short width;
	word step;
	int shorter;
	short part;
	int first_found, first_moves, second_found, second_moves;
	HRESULT result;
	short *numbers;

	result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, &code, 0, 0x3f, 1);
	if (result)
		return result;
	index = code;
	if (index < 54)
		flag = 0;
	else
		flag = 1;
	if (flag)
	{
		result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, &more, 0, 3, 1);
		if (result)
			return result;
		index = code * 4 + more - 162;
	}
	decoder->field_1ec = flag;
	decoder->field_1ea = data_430058[index];
	shorter = MIN(decoder->field_1c6[0], decoder->field_1c6[1]);
	if (shorter <= 32)
		decoder->field_1ee = 16;
	else
		decoder->field_1ee = 24;
	for (count = 0; count < 11; count++)
		starts[count] = -255;
	for (count = 0; count < 11; count++)
		centers[count] = -255;
	count = 0;
	width = decoder->field_1ee;
	position = decoder->field_1ea;
	for (; position < decoder->field_a + width / 2; count++)
	{
		if (count >= 11)
			return WMAV_FAIL;
		starts[count] = position - width / 2;
		centers[count] = position;
		part = MIN(MAX(position / half, 0), 1);
		position += decoder->field_1c6[part];
	}
	numbers = (short *)&decoder->field_1f0;
	numbers[1] = 0;
	numbers[0] = 0;
	decoder->field_1f4 = decoder->field_1f6 = -255;
	first_moves = second_moves = first_found = second_found = 0;
	for (i = 0; i < 11; i++)
	{
		center = centers[i];
		if (center >= 0 && center < half)
		{
			decoder->field_1f0++;
			if (first_found == 0)
			{
				decoder->field_1f4 = starts[i];
				first_found = 1;
				if (i != 0)
					first_moves = 1;
			}
		}
		else if (center >= half && center < decoder->field_a)
		{
			decoder->field_1f2++;
			if (second_found == 0)
			{
				decoder->field_1f6 = starts[i] - half;
				second_found = 1;
				if (i != 0)
					second_moves = 1;
			}
		}
	}
	center = numbers[2];
	if (center != -255 && first_moves == 1)
	{
		if (center - decoder->field_1c6[0] + width - 1 >= 0)
			do
			{
				numbers[2] -= decoder->field_1c6[0];
				center = numbers[2];
			}
			while (decoder->field_1f4 - decoder->field_1c6[0] + width - 1 >= 0);
	}
	if (decoder->field_1f6 != -255 && second_moves == 1)
	{
		while (decoder->field_1f6 - (step = decoder->field_1c6[1]) + width - 1 >= 0)
			decoder->field_1f6 -= step;
	}
	decoder->field_1f8 = decoder->field_1f0 == 0;
	return WMAV_OK;
}

void prvExDBlockIntPitch(s_wmav_decoder *decoder, float *pitches)
{
	float last = (short)decoder->field_1ae;
	float pitch = decoder->field_1ac;
	float difference = (float)absv(pitch - last);
	float share, step;
	word position;
	int i;

	if (decoder->field_d6 == 1 || decoder->field_d6 == 0 || difference / ((pitch + last) * 0.5f) > 0.1f)
		last = pitch;
	decoder->field_1c6[0] = (word)(pitch * 0.25f + last * 0.75f + 0.5f);
	decoder->field_1c6[1] = (word)(pitch * 0.75f + last * 0.25f + 0.5f);
	position = 0;
	for (i = 0; i < decoder->field_d0; i++)
	{
		position += decoder->field_d2;
		share = (float)(position - decoder->field_d2 / 2) / decoder->field_a;
		decoder->field_1b6[i] = (word)((float)(1.0 - share) * pitch + share * last + 0.5f);
	}
	step = (pitch - last) / decoder->field_a;
	for (i = 0; i < decoder->field_a; i++)
		pitches[i] = i * step + last;
}

HRESULT prvGetSpeechPCM(s_wmav_decoder *decoder, byte *buffer, dword size, int *used)
{
	int left, count, position;
	short *to;
	int i;

	if (decoder == 0 || buffer == 0 || used == 0)
		return WMAV_FAIL;
	left = decoder->field_26c - decoder->field_270;
	count = MIN(left, (int)(size / decoder->field_8));
	to = (short *)(buffer + *used);
	position = decoder->field_270;
	for (i = 0; i < (short)count; i++)
	{
		if (decoder->field_260[position + i] > 32767.0f)
			to[i] = 32767;
		else if (decoder->field_260[position + i] < -32768.0f)
			to[i] = -32768;
		else
			to[i] = (short)decoder->field_260[position + i];
	}
	*used += decoder->field_8 * count;
	decoder->field_270 += count;
	if (decoder->field_26c == decoder->field_270)
	{
		decoder->field_270 = 0;
		decoder->field_26c = 0;
	}
	return WMAV_OK;
}

__inline void update_seed(word *seed)
{
	*seed = (*seed + 1) % 0xffff;
}

void prvExcShiftMemory(s_wmav_decoder *decoder)
{
	switch (decoder->field_1e4)
	{
	case 0:
		decoder->field_1ae = 0;
		break;
	case 2:
		decoder->field_1ae = decoder->field_1b6[decoder->field_d0 - 1];
		break;
	default:
		decoder->field_1ae = decoder->field_1ac;
		break;
	}
	decoder->field_d6 = decoder->field_d4;
	memcpy(decoder->field_158, decoder->field_198, decoder->order * sizeof(float));
	decoder->field_29c = decoder->field_29a;
	update_seed(&decoder->field_1fa);
}

void prvSpeechFramePostFilter(s_wmav_decoder *decoder, const float *in, short frame)
{
	float lsp[16];
	float filter[16];
	float *out = decoder->field_260 + decoder->field_a * frame;
	short i;

	for (i = 0; i < (short)decoder->field_290; i++)
	{
		prvLibInterpolLSPs(lsp, decoder->field_158, decoder->field_198, (i + 1) * decoder->field_294, decoder->order);
		if (decoder->order > 16 || decoder->order <= 1)
			return;
		dspLSPtoLPC_WMSP(lsp, filter, decoder->order);
		apf(in, out, filter, (float *)decoder->field_2a0, decoder->field_1b6[0], decoder->field_292, decoder->field_29a, decoder->order,
			(word)decoder->field_1e0, (word)decoder->min_lag, (word)decoder->max_lag, decoder->field_288, decoder->field_ec4, decoder->field_ec0,
			decoder->real_fft, decoder->complex_fft, &decoder->field_298, decoder->field_284, decoder->field_ebc);
		in += (short)decoder->field_292;
		out += (short)decoder->field_292;
	}
}
