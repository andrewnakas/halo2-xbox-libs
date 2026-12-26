// Speech codec "wmav": tables of the bit rates, checking and filling in a format, and its fast Fourier transform.
// @flags /O1 /Oi
#include "wmav_lib.h"

double cos(double);
double sin(double);

extern const s_wmav_rates data_418ff8[4];
extern const s_wmav_postfilter data_418b18[4], data_418b88[2], data_418bc0[4], data_418c30[2];
extern const s_wmav_mode_tree data_418c68[4], data_418d98[2], data_418e30[4], data_418f60[2];
extern const int data_42aec4[][9];
#define MAX(a, b) ((a) > (b) ? (a) : (b))

extern const float data_42cc88[];      // pairs: cosine, sine

const s_wmav_rate *prvGetRateEntry(dword samples_per_second, int channels, dword bytes_per_second)
{
	const s_wmav_rate *result = 0;
	const s_wmav_rates *rates;
	const s_wmav_rate *list;
	word i, count;

	for (i = 0; i < 4; i++)
	{
		rates = &data_418ff8[i];
		if (rates->samples_per_second == samples_per_second && rates->channels == channels)
			break;
		rates = 0;
	}
	if (rates == 0)
		return 0;
	list = rates->rates;
	count = rates->count;
	for (i = 0; i < count; i++)
	{
		if (list[i].bits_per_second == bytes_per_second * 8)
		{
			result = &list[i];
			break;
		}
	}
	return result;
}

const s_wmav_postfilter *prvGetPostfilterInfo(dword samples_per_second, dword bytes_per_second, int mode)
{
	const s_wmav_postfilter *result = 0;
	const s_wmav_postfilter *list;
	word i, count;

	switch (samples_per_second)
	{
	case 22050:
		list = data_418c30;
		count = 2;
		break;
	case 16000:
		list = data_418bc0;
		count = 4;
		break;
	case 11025:
		list = data_418b88;
		count = 2;
		break;
	case 8000:
		list = data_418b18;
		count = 4;
		break;
	default:
		return 0;
	}
	for (i = 0; i < count; i++)
	{
		if (list[i].bits_per_second == bytes_per_second * 8)
		{
			if (mode == 1 && list[i].field_4 == 1)
			{
				result = &list[i];
				break;
			}
			if (list[i].field_4 == 0)
			{
				result = &list[i];
				break;
			}
		}
	}
	return result;
}

const s_wmav_mode_tree *prvGetSpeechModeTreeInfo(dword samples_per_second, dword bytes_per_second, int mode)
{
	const s_wmav_mode_tree *result = 0;
	const s_wmav_mode_tree *list;
	word i, count;

	switch (samples_per_second)
	{
	case 22050:
		list = data_418f60;
		count = 2;
		break;
	case 16000:
		list = data_418e30;
		count = 4;
		break;
	case 11025:
		list = data_418d98;
		count = 2;
		break;
	case 8000:
		list = data_418c68;
		count = 4;
		break;
	default:
		return 0;
	}
	for (i = 0; i < count; i++)
	{
		if (list[i].bits_per_second == bytes_per_second * 8)
		{
			if (mode == 1 && list[i].field_4 == 1)
			{
				result = &list[i];
				break;
			}
			if (list[i].field_4 == 0)
			{
				result = &list[i];
				break;
			}
		}
	}
	return result;
}

dword prvSamplesToBits(dword samples, dword samples_per_second, dword bits_per_second)
{
	return (dword)(((int64)samples * bits_per_second + samples_per_second - 1) / samples_per_second);
}

void prvSetFuncPtrWMAENC(s_wmav_encoder_functions *functions)
{
	functions->create = 0;
	functions->field_4 = 0;
	functions->init = 0;
	functions->field_c = 0;
	functions->field_10 = 0;
	functions->free = 0;
}

HRESULT prvCheckConfig(dword *samples_per_second, word *channels, dword *bytes_per_second, word *field_a, word *field_18, int *mode)
{
	int samples_ok = 1;
	int channels_ok = 1;
	int bytes_ok = 1;
	int field_a_ok = 1;
	int field_18_ok = 1;
	int mode_ok = 1;
	word i, j;

	for (i = 0; i < 4; i++)
	{
		const s_wmav_rates *rates = &data_418ff8[i];

		if (samples_per_second != 0)
			samples_ok = rates->samples_per_second == *samples_per_second;
		if (channels != 0)
			channels_ok = rates->channels == *channels;
		if (samples_ok && channels_ok)
		{
			const s_wmav_rate *list = rates->rates;
			word count = rates->count;

			for (j = 0; j < count; j++)
			{
				if (bytes_per_second != 0)
					bytes_ok = list[j].bits_per_second == *bytes_per_second * 8;
				if (field_a != 0)
					field_a_ok = list[j].field_4 == *field_a;
				if (field_18 != 0)
					field_18_ok = *field_18 >= 1 && *field_18 <= list[j].field_6;
				if (mode != 0)
					mode_ok = *mode == 1;
				if (bytes_ok && field_a_ok && field_18_ok && mode_ok)
					return WMAV_OK;
			}
		}
	}
	return WMAV_BAD_ARGUMENT;
}

HRESULT prvBufferSizeBits(dword samples_per_second, dword bytes_per_second, dword field_a, word blocks, word frames, word samples, int mode, dword *out)
{
	int row, mode_bits;
	dword speech, music; dword size;

	switch (samples_per_second)
	{
	case 22050:
		row = 41;
		mode_bits = 6;
		break;
	case 16000:
		row = 33;
		mode_bits = 5;
		break;
	case 11025:
		row = 25;
		mode_bits = 5;
		break;
	case 8000:
		row = 17;
		mode_bits = 5;
		break;
	default:
		return WMAV_FAIL;
	}
	speech = (data_42aec4[row][0] + 17) * frames + 1;
	music = 0;
	if (mode == 0)
		music = prvSamplesToBits(samples, samples_per_second, bytes_per_second * 8) + mode_bits + 2;
	speech = (speech + 7) / 8 * 8;
	music = (music + 7) / 8 * 8;
	size = blocks * field_a * 8;
	*out = size + (speech > music ? speech : music) * 2;
	return WMAV_OK;
}

HRESULT prvInitFormat(s_wmav_format *format, dword samples_per_second, int channels, dword bytes_per_second, int field_18, int mode)
{
	const s_wmav_rate *rate;
	const s_wmav_postfilter *postfilter;
	const s_wmav_mode_tree *tree;
	int i, position;

	rate = prvGetRateEntry(samples_per_second, channels, bytes_per_second);
	if (rate == 0)
		return WMAV_BAD_FORMAT;
	postfilter = prvGetPostfilterInfo(samples_per_second, bytes_per_second, mode);
	if (postfilter == 0)
		return WMAV_BAD_FORMAT;
	tree = prvGetSpeechModeTreeInfo(samples_per_second, bytes_per_second, mode);
	if (tree == 0)
		return WMAV_BAD_FORMAT;
	format->samples_per_second = samples_per_second;
	format->channels = (word)channels;
	format->bytes_per_second = bytes_per_second;
	format->field_28 = mode;
	format->field_18 = (word)field_18;
	format->field_a = rate->field_4;
	format->field_10 = rate->layout->field_0;
	format->field_12 = rate->layout->field_2;
	format->field_14 = rate->layout->field_4;
	format->field_16 = rate->layout->field_6;
	format->field_1c = rate->field_14 * format->field_14 * format->field_12 * format->field_10;
	format->field_24 = 0;
	format->field_e = 2;
	format->field_20 = (word)field_18;
	if ((word)field_18 > rate->field_14)
		return WMAV_BAD_FORMAT;
	format->flags = 0;
	format->flags |= postfilter->field_8;
	format->flags |= postfilter->field_c << 1;
	format->flags |= postfilter->field_10 << 2;
	format->flags |= postfilter->field_14 << 6;
	format->flags |= (mode != 1) << 11 | postfilter->field_18 << 7;
	format->flags |= (rate->analysis->order == 16) << 12;
	format->flags |= rate->analysis->field_e << 13;
	format->flags |= ((word)field_18 | 0x30) << 15 | rate->analysis->field_c << 14;
	format->flags |= postfilter->field_1a << 21;
	format->mode_tree[0] = 0;
	format->mode_tree[1] = 0;
	position = 0;
	for (i = 0; i < 17; i++)
	{
		prvInsertBits((byte *)format->mode_tree, position, tree->modes[i].field_2, 3);
		position += 3;
	}
	format->field_30 = 0;
	if (prvBufferSizeBits(format->samples_per_second, format->bytes_per_second, format->field_a, format->field_20 + format->field_18 + 1,
		format->field_12, 0, format->field_28 == 1, &format->field_2c))
		return WMAV_BAD_FORMAT;
	return WMAV_OK;
}

HRESULT prvCheckFormat(s_wmav_format *format)
{
	const s_wmav_rate *rate;
	const s_wmav_postfilter *postfilter;
	const s_wmav_mode_tree *tree;
	dword bits[2];
	int i, position;
	dword size;

	if (prvCheckConfig(&format->samples_per_second, &format->channels, &format->bytes_per_second, &format->field_a, &format->field_18, &format->field_28))
		return WMAV_FAIL;
	rate = prvGetRateEntry(format->samples_per_second, format->channels, format->bytes_per_second);
	if (rate == 0)
		return WMAV_BAD_FORMAT;
	postfilter = prvGetPostfilterInfo(format->samples_per_second, format->bytes_per_second, format->field_28);
	if (postfilter == 0)
		return WMAV_BAD_FORMAT;
	tree = prvGetSpeechModeTreeInfo(format->samples_per_second, format->bytes_per_second, format->field_28);
	if (tree == 0)
		return WMAV_BAD_FORMAT;
	if (format->field_a != rate->field_4)
		return WMAV_FAIL;
	if (format->field_10 != rate->layout->field_0)
		return WMAV_FAIL;
	if (format->field_12 != rate->layout->field_2)
		return WMAV_FAIL;
	if (format->field_14 != rate->layout->field_4)
		return WMAV_FAIL;
	if (format->field_16 != rate->layout->field_6)
		return WMAV_FAIL;
	if (format->field_1c != rate->field_14 * format->field_14 * format->field_12 * format->field_10)
		return WMAV_FAIL;
	if (format->field_e != 2)
		return WMAV_FAIL;
	if (format->field_20 != format->field_18)
		return WMAV_FAIL;
	if (format->field_18 > rate->field_14)
		return WMAV_FAIL;
	if ((format->flags & 1) != postfilter->field_8)
		return WMAV_FAIL;
	if (((format->flags >> 1) & 1) != postfilter->field_c)
		return WMAV_FAIL;
	if ((word)((format->flags >> 2) & 0xf) != postfilter->field_10)
		return WMAV_FAIL;
	if (((format->flags >> 6) & 1) != postfilter->field_14)
		return WMAV_FAIL;
	if ((word)((format->flags >> 7) & 0xf) != postfilter->field_18)
		return WMAV_FAIL;
	if (((format->flags >> 11) & 1) != (dword)(format->field_28 != 1))
		return WMAV_FAIL;
	if (((format->flags >> 12) & 1) != (dword)(rate->analysis->order == 16))
		return WMAV_FAIL;
	if ((word)((format->flags >> 13) & 1) != rate->analysis->field_e)
		return WMAV_FAIL;
	if ((word)((format->flags >> 14) & 1) != rate->analysis->field_c)
		return WMAV_FAIL;
	if ((word)((format->flags >> 15) & 0xf) != format->field_18)
		return WMAV_FAIL;
	if (!(format->flags & 0x80000))
		return WMAV_FAIL;
	if (!(format->flags & 0x100000))
		return WMAV_FAIL;
	if ((word)((format->flags >> 21) & 7) != postfilter->field_1a)
		return WMAV_FAIL;
	position = 0;
	bits[0] = 0;
	bits[1] = 0;
	for (i = 0; i < 17; i++)
	{
		prvInsertBits((byte *)bits, position, tree->modes[i].field_2, 3);
		position += 3;
	}
	if (format->mode_tree[0] != bits[0])
		return WMAV_FAIL;
	if (format->mode_tree[1] != bits[1])
		return WMAV_FAIL;
	if (format->field_30 != 0)
		return WMAV_FAIL;
	if (prvBufferSizeBits(format->samples_per_second, format->bytes_per_second, format->field_a, format->field_18 + format->field_20 + 1,
		format->field_12, 0, format->field_28 == 1, &size))
		return WMAV_BAD_FORMAT;
	if (format->field_2c != size)
		return WMAV_FAIL;
	return WMAV_OK;
}

void cFFT(float *a, float *b, int log_count, int inverse)
{
	float *re, *im;
	int n, i, j, k, l, half, step;
	float t, u, c, s;

	if (inverse == 0)
	{
		re = a;
		im = b;
	}
	else if (inverse == 1)
	{
		re = b;
		im = a;
	}
	n = 1 << log_count;
	j = 0;
	for (i = 0; i < n - 1; i++)
	{
		if (i < j)
		{
			t = re[i];
			re[i] = re[j];
			re[j] = t;
			t = im[i];
			im[i] = im[j];
			im[j] = t;
		}
		k = n / 2;
		while (k <= j)
		{
			j -= k;
			k /= 2;
		}
		j += k;
	}
	for (l = 0; l < log_count; l++)
	{
		half = 1 << l;
		step = half * 2;
		for (j = 0; j < half; j++)
		{
			t = j * 3.141592741f / half;
			c = (float)cos(t);
			s = -(float)sin(t);
			for (i = j; i < n; i += step)
			{
				k = i + half;
				t = c * re[k] - s * im[k];
				u = s * re[k] + (float)(c * im[k]);
				re[k] = re[i] - t;
				im[k] = im[i] - u;
				re[i] = t + re[i];
				im[i] = u + im[i];
			}
		}
	}
	if (inverse == 1)
	{
		for (i = 0; i < n; i++)
		{
			re[i] *= 1.0f / n;
			im[i] *= 1.0f / n;
		}
	}
}

HRESULT WMAVoiceRealForwFFT(float *data, word log_count)
{
	float im[512];
	float re[512];
	float out[1026];
	word n, half;
	word step;
	short i, k;
	float *a, *b;
	float ar, ai, br, bi, x;

	n = (word)(1 << log_count);
	if (n > 1024 || n == 1)
		return WMAV_BAD_ARGUMENT;
	half = (word)(n >> 1);
	step = (word)(1024 / n);
	for (i = 0; i < half; i++)
	{
		re[i] = data[i * 2];
		im[i] = data[i * 2 + 1];
	}
	cFFT(re, im, log_count - 1, 0);
	for (i = 0; i < half; i++)
	{
		data[i * 2] = re[i];
		data[i * 2 + 1] = im[i];
	}
	out[0] = data[1] + data[0];
	out[1] = 0.0f;
	out[n] = data[0] - data[1];
	out[n + 1] = 0.0f;
	for (i = 2; i < half; i += 2)
	{
		b = &data[n - i];
		a = &data[i];
		ar = 0.5f * (data[n - i] + a[0]);
		ai = 0.5f * (b[1] + a[1]);
		br = 0.5f * (a[1] - b[1]);
		bi = 0.5f * (b[0] - a[0]);
		k = (short)(step * i / 2);
		out[i] = ai * data_42cc88[k * 2] + bi * data_42cc88[k * 2 + 1] + ar;
		out[i + 1] = bi * data_42cc88[k * 2] + br - ai * data_42cc88[k * 2 + 1];
		out[n - i] = ar - ai * data_42cc88[k * 2] - bi * data_42cc88[k * 2 + 1];
		out[n - i + 1] = bi * data_42cc88[k * 2] - br - ai * data_42cc88[k * 2 + 1];
	}
	k = (short)(step * half / 2);
	x = data[half + 1];
	out[half] = x * data_42cc88[k * 2] + data[half];
	out[half + 1] = -(x * data_42cc88[k * 2 + 1]);
	for (i = 0; i < n + 2; i++)
		data[i] = out[i];
	return WMAV_OK;
}
