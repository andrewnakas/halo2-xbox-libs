// Speech codec "wmav": decoding a speech superframe: joining speech and music, preparing the filters at the start of speech,
// one frame (pitch, code books, gains, synthesis), and measuring a superframe without decoding it.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memcpy(void *, const void *, unsigned int);
void *memset(void *, int, unsigned int);
double fabs(double);
#pragma intrinsic(memcpy, memset, fabs)

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

double square_root(double value);
double power(double base, double exponent);
float x_corr_float(const float *a, const float *b, word count);
void float_add(const float *a, const float *b, float *out, word count);
void float_preset(float *to, float value, word count);
void float_mul(const float *a, float factor, float *out, word count);
void float_clear_WMSP(float *values, word count);
void float_copy_WMSP(const float *from, float *to, word count);
void prvLibLPWeight(float *out, const float *in, float weight, word order);
void prvLibIirFilter(float *out, const float *in, const float *filter, float *history, short count, short order, short load, short save);
int prvLibFirFilter(float *out, const float *in, const float *filter, float *history, word count, word order);
void prvLibInterpolLSPs(float *out, const float *from, const float *to, float weight, word order);
void dspLSPtoLPC_WMSP(const float *lsp, float *filter, int order);
void compute_acb(float *excitation, short count, const float *lags);
HRESULT apf(const float *in, float *out, const float *filter, float *state, word gain, word count, word mode, word order, word lag, word min_lag,
	word max_lag, word field_716c, int field_7168, byte field_716e, void *real_fft, void *complex_fft, word *field_7180, int field_7164,
	float field_717c);

HRESULT prvVarBitModeDec(const word *tree, short depth, short *out, const byte *data, int *position, int size);
HRESULT prvExtractVectorBits(const byte *data, int *position, int size, short *out, word low, word high, short count);
short prvGetSpeechFrameExcitationBits(s_wmav_decoder *decoder, int mode);
HRESULT prvExtractSpeechLSPBits(s_wmav_decoder *decoder);
HRESULT prvExcDecSpeechFrameHeader(s_wmav_decoder *decoder);
HRESULT prvExtractWindowPositions(s_wmav_decoder *decoder);
void prvExDBlockIntPitch(s_wmav_decoder *decoder, float *pitches);
void prvExcShiftMemory(s_wmav_decoder *decoder);
void prvSpeechFramePostFilter(s_wmav_decoder *decoder, const float *in, short frame);
void prvDecodeAcbIndex(short index, const short *ranges, float *pitch);
void prvAcbDecoder(float *excitation, word count, float *out, float pitch);
void prvPulseFCBDec(word bits, word count, float *out, const short *codes);
void prvAWFCBDec(word part, int windows, word width, float *out, const short *codes, short count, word first, word samples, word pitch, short *,
	word empty);
short prvGenerateRandomNum(word seed, word part, word count);

extern const float data_42f0b8[];       // noise
extern const float data_430118[], data_430620[];    // gains of the noise
extern const float data_430218[], data_430418[];    // gains of the pulses and of the old excitation
extern const float data_430618;
extern const float data_430a20[6];      // prediction of the gain
extern const short data_430d20[16];     // bits of the padding
extern const word data_436474[];

HRESULT prvSetupOLAMusicOutput(s_wmav_decoder *decoder, word end, word start)
{
	decoder->field_f58 = end - start;
	decoder->field_f58 = MIN(decoder->field_f58, decoder->field_c * decoder->field_a);
	decoder->field_f54 = decoder->samples + start;
	return WMAV_OK;
}

void prvOLASpeechAndMusicOutputs(s_wmav_decoder *decoder)
{
	const short *music = decoder->field_f54;
	float *out = decoder->field_260;
	short count = decoder->field_f58;
	short i;
	int value;
	float rest;
	float weight, step;

	step = weight = 1.0f / (count + 1);
	for (i = 0; i < count; i++)
	{
		value = music[i];
		rest = (float)(1.0 - weight);
		out[i] = value * rest + weight * out[i];
		weight = (float)(weight + step);
	}
}

void prvGhostSpeechDecoder(s_wmav_decoder *decoder)
{
	float history[16];
	float filter[16];
	const float *in;
	float *out;
	int order, i;

	if (decoder->order > 1 && decoder->order <= 16)
	{
		in = decoder->field_260 - decoder->field_1e0;
		out = decoder->field_1dc;
		order = decoder->order;
		for (i = 0; i < order; i++)
			history[i] = in[-1 - i];
		memcpy(decoder->field_158, decoder->field_114[0], order * sizeof(float));
		dspLSPtoLPC_WMSP(decoder->field_114[0], filter, decoder->order);
		prvLibFirFilter(out, in, filter, history, (word)decoder->field_1e0, decoder->order);
		for (i = 0; i < decoder->order; i++)
			decoder->field_21c[i] = decoder->field_260[-1 - i];
	}
}

void prvGhostPostFilterDecoder(s_wmav_decoder *decoder)
{
	float *state = (float *)&decoder->field_2a0[0x261];
	const float *end = decoder->field_260;
	const float *in;
	float filtered[80];
	float filter[16];
	word history, gain, mode;
	int i;

	if (decoder->order > 1 && decoder->order <= 16)
	{
		history = 0;
		while (history + 80 < decoder->field_1e0)
			history += 80;
		switch (decoder->field_1e6)
		{
		case 0:
			mode = 0;
			break;
		case 1:
			mode = 1;
			break;
		default:
			mode = 2;
			break;
		}
		gain = decoder->field_1b6[0];
		dspLSPtoLPC_WMSP(decoder->field_114[0], filter, decoder->order);
		in = end - history;
		float_clear_WMSP((float *)decoder->field_2a0, 0x307);
		for (i = 0; i < history; i += 80)
			apf(in + i, filtered, filter, (float *)decoder->field_2a0, gain, 80, mode, decoder->order, (word)decoder->field_1e0,
				(word)decoder->min_lag, (word)decoder->max_lag, decoder->field_288, decoder->field_ec4, decoder->field_ec0, decoder->real_fft,
				decoder->complex_fft, &decoder->field_298, decoder->field_284, decoder->field_ebc);
		memset(state, 0, 6 * sizeof(float));
	}
}

HRESULT prvOverlapAPF(s_wmav_decoder *decoder, const short *in, short *out, word count)
{
	float weighted[16];
	float filter[16];
	float residual_buffer[16 + 64];
	float input_buffer[16 + 64];
	float *residual = residual_buffer + 16;
	float *input = input_buffer + 16;
	float *memory = decoder->field_ed4;
	float *old_memory = memory + 16;
	float weight, share, last;
	word mode;
	int done, i;
	dword size;
	HRESULT result;

	size = count;
	if ((dword)decoder->field_ec8 * 64 + size < 448 && (size & 63) != 0)
		return WMAV_FAIL;
	if (decoder->order > 16 || decoder->order <= 1)
		return WMAV_FAIL;
	dspLSPtoLPC_WMSP(decoder->field_158, filter, decoder->order);
	prvLibLPWeight(weighted, filter, 0.8f, decoder->order);
	mode = decoder->field_29c;
	if (mode != 0)
		mode = 3;
	done = 0;
	if (decoder->field_ec8 == 0)
	{
		memcpy(memory, decoder->field_21c, decoder->order * sizeof(float));
		memcpy(old_memory, decoder->field_21c, decoder->order * sizeof(float));
		weight = 0.002227172f;
	}
	else
		weight = decoder->field_ecc;
	for (; (dword)decoder->field_ec8 < 7 && done < count; done += 64)
	{
		for (i = 0; i < 64; i++)
			input[i] = in[done + i];
		if ((dword)decoder->field_ec8 < 4)
		{
			prvLibFirFilter(residual, input, weighted, decoder->field_ed4, 64, decoder->order);
			if (decoder->field_ec8 == 0)
			{
				share = 0.31076923f;
				last = decoder->field_1dc[decoder->field_1e0 - 1];
				for (i = 0; i < 64; i++)
				{
					last = (float)(1.0 - share) * last + share * residual[i];
					residual[i] = last;
					share = (float)(share + 0.01076923f);
				}
			}
			prvLibIirFilter(residual, residual, weighted, old_memory, 64, decoder->order, 1, 1);
			memcpy(input, residual, 64 * sizeof(float));
		}
		result = apf(input, residual, filter, (float *)decoder->field_2a0, decoder->field_1ae, 64, mode, decoder->order, (word)(decoder->max_lag + 8),
			(word)decoder->min_lag, (word)decoder->max_lag, decoder->field_288, decoder->field_ec4, decoder->field_ec0, decoder->real_fft,
			decoder->complex_fft, &decoder->field_298, decoder->field_284, decoder->field_ebc);
		if (result)
			return result;
		for (i = 0; i < 64; i++)
		{
			out[done + i] = (short)((float)(1.0 - weight) * residual[i] + weight * input[i] + 0.5f);
			weight += 0.002227172f;
		}
		decoder->field_ec8++;
	}
	decoder->field_ecc = weight;
	if (decoder->field_ec8 == 7)
		decoder->field_ed0 = 0;
	return WMAV_OK;
}

HRESULT prvUpdateSpeechHistoryBuffer(s_wmav_decoder *decoder, const short *samples, word count)
{
	word history = (word)(decoder->field_1e0 + decoder->order);
	float *out = decoder->field_260 - history;
	word i = 0, j;

	if (count > history)
	{
		count -= history;
		for (; i < history; i++)
			out[i] = samples[(word)(count + i)];
	}
	else
	{
		for (; i < history - count; i++)
			out[i] = out[(word)(i + count)];
		for (j = 0; i < history; i++, j++)
			out[i] = samples[j];
	}
	return WMAV_OK;
}

HRESULT prvFakeExcDecSpFrame(s_wmav_decoder *decoder, const byte *data, int *position, int size, dword samples_per_second)
{
	short code;
	short bits;

	if (prvVarBitModeDec(data_436474, 8, &code, data, position, size) == WMAV_NEED_DATA)
		return WMAV_NEED_DATA;
	bits = prvGetSpeechFrameExcitationBits(decoder, decoder->mode_tree[code]);
	if (bits < 0)
		return WMAV_FAIL;
	if (size >= *position + bits)
	{
		*position += bits;
		return WMAV_OK;
	}
	return WMAV_NEED_DATA;
}

HRESULT prvExcDecSpeechFrame(s_wmav_decoder *decoder)
{
	float history[0x1a0 + 0xa0];
	float speech_buffer[16 + 0xa0];
	float pitches[0xa0];
	float old[0xa0];
	float fresh[0xa0];
	float lsp[16];
	float filter[16];
	short unused;
	float energy;
	int last;
	word i;
	short k;
	short gain_index;
	float *out;
	word part;
	short frame;
	word count;
	short kept;
	float scale;
	float *speech = speech_buffer + 16;
	word position;
	float *excitation;
	short codes[9];
	float pitch;
	short index;
	float old_gain;
	float gain;
	HRESULT result;

	pitch = 0.0f;
	old_gain = 0.0f;
	gain = 0.0f;
	last = 0;
	frame = decoder->field_d8;
	out = decoder->field_260 + decoder->field_a * frame;
	if (decoder->field_b4 == 0)
	{
		if (prvExtractSpeechLSPBits(decoder))
			return WMAV_FAIL;
	}
	decoder->field_198 = decoder->field_114[frame];
	result = prvExcDecSpeechFrameHeader(decoder);
	if (result)
		return result;
	kept = 8 / decoder->field_d0;
	if (decoder->field_1e4 == 1)
	{
		result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, &decoder->field_1ac, (word)decoder->min_lag,
			(word)(decoder->max_lag - 1), 1);
		if (result)
			return result;
		prvExDBlockIntPitch(decoder, pitches);
	}
	if (decoder->field_1e4 == 0)
	{
		for (i = 0; i < decoder->field_d0; i++)
			decoder->field_1b6[i] = 0;
	}
	if (decoder->field_1e6 == 0)
	{
		result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, &index, 0, 0xff, 1);
		if (result)
			return result;
		gain = data_430620[index];
	}
	if (decoder->field_1e6 == 2)
	{
		result = prvExtractWindowPositions(decoder);
		if (result)
			return result;
	}
	switch (decoder->field_1e6)
	{
	case 0:
		decoder->field_29a = 0;
		break;
	case 1:
		decoder->field_29a = 1;
		break;
	default:
		decoder->field_29a = 2;
		break;
	}
	if (decoder->field_1e0 <= 0x1a0)
		float_copy_WMSP(decoder->field_1dc, history, (word)decoder->field_1e0);
	excitation = history + decoder->field_1e0;
	position = 0;
	count = decoder->field_d2;
	for (part = 0; part < decoder->field_d0; part++)
	{
		if (decoder->field_1e4 == 2)
		{
			short delta;

			if (part == 0)
			{
				result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, &delta, 0, (word)(decoder->field_1d2 - 1), 1);
				if (result)
					return result;
			}
			else
			{
				result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, &delta, (word)decoder->field_1d6,
					(word)decoder->field_1d8, 1);
				if (result)
					return result;
				delta += last;
			}
			last = MIN(MAX(delta, -decoder->field_1d6), decoder->field_1d2 - decoder->field_1d8 - 1);
			prvDecodeAcbIndex(delta, &decoder->field_1ca, &pitch);
			decoder->field_1b6[part] = (word)pitch;
		}
		switch (decoder->field_1e6)
		{
		case 0:
			codes[0] = prvGenerateRandomNum(decoder->field_1fa, part, count);
			float_mul(&data_42f0b8[codes[0]], gain, fresh, count);
			break;
		case 1:
			result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, &codes[0], 0, 0xff, 1);
			if (result)
				return result;
			result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, &index, 0, 0x3f, 1);
			if (result)
				return result;
			gain = data_430118[index];
			float_mul(&data_42f0b8[codes[0]], gain, fresh, count);
			break;
		case 2:
			if (decoder->field_1ec == 1 && part == 0)
				result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, &codes[0], 0, 0x3ff, 1);
			else
				result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, &codes[0], 0, 0xfff, 1);
			if (result)
				return result;
			if (decoder->field_1f8 == 0 && part == 0)
				result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, &codes[1], 0, 0x3f, 1);
			else if (decoder->field_1f8 == 0 && part == 1)
				result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, &codes[1], 0, 0xf, 1);
			else
				result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, &codes[1], 0, 0x1f, 1);
			if (result)
				return result;
			prvAWFCBDec(part, (short)(&decoder->field_1f0)[part], decoder->field_1ee, fresh, codes, 1, (&decoder->field_1f4)[part], count,
				decoder->field_1c6[part], &unused, decoder->field_1f8);
			break;
		case 4:
			switch (decoder->field_1e8)
			{
			case 5:
				result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, codes, 0, 0x1f, 5);
				if (result)
					return result;
				break;
			case 7:
				result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, codes, 0, 0x1ff, 2);
				if (result)
					return result;
				result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, &codes[2], 0, 0x1f, 3);
				if (result)
					return result;
				break;
			case 10:
				result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, codes, 0, 0x1ff, 5);
				if (result)
					return result;
				break;
			}
			prvPulseFCBDec(decoder->field_1e8, count, fresh, codes);
			break;
		case 5:
			switch (decoder->field_1e8)
			{
			case 5:
				result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, codes, 0, 0xf, 5);
				if (result)
					return result;
				break;
			case 7:
				result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, codes, 0, 0x7f, 2);
				if (result)
					return result;
				result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, &codes[2], 0, 0xf, 3);
				if (result)
					return result;
				break;
			case 10:
				result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, codes, 0, 0x7f, 5);
				if (result)
					return result;
				break;
			}
			prvPulseFCBDec(decoder->field_1e8, count, fresh, codes);
			break;
		case 6:
			switch (decoder->field_1e8)
			{
			case 5:
				result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, codes, 0, 7, 5);
				if (result)
					return result;
				break;
			case 7:
				result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, codes, 0, 0x1f, 2);
				if (result)
					return result;
				result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, &codes[2], 0, 7, 3);
				if (result)
					return result;
				break;
			case 10:
				result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, codes, 0, 0x1f, 5);
				if (result)
					return result;
				break;
			}
			prvPulseFCBDec(decoder->field_1e8, count, fresh, codes);
			break;
		default:
			return WMAV_FAIL;
		}
		scale = 1.0f;
		switch (decoder->field_1e6)
		{
		case 2:
		case 4:
		case 5:
		case 6:
			energy = x_corr_float(fresh, fresh, count);
			energy = energy < count ? 1.0f : energy / count;
			gain = (float)(data_430618 / square_root(energy));
			for (k = 0; k < 6; k++)
				gain = (float)(gain * power(decoder->field_1fc[k], data_430a20[k]));
			result = prvExtractVectorBits(decoder->field_8c, &decoder->field_98, decoder->field_94, &gain_index, 0, 0x7f, 1);
			if (result)
				return result;
			old_gain = data_430418[gain_index];
			scale = data_430218[gain_index];
			gain *= scale;
			scale = MIN(MAX(scale, 0.05f), 5.0f);
			float_mul(fresh, gain, fresh, count);
			break;
		}
		k = 7;
		while (k >= kept)
		{
			decoder->field_1fc[k] = decoder->field_1fc[k - kept];
			k--;
		}
		float_preset(decoder->field_1fc, scale, kept);
		switch (decoder->field_1e4)
		{
		case 0:
			float_clear_WMSP(old, count);
			break;
		case 1:
			compute_acb(excitation + position, count, pitches + position);
			float_mul(excitation + position, old_gain, old, count);
			break;
		case 2:
			prvAcbDecoder(excitation + position, count, old, pitch);
			float_mul(old, old_gain, old, count);
			break;
		}
		if (decoder->field_1e4 == 0)
			float_copy_WMSP(fresh, excitation + position, count);
		else
			float_add(fresh, old, excitation + position, count);
		if (decoder->field_c0 == 0)
			prvGhostPostFilterDecoder(decoder);
		decoder->field_c0 = 1;
		prvLibInterpolLSPs(lsp, decoder->field_158, decoder->field_198, (float)(2 * part + 1) / (2 * decoder->field_d0), decoder->order);
		if (decoder->order <= 16)
			dspLSPtoLPC_WMSP(lsp, filter, decoder->order);
		prvLibIirFilter(speech + position, excitation + position, filter, decoder->field_21c, count, decoder->order, 1, 1);
		if (decoder->field_28c)
		{
			result = apf(speech + position, out + position, filter, (float *)decoder->field_2a0, decoder->field_1b6[part], count, decoder->field_29a,
				decoder->order, (word)decoder->field_1e0, (word)decoder->min_lag, (word)decoder->max_lag, decoder->field_288, decoder->field_ec4,
				decoder->field_ec0, decoder->real_fft, decoder->complex_fft, &decoder->field_298, decoder->field_284, decoder->field_ebc);
			if (result)
				return result;
		}
		position += count;
	}
	if (decoder->field_28c == 0)
		prvSpeechFramePostFilter(decoder, speech, frame);
	float_copy_WMSP(excitation + (decoder->field_a - decoder->field_1e0), decoder->field_1dc, (word)decoder->field_1e0);
	prvExcShiftMemory(decoder);
	decoder->field_d8++;
	return WMAV_OK;
}

HRESULT prvFakeExcDecSpSuperframe(s_wmav_decoder *decoder, const byte *data, int position, int size, int *end, int *left, dword *samples)
{
	dword rate;
	int more;
	short frames, i, flag, code;
	HRESULT result;

	*end = position;
	*samples = decoder->field_c * decoder->field_a;
	(*end)++;
	if (size < *end)
	{
		*end = size;
		return WMAV_NEED_DATA;
	}
	if (prvExtractBits(data, *end - 1, 1))
	{
		*end += 12;
		if (size < *end)
		{
			*end = size;
			return WMAV_NEED_DATA;
		}
		*samples = prvExtractBits(data, *end - 12, 12);
		if (*samples > (dword)(decoder->field_c * decoder->field_a))
			return WMAV_FAIL;
	}
	frames = decoder->field_c;
	if (decoder->field_b4)
		*end += decoder->field_19c;
	rate = decoder->samples_per_second;
	if (size < *end)
	{
		*end = size;
		return WMAV_NEED_DATA;
	}
	for (i = 0; i < frames; i++)
	{
		if (decoder->field_b4 == 0)
			*end += decoder->field_19e;
		result = prvFakeExcDecSpFrame(decoder, data, end, size, rate);
		if (result)
		{
			*end = size;
			return result;
		}
	}
	*left = *end;
	if (size >= *end + 1)
	{
		flag = (short)prvExtractBits(data, *end, 1);
		(*end)++;
		if (flag)
		{
			if (size < *end + 4)
			{
				*end = size;
				return WMAV_NEED_DATA;
			}
			code = (short)prvExtractBits(data, *end, 4);
			*end += 4;
			more = data_430d20[code] + *end;
			if (size < more)
			{
				*end = size;
				return WMAV_NEED_DATA;
			}
			*end = more;
		}
		if (size < *end)
			return WMAV_NEED_DATA;
		return WMAV_OK;
	}
	else
	{
		*end = size;
		return WMAV_NEED_DATA;
	}
}

HRESULT prvExcDecSpSuperframe(s_wmav_decoder *decoder)
{
	const byte *data = decoder->field_8c;
	dword samples, more;
	int started, total;
	float *history;
	short i;
	HRESULT result;

	if (decoder->field_268 != 1)
		return WMAV_FAIL;
	if (decoder->field_26c != 0)
		return WMAV_NO_MEMORY;
	samples = decoder->field_c * decoder->field_a;
	more = prvExtractBits(data, decoder->field_98, 1);
	decoder->field_98++;
	if (more)
	{
		samples = prvExtractBits(data, decoder->field_98, 12);
		decoder->field_98 += 12;
	}
	if (decoder->field_b4)
	{
		if (prvExtractSpeechLSPBits(decoder))
			return WMAV_FAIL;
	}
	if (decoder->field_c0 == 0)
		prvGhostSpeechDecoder(decoder);
	started = decoder->field_c0;
	decoder->field_d8 = 0;
	while (decoder->field_d8 < decoder->field_c)
	{
		result = prvExcDecSpeechFrame(decoder);
		decoder->field_26c += decoder->field_a;
		if (result)
			return WMAV_FAIL;
	}
	if (samples < (dword)(decoder->field_c * decoder->field_a))
		decoder->field_26c += samples - decoder->field_c * decoder->field_a;
	if (started == 0)
		prvOLASpeechAndMusicOutputs(decoder);
	total = decoder->field_c * decoder->field_a;
	history = decoder->field_260 - (decoder->field_1e0 + decoder->order);
	for (i = 0; i < decoder->field_1e0 + decoder->order; i++)
		history[i] = history[total + i];
	decoder->field_98 = decoder->field_94;
	return WMAV_OK;
}
