// Speech codec "wmav": filling in a format, creating and setting up an encoder.
// @flags /O1 /Oi
#include "wmav_lib.h"
// @symbol __CIexp 0x372ffc

void *memset(void *, int, unsigned int);
double cos(double);
double exp(double);

HRESULT prvInitFormat(s_wmav_format *format, dword samples_per_second, int channels, dword bytes_per_second, int field_18, int mode);
int prvSetModeBitTable(void *table, const s_wmav_mode_bits *modes, dword samples_per_second);
void dspLSPtoLPC_WMSP(float *lsp, float *lpc, int order);
void prvExEBlockInitExE(void *state, word order);
HRESULT prvBitRateControl_Initialize(s_wmav_encoder *encoder);
int prvInitializePCP(s_wmav_pcp *pcp, dword samples_per_second, word field_e, word field_14, int mode, dword field_8, int field_c, word max_lag);
void prvInitializeSubPCP(s_wmav_sub_pcp *sub, s_wmav_pcp *pcp, dword samples_per_second, word min_lag, int field_c);
void WMAVoiceRealForwFFT();
void wmsCcsFft();
extern const word data_42aea4;

#define MAX(a, b) ((a) > (b) ? (a) : (b))

HRESULT __stdcall wmavencInitFormat(s_wmav_format *format, dword samples_per_second, word channels, dword bytes_per_second, word field_18, int mode)
{
	HRESULT result = prvCheckConfig(&samples_per_second, &channels, &bytes_per_second, 0, &field_18, &mode);

	if (result == 0)
		result = prvInitFormat(format, samples_per_second, channels, bytes_per_second, field_18, mode);
	return result;
}

HRESULT __stdcall wmavencNew(s_wmav_encoder **out)
{
	s_wmav_encoder *encoder;

	if (out == 0)
		return WMAV_BAD_ARGUMENT;
	encoder = function_33e14b(sizeof(s_wmav_encoder));
	if (encoder == 0)
		return WMAV_NO_MEMORY;
	memset(encoder, 0, sizeof(s_wmav_encoder));
	encoder->ready = 0;
	encoder->real_fft = WMAVoiceRealForwFFT;
	encoder->complex_fft = wmsCcsFft;
	*out = encoder;
	return WMAV_OK;
}

HRESULT __stdcall function_337f67(void *handle, s_wmav_format *format)
{
	s_wmav_encoder *encoder = handle;
	int music_delay = 0;
	int field_924c = 1;
	const s_wmav_rate *rate;
	const s_wmav_mode_tree *tree;
	int i, count, part;

	if (encoder == 0 || format == 0 || encoder->ready)
		return WMAV_FAIL;
	encoder->ready = 1;
	encoder->field_4748 = 0;
	encoder->field_4750 = 0;
	encoder->field_475c = 0;
	encoder->field_5804 = 0;
	encoder->field_5808 = 0;
	encoder->field_580c = 0;
	encoder->field_5814 = 0;
	encoder->field_5810 = 0;
	encoder->field_5960 = 0;
	encoder->field_5970 = 0;
	encoder->field_5968 = 0;
	encoder->field_4784 = 0;
	encoder->buffer = 0;
	encoder->field_4710 = 0;
	encoder->field_470c = 0;
	encoder->field_4708 = 0;
	encoder->field_4704 = 0;
	encoder->left_buffer = 0;
	encoder->field_715c = 0;
	encoder->field_7150 = 0;
	encoder->field_4638 = 0;
	encoder->rate_control = 0;
	encoder->superframes = 0;
	encoder->sub_pcp = 0;
	encoder->music_encoder = 0;
	encoder->field_9230 = 0;
	encoder->mode_bits = 0;
	encoder->time_stamps = 0;
	if (prvCheckFormat(format))
		return WMAV_BAD_FORMAT;
	rate = prvGetRateEntry(format->samples_per_second, format->channels, format->bytes_per_second);
	if (rate == 0)
		return WMAV_BAD_FORMAT;
	prvSetFuncPtrWMAENC(&encoder->music);
	encoder->channels = format->channels;
	encoder->samples_per_second = format->samples_per_second;
	encoder->bytes_per_second = format->bytes_per_second;
	encoder->field_a = format->field_a;
	encoder->field_c = format->field_e;
	encoder->field_e = format->field_10;
	encoder->field_10 = format->field_12;
	encoder->field_12 = format->field_14;
	encoder->field_14 = format->field_16;
	encoder->field_16 = format->field_18;
	encoder->field_18 = format->field_20;
	encoder->field_1c = format->field_1c;
	encoder->field_20 = format->field_28;
	if (format->flags & 0x1000)
		encoder->field_4788 = 16;
	else
		encoder->field_4788 = 10;
	encoder->field_57d8 = (word)((format->flags >> 13) & 1);
	encoder->field_57da = (word)((format->flags >> 14) & 1);
	if (format->flags & 1)
	{
		encoder->field_7164 = 1;
		if (format->flags & 2)
			encoder->field_7170 = 1;
		else
		{
			encoder->field_7170 = 0;
			if (format->flags & 0x200000)
			{
				encoder->field_7174 = 20;
				encoder->field_7176 = 8;
				encoder->field_7178 = 0.125f;
			}
			else if (format->flags & 0x400000)
			{
				encoder->field_7174 = 40;
				encoder->field_7176 = 4;
				encoder->field_7178 = 0.25f;
			}
			else if (format->flags & 0x800000)
			{
				encoder->field_7174 = 80;
				encoder->field_7176 = 2;
				encoder->field_7178 = 0.5f;
			}
			else
				return WMAV_FAIL;
		}
		encoder->field_716c = (word)((format->flags >> 2) & 0xf);
		encoder->field_7168 = (format->flags & 0x40) == 0x40;
		encoder->field_716e = (byte)((format->flags >> 7) & 0xf);
	}
	else
		encoder->field_7164 = 0;
	encoder->field_717c = 127.0f / format->samples_per_second * 100.0f;
	encoder->field_7180 = 0;
	encoder->field_50 = 4;
	encoder->field_5c = 1;
	encoder->field_60 = 1;
	encoder->field_58 = rate->field_c;
	encoder->field_64 = rate->field_10;
	encoder->header_bits = encoder->field_58 + encoder->field_64 + encoder->field_50 + encoder->field_5c;
	encoder->field_2c = 1;
	encoder->field_24 = 3;
	encoder->field_4620 = encoder->field_e * encoder->field_12 * encoder->field_10;
	encoder->history = 0x400;
	encoder->input_size = encoder->field_4620 + encoder->field_1c + encoder->history;
	encoder->field_4740 = encoder->input_size;
	encoder->field_4748 = function_33e14b(encoder->input_size * sizeof(short));
	if (encoder->field_4748 == 0)
		return WMAV_FAIL;
	for (i = 0; i < encoder->history; i++)
		encoder->field_4748[i] = 0;
	encoder->field_474c = encoder->field_4748 + encoder->history;
	encoder->input_count = 0;
	encoder->field_4750 = function_33e14b(encoder->input_size * sizeof(short));
	if (encoder->field_4750 == 0)
		return WMAV_FAIL;
	for (i = 0; i < encoder->history; i++)
		encoder->field_4750[i] = 0;
	encoder->field_4754 = encoder->field_4750 + encoder->history;
	encoder->field_4758 = encoder->input_size;
	encoder->field_475c = function_33e14b(encoder->field_4758 * sizeof(float));
	if (encoder->field_475c == 0)
		return WMAV_FAIL;
	for (i = 0; i < encoder->history; i++)
		encoder->field_475c[i] = 0.0f;
	memset(encoder->field_4764, 0, sizeof(encoder->field_4764));
	encoder->field_4760 = encoder->field_475c + encoder->history;
	encoder->field_4790 = rate->analysis->field_8;
	encoder->order = encoder->field_4788;
	encoder->window_size = rate->analysis->window_size;
	encoder->field_5804 = function_33e14b(encoder->field_10 * sizeof(float *));
	if (encoder->field_5804 == 0)
		return WMAV_NO_MEMORY;
	encoder->field_5808 = function_33e14b(encoder->field_10 * sizeof(float *));
	if (encoder->field_5808 == 0)
		return WMAV_NO_MEMORY;
	encoder->field_580c = function_33e14b(encoder->field_10 * sizeof(float *));
	if (encoder->field_580c == 0)
		return WMAV_NO_MEMORY;
	encoder->field_5814 = function_33e14b(encoder->field_10 * sizeof(float *));
	if (encoder->field_5814 == 0)
		return WMAV_NO_MEMORY;
	encoder->field_5810 = function_33e14b(encoder->field_10 * sizeof(float *));
	if (encoder->field_5810 == 0)
		return WMAV_NO_MEMORY;
	for (i = 0; i < encoder->field_10; i++)
	{
		encoder->field_5804[i] = 0;
		encoder->field_5808[i] = 0;
		encoder->field_580c[i] = 0;
		encoder->field_5814[i] = 0;
		encoder->field_5810[i] = 0;
	}
	for (i = 0; i < encoder->field_10; i++)
	{
		encoder->field_5804[i] = function_33e14b(encoder->field_4788 * sizeof(float));
		if (encoder->field_5804[i] == 0)
			return WMAV_NO_MEMORY;
		encoder->field_5808[i] = function_33e14b(encoder->field_4788 * sizeof(float));
		if (encoder->field_5808[i] == 0)
			return WMAV_NO_MEMORY;
		encoder->field_580c[i] = function_33e14b(encoder->field_4788 * sizeof(float));
		if (encoder->field_580c[i] == 0)
			return WMAV_NO_MEMORY;
		encoder->field_5814[i] = function_33e14b(encoder->field_4788 * sizeof(float));
		if (encoder->field_5814[i] == 0)
			return WMAV_NO_MEMORY;
		encoder->field_5810[i] = function_33e14b(encoder->field_4788 * sizeof(float));
		if (encoder->field_5810[i] == 0)
			return WMAV_NO_MEMORY;
	}
	for (i = 0; i < (int)encoder->window_size; i++)
		encoder->window[i] = 0.54f - 0.46f * (float)cos(2 * i * 3.141592741f / encoder->window_size);
	for (i = 1; i < encoder->field_4788 + 1; i++)
	{
		float x = i * encoder->field_4790 * 6.283185482f / encoder->samples_per_second;

		encoder->lag_window[i] = (float)exp(x * x * -0.5);
	}
	encoder->lag_window[0] = 1.00003f;
	for (i = 0; i < encoder->field_4788; i++)
		encoder->field_5898[i] = encoder->field_5858[i] = (float)(i + 1) / (float)(encoder->order * 2 + 2);
	dspLSPtoLPC_WMSP(encoder->field_5858, encoder->field_5818, encoder->field_4788);
	encoder->max_lag = (int)((float)(encoder->samples_per_second * 0.0185) + 0.2f);
	encoder->field_5994 = encoder->max_lag + 8;
	encoder->min_lag = (int)((float)(encoder->samples_per_second * 0.0025) + 0.2f);
	encoder->sub_pcp_count = (encoder->input_size - encoder->history) * encoder->field_14 / encoder->field_e - 1;
	encoder->field_5978 = encoder->field_5984 = encoder->field_5980 = encoder->field_597c = 0;
	encoder->field_5940 = encoder->samples_per_second * 0.005f;
	encoder->field_5944 = 0.1f;
	encoder->field_598c = 30.0f;
	encoder->field_5948[0] = encoder->field_5940;
	for (i = 1; i < 5; i++)
		encoder->field_5948[i] = encoder->field_5948[0];
	encoder->field_595c = encoder->field_5948[0];
	encoder->field_5974 = 0;
	encoder->field_5960 = function_33e14b(encoder->field_10 * sizeof(int));
	if (encoder->field_5960 == 0)
		return WMAV_NO_MEMORY;
	encoder->field_5970 = function_33e14b(encoder->field_10 * sizeof(int));
	if (encoder->field_5970 == 0)
		return WMAV_NO_MEMORY;
	encoder->field_5968 = function_33e14b(encoder->field_10 * sizeof(int));
	if (encoder->field_5968 == 0)
		return WMAV_NO_MEMORY;
	encoder->field_4780 = encoder->field_e / encoder->field_14;
	encoder->field_4784 = function_33e14b(encoder->field_4780 * sizeof(int));
	if (encoder->field_4784 == 0)
		return WMAV_NO_MEMORY;
	encoder->mode_bits = function_33e14b(data_42aea4 * 8);
	if (encoder->mode_bits == 0)
		return WMAV_NO_MEMORY;
	tree = prvGetSpeechModeTreeInfo(encoder->samples_per_second, encoder->bytes_per_second, encoder->field_20);
	if (tree == 0)
		return WMAV_FAIL;
	if (prvSetModeBitTable(encoder->mode_bits, tree->modes, encoder->samples_per_second))
		return WMAV_FAIL;
	encoder->buffer_size = (encoder->field_18 + encoder->field_16 + 1) * encoder->field_e * encoder->field_12 * encoder->field_10
		* encoder->bytes_per_second / encoder->samples_per_second;
	encoder->buffer_bits = 0;
	encoder->packet_number = 0;
	encoder->buffer = function_33e14b(encoder->buffer_size);
	if (encoder->buffer == 0)
		return WMAV_NO_MEMORY;
	encoder->field_4710 = function_33e14b(encoder->field_10 * sizeof(int));
	if (encoder->field_4710 == 0)
		return WMAV_NO_MEMORY;
	encoder->field_470c = function_33e14b(encoder->field_10 * sizeof(int));
	if (encoder->field_470c == 0)
		return WMAV_NO_MEMORY;
	encoder->field_4708 = function_33e14b(encoder->field_10 * sizeof(int));
	if (encoder->field_4708 == 0)
		return WMAV_NO_MEMORY;
	encoder->field_4704 = function_33e14b(encoder->field_10 * sizeof(int));
	if (encoder->field_4704 == 0)
		return WMAV_NO_MEMORY;
	encoder->left_bits = 0;
	encoder->field_74 = 0;
	encoder->left_size = (1 << encoder->field_64) / 8 + 1;
	encoder->left_buffer = function_33e14b(encoder->left_size);
	if (encoder->left_buffer == 0)
		return WMAV_NO_MEMORY;
	for (i = 0; i < 0x640; i++)
		encoder->superframe_bits[i] = -1;
	encoder->superframe_count = 0;
	encoder->field_34 = 0;
	prvExEBlockInitExE(encoder->field_5998, encoder->order);
	encoder->field_7150 = function_33e14b(format->samples_per_second == 8000 ? 0xfea0 : 0x3fa8);
	if (encoder->field_7150 == 0)
		return WMAV_NO_MEMORY;
	encoder->field_472c = 0.0f;
	if (encoder->samples_per_second == 8000)
	{
		if (encoder->bytes_per_second == 1000)
			encoder->field_472c = 8.0f;
		else if (encoder->bytes_per_second == 625)
			encoder->field_472c = 13.0f;
	}
	if (encoder->field_20 != 1)
	{
		int delay, value;

		if (encoder->music.create)
		{
			encoder->music_encoder = encoder->music.create();
			if (encoder->music_encoder == 0)
				return WMAV_NO_MEMORY;
		}
		if (encoder->music.init)
		{
			HRESULT result = encoder->music.init(encoder->music_encoder, format->samples_per_second, format->channels, format->field_e,
				format->bytes_per_second, &delay, &value, &encoder->field_71a0, &encoder->field_71a4);

			if (result < 0)
			{
				if (encoder->music_encoder)
				{
					if (encoder->music.free == 0)
						return WMAV_FAIL;
					encoder->music.free(encoder->music_encoder);
					encoder->music_encoder = 0;
				}
				return result;
			}
		}
		else
		{
			delay = 0;
			encoder->field_71a0 = 0;
			value = 1;
			encoder->field_71a4 = 0;
		}
		if (encoder->field_71a4 > 0)
		{
			encoder->field_9230 = function_33e14b(encoder->field_71a4 * sizeof(int));
			if (encoder->field_9230 == 0)
				return WMAV_NO_MEMORY;
		}
		count = encoder->field_71a0;
		encoder->field_462c = MAX((int)(encoder->field_e * encoder->field_10 * encoder->field_12 * encoder->bytes_per_second
			/ encoder->samples_per_second * (encoder->field_18 + encoder->field_16 + 1)) - count, 0);
		encoder->field_4628 = 0;
		music_delay = delay;
		field_924c = value;
	}
	encoder->field_71a8 = 0;
	encoder->field_71ae = (word)music_delay;
	for (i = 0; i < 32; i++)
		encoder->field_91b0[i] = 0;
	encoder->field_9244 = encoder->field_e * encoder->field_10;
	encoder->field_9248 = music_delay;
	encoder->field_924c = field_924c;
	encoder->field_7158 = encoder->field_e * encoder->field_10 * encoder->field_12 + MAX(encoder->order + encoder->field_5994, music_delay) + 0x600;
	encoder->field_715c = function_33e14b(encoder->field_7158 * sizeof(float));
	if (encoder->field_715c == 0)
		return WMAV_NO_MEMORY;
	encoder->output = encoder->field_715c + MAX(encoder->order + encoder->field_5994, music_delay);
	encoder->field_4670 = 1;
	encoder->field_4624 = 1;
	switch (encoder->samples_per_second)
	{
	case 22050:
		count = rate->field_14 * 20 + 24;
		break;
	case 16000:
		count = rate->field_14 * 10 + 14;
		break;
	case 11025:
		count = rate->field_14 * 30 + 34;
		break;
	case 8000:
		count = rate->field_14 * 15 + 19;
		break;
	default:
		return WMAV_BAD_FORMAT;
	}
	encoder->field_4638 = function_33e14b(count * sizeof(int));
	if (encoder->field_4638 == 0)
		return WMAV_NO_MEMORY;
	encoder->field_38 = 0;
	encoder->field_3c = 0;
	count = encoder->field_1c / (encoder->field_10 * encoder->field_e) + encoder->field_12;
	if (encoder->field_20 == 2 || encoder->field_20 == 0 || encoder->field_20 == 4)
		count = count * 3 / 2;
	encoder->superframes = function_33e14b((count + 2) * sizeof(s_wmav_packet_info));
	if (encoder->superframes == 0)
		return WMAV_NO_MEMORY;
	encoder->superframes++;
	encoder->superframes[-1].field_14 = 0;
	encoder->superframes[-1].field_10 = -1;
	encoder->field_4614 = count;
	if (encoder->field_20 == 2)
	{
		encoder->field_4724 = 1;
		encoder->field_4728 = 1;
	}
	else
	{
		encoder->field_4724 = 0;
		encoder->field_4728 = 0;
	}
	encoder->rate_control = function_33e14b(0x13c);
	if (encoder->rate_control == 0)
		return WMAV_NO_MEMORY;
	if (prvBitRateControl_Initialize(encoder))
		return WMAV_FAIL;
	if (prvInitializePCP(&encoder->pcp, encoder->samples_per_second, encoder->field_e, encoder->field_14, encoder->field_20,
		rate->layout->field_8, rate->layout->field_c, (word)encoder->max_lag))
		return WMAV_NO_MEMORY;
	encoder->sub_pcp = function_33e14b(encoder->sub_pcp_count * sizeof(s_wmav_sub_pcp));
	if (encoder->sub_pcp == 0)
		return WMAV_NO_MEMORY;
	memset(encoder->sub_pcp, 0, sizeof(encoder->sub_pcp));
	for (part = 0; part < encoder->sub_pcp_count; part++)
		prvInitializeSubPCP(&encoder->sub_pcp[part], &encoder->pcp, encoder->samples_per_second, (word)encoder->min_lag, rate->layout->field_c);
	encoder->field_461c = (word)(encoder->field_1c / (encoder->field_10 * encoder->field_e) + encoder->field_12);
	encoder->time_stamps = function_33e14b((encoder->field_461c + 1) * sizeof(s_wmav_time_stamp));
	if (encoder->time_stamps == 0)
		return WMAV_NO_MEMORY;
	memset(encoder->time_stamps, 0, (encoder->field_461c + 1) * sizeof(s_wmav_time_stamp));
	encoder->time_stamps++;
	encoder->time_stamps[-1].sample = -(encoder->field_10 * encoder->field_e);
	encoder->time_stamps[-1].time = encoder->time_stamps[-1].sample * 10000000 / encoder->samples_per_second;
	encoder->time_stamp_count = 0;
	return WMAV_OK;
}
