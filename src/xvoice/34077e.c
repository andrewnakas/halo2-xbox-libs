// Speech codec "wmav": cutting the input into superframes, the bits each of them gets, and the frame loop of the
// excitation search: copying the state of the search, writing the spectrum, the filters the encoder runs for itself.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memcpy(void *, const void *, unsigned int);
void *memset(void *, int, unsigned int);
void srand(unsigned int);

// rate control
int prvBitRateControl_GetExpectBits(s_wmav_encoder *encoder, const int *levels, int first, int last, int by_frame);
int prvBitRateControl_AdjustBitRateAndMode(s_wmav_encoder *encoder, int *levels, int first, int last_superframe, int bits, int low, int high);
HRESULT prvBitRateControl_SetAvgMode(s_wmav_encoder *encoder);
HRESULT prvBitRateControl_GetSpeechSuperframeBitsAndMode(s_wmav_encoder *encoder, int superframe, int extra);

// signal helpers
void float_clear_WMSP(float *values, word count);
void float_copy_WMSP(const float *from, float *to, word count);
void prvLibFirFilter(float *out, const float *in, const float *filter, const float *history, word count, word order);
void apf(const float *in, float *out, const float *filter, float *state, word gain, word count, int mode, word order, word lag, word min_lag,
	word max_lag, word field_716c, int field_7168, byte field_716e, void *real_fft, void *complex_fft, word *field_7180, int field_7164,
	float field_717c);

// bit streams
void InitializePacket(byte *packet);
void InsertBits(byte *packet, word *values, int first, dword mask, int count);
void prvCombinePackets(byte *a, const byte *b, byte *out);

// excitation search
void function_3361a4(void);
void prvUpdatePitchClass(s_wmav_search *to, const s_wmav_search *from);
void prvLoadModeDependentParams(s_wmav_search *search, int mode);
void prvDetermineModeList(s_wmav_encoder *encoder, int superframe, short frame);
HRESULT prvExEBlockGenResIntLsp(s_wmav_search *search);
void prvExEBlockModResidual(s_wmav_search *search);
void prvExEBlockFindPeak(s_wmav_search *search);
HRESULT prvExEBlockGenWeightedTarget(s_wmav_search *search);
HRESULT prvExEBlockHypProcess(s_wmav_search *search);
int prvContinueTesting(s_wmav_encoder *encoder, short tried, s_wmav_search **searches, s_wmav_mode_choice *choice);
word prvSelectWinner(s_wmav_encoder *encoder, s_wmav_search **searches, s_wmav_mode_choice *choice);
void prvExEBlockSynthSpch(int field_2c, s_wmav_memory *memory, void *real_fft, void *complex_fft, s_wmav_search *search, word *field_7180,
	int field_7170, word field_7176, word field_7174, float field_7178, word field_716c, int field_7164, int field_7168, byte field_716e,
	float field_717c);
void prvUpdatePRNGSeed(word *seed);

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

// Cuts the input into superframes and returns how many of them can be coded now.
// All superframes are speech here. The loop's code shows that a branch for the other kind stood in it: count and samples have a
// second value there, so no pointer runs along, and the compiler had numbered about a hundred expressions before the first use
// of count. The branch never runs and left no code behind, so what stands in it (a superframe that follows music) is a guess.
int function_34077e(s_wmav_encoder *encoder)
{
	int part = encoder->field_e / encoder->field_14;
	int samples = encoder->field_9244;
	int first = encoder->field_38;
	int end = encoder->field_3c;
	int superframe = encoder->field_4620;
	int count = 0;
	int last_type = 1;
	int i;

	if (encoder->field_24 == 3)
	{
		encoder->superframes[-1].type = (byte)encoder->field_4670;
		if (encoder->field_4740 == 0)
		{
			encoder->superframes[0].field_4 = 0;
			encoder->superframes[0].field_8 = 0;
			encoder->superframes[1].field_4 = 0;
			encoder->superframes[1].field_8 = 0;
			encoder->superframes[0].field_c = samples;
			encoder->superframes[0].field_18 = 0;
			encoder->superframes[0].type = 1;
			encoder->superframes[0].field_14 = 0;
			encoder->superframes[0].field_10 = -1;
			encoder->field_4614 = 1;
			return encoder->field_4618 = 1;
		}
		encoder->superframes[0].field_14 = 0;
		encoder->superframes[0].field_10 = -1;
	}
	encoder->superframes[0].field_4 = first;
	encoder->superframes[0].field_8 = end;
	encoder->superframes[0].type = 1;
	encoder->superframes[0].field_10 = -1;
	encoder->superframes[0].field_14 = 0;
	while (first < encoder->field_4740)
	{
		if (last_type == 0)
		{
			samples = encoder->field_9248;
			for (i = 0; i < samples; i++)
				encoder->field_4760[first + i] = encoder->field_4754[first + i] * ((float)i / samples) + encoder->field_474c[first + i] * (1.0f - (float)i / samples);
			for (i = 0; i < count; i++)
				encoder->superframes[i].field_10 += samples;
			count = i;
			continue;
		}
		if (first + samples + part * 4 > encoder->input_size - encoder->history)
			break;
		end += samples;
		first += samples;
		encoder->superframes[count].field_8 = first - samples;
		encoder->superframes[count + 1].field_4 = first;
		encoder->superframes[count + 1].field_8 = end;
		encoder->superframes[count].field_c = samples;
		encoder->superframes[count].field_18 = -1;
		encoder->superframes[count + 1].field_18 = -2;
		if (encoder->superframes[count].field_4 + encoder->superframes[count].field_c > encoder->field_4740)
			encoder->superframes[count].field_18 = encoder->field_4740 - encoder->superframes[count].field_4;
		if (encoder->superframes[count].field_c != 0)
			count++;
		else
			encoder->superframes[count].field_4 = encoder->superframes[count].field_8;
		encoder->superframes[count].type = 1;
		encoder->superframes[count].field_10 = -1;
		encoder->superframes[count].field_14 = 0;
		last_type = 1;
	}
	encoder->field_4614 = 0;
	while (encoder->superframes[encoder->field_4614].field_4 < (encoder->field_18 + 1) * superframe && encoder->field_4614 < count)
		encoder->field_4614++;
	i = 0;
	while (encoder->superframes[i].field_4 < superframe && i < encoder->field_4614)
		i++;
	return encoder->field_4618 = i;
}

HRESULT prvBitRateControl(s_wmav_encoder *encoder, int superframe)
{
	s_wmav_packet_info *info = &encoder->superframes[superframe];

	if (info->type == 1)
	{
		dword input_count = encoder->input_count;
		int parts = encoder->field_e / encoder->field_14;
		s_wmav_rate_control *control = encoder->rate_control;
		int base, bits, low, high, extra, count, reached, limit;
		float range, bottom;

		prvBitRateControl_SetAvgMode(encoder);
		base = encoder->buffer_bits + encoder->left_bits;
		bits = prvBitRateControl_GetExpectBits(encoder, control->levels, superframe, encoder->field_4614, 0) + base;
		range = (float)(control->field_8 - control->field_c);
		bottom = (float)control->field_c;
		high = (int)(range * 0.8f + bottom);
		low = (int)(range * 0.5f + bottom);
		if (input_count > (dword)encoder->field_4620)
			bits -= (int)((dword)(encoder->superframes[encoder->field_4614].field_4 - encoder->field_4620) * control->bits_per_sample);
		if (bits < low)
			prvBitRateControl_AdjustBitRateAndMode(encoder, control->levels, superframe, encoder->field_4614, bits, low, high);
		else if (bits > high)
		{
			prvBitRateControl_AdjustBitRateAndMode(encoder, control->levels, superframe, encoder->field_4614, bits, high, high);
			if ((dword)control->levels[2] < (dword)control->field_38 || (dword)control->levels[3] < (dword)control->field_38)
				control->levels[2] = control->levels[3] = control->field_38;
		}
		if (bits < high)
		{
			reached = prvBitRateControl_AdjustBitRateAndMode(encoder, control->average_levels, superframe, encoder->field_4614, bits, high, high);
			count = (int)((float)(dword)(encoder->field_9248 * control->music_count) / parts + (control->counts[2] + control->counts[3]));
			if (count != 0)
				extra = (high - reached) / count;
			else
				extra = 0;
		}
		else
		{
			memcpy(control->average_levels, control->levels, sizeof(control->levels));
			extra = 0;
		}
		encoder->field_4730 = 0;
		range = (float)(control->field_8 - control->field_c);
		bottom = (float)control->field_c;
		high = (int)(range * 0.99f + bottom);
		limit = (int)(range * 0.9f + bottom);
		if (superframe == encoder->field_4618 - 1)
		{
			bits = prvBitRateControl_GetExpectBits(encoder, control->levels, superframe, superframe + 1, 1) + base;
			if (bits > high)
			{
				prvBitRateControl_AdjustBitRateAndMode(encoder, control->levels, superframe, superframe + 1, bits, high, high);
				memcpy(control->average_levels, control->levels, sizeof(control->levels));
				encoder->field_4730 = 1;
				extra = 0;
			}
			else
			{
				bits = prvBitRateControl_GetExpectBits(encoder, control->average_levels, superframe, superframe + 1, 1) + base;
				if (bits > high)
				{
					prvBitRateControl_AdjustBitRateAndMode(encoder, control->average_levels, superframe, superframe + 1, bits, high, high);
					extra = 0;
				}
			}
		}
		else
		{
			bits = prvBitRateControl_GetExpectBits(encoder, control->levels, superframe, encoder->field_4618, 0) + base;
			if (bits > limit)
			{
				prvBitRateControl_AdjustBitRateAndMode(encoder, control->levels, superframe, encoder->field_4618, bits, limit, limit);
				if ((dword)control->levels[2] < (dword)control->field_38 || (dword)control->levels[3] < (dword)control->field_38)
				{
					int levels[4];

					memcpy(levels, control->levels, sizeof(levels));
					levels[2] = levels[3] = control->field_38;
					bits = prvBitRateControl_GetExpectBits(encoder, levels, superframe, encoder->field_4618, 0) + base;
					if (bits <= high)
						memcpy(control->levels, levels, sizeof(levels));
				}
				memcpy(control->average_levels, control->levels, sizeof(control->levels));
				encoder->field_4730 = 1;
				extra = 0;
			}
			else
			{
				bits = prvBitRateControl_GetExpectBits(encoder, control->average_levels, superframe, encoder->field_4618, 0) + base;
				if (bits > high)
				{
					prvBitRateControl_AdjustBitRateAndMode(encoder, control->average_levels, superframe, encoder->field_4618, bits, high, high);
					extra = 0;
				}
			}
		}
		return prvBitRateControl_GetSpeechSuperframeBitsAndMode(encoder, superframe, extra);
	}
	else
	{
		int music = 0;
		int speech = 0;
		int seen = 0;
		int i;
		int total;
		float a, b;

		for (i = superframe; i < encoder->field_4614; i++)
		{
			if (encoder->superframes[i].type == 1)
			{
				speech += encoder->field_10 * encoder->field_e;
				seen = 1;
			}
			else if (seen == 0)
				music += encoder->field_9248;
		}
		total = encoder->superframes[encoder->field_4614].field_4 - info->field_4;
		a = (float)((float)speech / (float)total);
		b = (float)(1.0f - (float)music / (float)total);
		encoder->field_4734 = MAX(a, b);
	}
	return WMAV_OK;
}

void prvExEBlockInitExE(s_wmav_memory *memory, short order)
{
	short i;

	float_clear_WMSP(memory->field_cdc, 48);
	float_clear_WMSP(memory->excitation, 0x1a0);
	float_clear_WMSP(memory->field_c5c, 16);
	float_clear_WMSP(memory->field_c9c, 16);
	for (i = 0; i < 16; i++)
		memory->field_d9c[i] = memory->field_ddc[i] = (float)(i + 1) / (order + 1) * 0.5f;
	float_clear_WMSP(memory->field_c1c, 16);
	float_clear_WMSP(memory->post_filter, 0x307);
	memory->field_1124 = 0.0f;
	memory->field_17b4 = 0;
	memory->field_1132 = 0xff01;
	memory->field_1130 = 1;
	memory->field_112c = 40.0f;
	memory->field_1128 = 0;
	memory->field_112a = 0;
	float_clear_WMSP(memory->field_10bc, 16);
	float_clear_WMSP(memory->field_e3c, 0xa0);
	function_3361a4();
	srand(0);
	for (i = 0; i < 8; i++)
		memory->field_e1c[i] = 1.0f;
	memory->field_17b6 = 0;
}

HRESULT prvCopyEncodeStatus(const s_wmav_search *from, s_wmav_search *to)
{
	if (from == 0 || to == 0)
		return WMAV_FAIL;
	if (to != from)
		memcpy(to, from, from->field_c * sizeof(float) + 0x4bc);
	return WMAV_OK;
}

void prvShiftEncodeStatus(const s_wmav_search *from, s_wmav_search *to)
{
	to->seed = from->seed;
	float_copy_WMSP(from->excitation, to->excitation, (word)from->field_c);
	float_copy_WMSP(from->field_3cc, to->field_3cc, 48);
	to->field_3b8 = from->field_3b8;
	prvUpdatePitchClass(to, from);
	float_copy_WMSP(from->field_dbc, to->field_a8, 0xa0);
	to->field_a6 = from->field_a6;
	to->field_a0 = from->field_a0;
	to->field_a4 = from->field_a4;
	float_copy_WMSP(from->field_38, to->field_38, 10);
	float_copy_WMSP(from->field_60, to->field_60, from->order);
	float_copy_WMSP(from->field_328, to->field_328, from->order);
	float_copy_WMSP(from->field_368, to->field_368, from->order);
	float_copy_WMSP(from->field_494, to->field_494, 8);
	to->field_4b4 = from->field_4b4;
}

void prvSaveEncodeMem(const s_wmav_search *from, s_wmav_memory *to)
{
	to->field_17b4 = from->seed;
	float_copy_WMSP(from->excitation, to->excitation, (word)from->field_c);
	float_copy_WMSP(from->field_3cc, to->field_cdc, 48);
	to->field_1132 = from->field_3b8;
	to->field_1130 = from->type;
	if (from->field_1468 == 0)
		to->field_112c = 0.0f;
	else if (from->field_1468 == 2)
		to->field_112c = from->pitches[from->field_1474];
	else
		to->field_112c = from->pitch;
	to->field_112a = from->field_a6;
	to->field_1124 = from->field_a0;
	to->field_1128 = from->field_a4;
	float_copy_WMSP(from->field_38, to->field_10fc, 10);
	float_copy_WMSP(from->field_60, to->field_10bc, from->order);
	float_copy_WMSP(from->field_dbc, to->field_e3c, from->field_8);
	float_copy_WMSP(from->field_328, to->field_c5c, from->order);
	float_copy_WMSP(from->field_368, to->field_c9c, from->order);
	float_copy_WMSP(from->field_3c4, to->field_ddc, from->order);
	float_copy_WMSP(from->field_3c8, to->field_d9c, from->order);
	float_copy_WMSP(from->field_494, to->field_e1c, 8);
	to->field_17b6 = from->field_4b4;
}

void load_encode_memory(s_wmav_memory *from, s_wmav_search *to)
{
	to->seed = from->field_17b4;
	float_copy_WMSP(from->excitation, to->excitation, (word)to->field_c);
	float_copy_WMSP(from->field_cdc, to->field_3cc, 48);
	to->field_3b8 = from->field_1132;
	to->field_18 = from->field_1130;
	to->field_1c = from->field_112c;
	to->field_a6 = from->field_112a;
	to->field_a0 = from->field_1124;
	to->field_a4 = from->field_1128;
	float_copy_WMSP(from->field_10fc, to->field_38, 10);
	if (to->order <= 16)
	{
		float_copy_WMSP(from->field_10bc, to->field_60, to->order);
		float_copy_WMSP(from->field_c5c, to->field_328, to->order);
		float_copy_WMSP(from->field_c9c, to->field_368, to->order);
	}
	if (to->field_8 <= 0xa0)
		float_copy_WMSP(from->field_e3c, to->field_a8, to->field_8);
	to->field_48c = from->field_c1c;
	float_copy_WMSP(from->field_e1c, to->field_494, 8);
}

HRESULT prvInsertLspBits(s_wmav_encoder *encoder)
{
	word bits;
	int i;

	switch (encoder->samples_per_second)
	{
	case 8000:
	case 11025:
		bits = 0;
		for (i = 0; i < 8; i++)
		{
			InsertBits(encoder->field_3280, &encoder->field_57dc[i], 0, (1 << encoder->field_57f0[i]) - 1, 1);
			bits += encoder->field_57f0[i];
		}
		if (bits != 48)
			return WMAV_FAIL;
		break;
	case 16000:
	case 22050:
		bits = 0;
		for (i = 0; i < 9; i++)
		{
			InsertBits(encoder->field_3280, &encoder->field_57dc[i], 0, (1 << encoder->field_57f0[i]) - 1, 1);
			bits += encoder->field_57f0[i];
		}
		if (bits != 60)
			return WMAV_FAIL;
		break;
	}
	return WMAV_OK;
}

void prvExEOLASpeechAndMusicOutputs(s_wmav_encoder *encoder, int superframe)
{
	short i, count;
	float *out;
	const float *music;
	float weight, step;

	if (encoder->field_2c)
	{
		count = encoder->field_10 * encoder->field_e;
		out = encoder->output + count * superframe;
		music = encoder->field_71b0;
		count = MIN(count, encoder->field_71ac);
		step = weight = 1.0f / (count + 1);
		for (i = 0; i < count; i++)
		{
			out[i] = ((float)(1.0 - weight)) * music[i] + weight * out[i];
			weight = (weight + step);
		}
	}
}

HRESULT prvGhostPostFilterEncoder(s_wmav_encoder *encoder, const s_wmav_search *search)
{
	int position = encoder->field_4630;
	float *state = &encoder->field_5998[0].post_filter[0x261];
	float filtered[80];
	const float *in;
	word history = 0;
	word order, gain;
	short i;
	int mode;

	if (encoder->field_2c)
	{
		order = encoder->order;
		while (history + 80 < encoder->field_5994)
			history += 80;
		in = encoder->output + (position - history);
		float_clear_WMSP(encoder->field_5998[0].post_filter, 0x307);
		switch (search->field_1458)
		{
		default:
			mode = 2;
			break;
		case 1:
			mode = 1;
			break;
		case 0:
			mode = 0;
			break;
		}
		gain = search->field_143c;
		for (i = 0; i < history; i += 80)
			apf(in + i, filtered, encoder->field_5808[0], encoder->field_5998[0].post_filter, gain, 80, mode, order, (word)encoder->field_5994,
				(word)encoder->min_lag, (word)encoder->max_lag, encoder->field_716c, encoder->field_7168, encoder->field_716e,
				encoder->real_fft, encoder->complex_fft, &encoder->field_7180, encoder->field_7164, encoder->field_717c);
		memset(state, 0, 6 * sizeof(float));
	}
	return WMAV_OK;
}

HRESULT prvGhostSpeechEncoder(s_wmav_encoder *encoder)
{
	int position = encoder->field_4630;
	short order = encoder->order;
	s_wmav_memory *memory = encoder->field_5998;
	float *excitation;
	float history[16];
	const float *out;
	const short *in;
	short i;

	if (order <= 1 || order > 16)
		return WMAV_FAIL;
	in = encoder->field_4754 + position;
	out = encoder->output + position;
	for (i = 1; i <= order; i++)
	{
		memory->field_cdc[i - 1] = memory->field_c1c[i - 1] = out[-i];
		memory->field_10bc[i - 1] = in[-i];
	}
	float_clear_WMSP(memory->field_c5c, order);
	float_clear_WMSP(memory->field_c9c, order);
	float_clear_WMSP(&memory->field_cdc[16], 32);
	memory->field_112c = 0.0f;
	memory->field_1130 = 0;
	memory->field_112a = 0;
	memory->field_1124 = 0.0f;
	memory->field_1128 = 0;
	memory->field_1132 = 0xff01;
	memcpy(memory->field_d9c, encoder->field_5810[0], order * sizeof(float));
	memcpy(memory->field_ddc, encoder->field_5814[0], order * sizeof(float));
	out -= encoder->field_5994;
	excitation = memory->excitation;
	for (i = 1; i <= order; i++)
		history[i - 1] = out[-i];
	prvLibFirFilter(excitation, out, encoder->field_5808[0], history, (word)encoder->field_5994, order);
}

void prvExEBlockTransferStatus(s_wmav_encoder *encoder, s_wmav_search *search, int superframe, int frame)
{
	word samples = encoder->field_e;
	word frames = encoder->field_10;
	short offset;

	search->order = encoder->order;
	search->samples_per_second = encoder->samples_per_second;
	search->field_8 = encoder->field_e;
	search->field_c = encoder->field_5994;
	search->max_lag = encoder->max_lag;
	search->min_lag = encoder->min_lag;
	search->field_2c = encoder->field_5968[frame];
	search->field_1988 = 1;
	search->pitch = (word)MIN(MAX(encoder->field_5960[frame], encoder->min_lag), encoder->max_lag - 1);
	search->type = (word)encoder->field_5970[frame];
	search->field_3c8 = encoder->field_5810[frame];
	search->field_3c4 = encoder->field_5814[frame];
	search->field_28 = encoder->field_5804[frame];
	offset = (short)((superframe * frames + frame) * samples);
	search->input = encoder->field_4760 + offset;
	search->output = encoder->output + offset;
	InitializePacket(search->packet);
	search->mode_bits = encoder->mode_bits;
	if (frame == 0)
	{
		search->field_3bc = encoder->field_5998[0].field_ddc;
		search->field_3c0 = encoder->field_5998[0].field_d9c;
		load_encode_memory(encoder->field_5998, search);
	}
	else
	{
		search->field_3bc = encoder->field_5814[frame - 1];
		search->field_3c0 = encoder->field_5810[frame - 1];
	}
}

HRESULT prvExEBlockControlFrame(const s_wmav_mode_choice *choice, const s_wmav_search *from, s_wmav_search **searches, short index)
{
	if (prvCopyEncodeStatus(from, searches[index]))
		return WMAV_FAIL;
	searches[index]->field_2d20 = 0;
	searches[index]->field_2d24 = 0;
	prvLoadModeDependentParams(searches[index], (short)choice->modes[index]);
	return WMAV_OK;
}

HRESULT prvExcitationEncoding(s_wmav_encoder *encoder, int superframe)
{
	int started = encoder->field_4624;
	s_wmav_search *state = encoder->field_7150;
	s_wmav_search *searches[3];
	s_wmav_search *search;
	s_wmav_mode_choice *choice;
	int more;
	word count;
	short i, k;
	word winner;
	HRESULT result;

	if (encoder->samples_per_second == 8000)
		for (k = 0; k < 3; k++)
			searches[k] = &state[k + 1];
	else
		searches[0] = searches[1] = searches[2] = state;
	encoder->field_327c = 0;
	InitializePacket(encoder->field_3280);
	if (prvInsertLspBits(encoder))
		return WMAV_FAIL;
	count = encoder->field_10;
	for (i = 0; i < count; i++)
	{
		prvExEBlockTransferStatus(encoder, state, superframe, i);
		prvDetermineModeList(encoder, superframe, i);
		choice = &encoder->mode_choices[i];
		k = 0;
		do
		{
			result = prvExEBlockControlFrame(choice, state, searches, k);
			if (result)
				return result;
			result = prvExEBlockGenResIntLsp(searches[k]);
			if (result)
				return result;
			prvExEBlockModResidual(searches[k]);
			prvExEBlockFindPeak(searches[k]);
			result = prvExEBlockGenWeightedTarget(searches[k]);
			if (result)
				return result;
			result = prvExEBlockHypProcess(searches[k]);
			if (result)
				return result;
			more = prvContinueTesting(encoder, k, searches, choice);
			k++;
		} while (more == 1);
		winner = prvSelectWinner(encoder, searches, choice);
		search = searches[winner];
		if (i < count - 1)
			for (k = i + 1; k < count; k++)
				encoder->field_4710[k] -= encoder->mode_bits[encoder->mode_choices[i].modes[winner]].bits;
		if (started == 0)
			prvGhostPostFilterEncoder(encoder, search);
		encoder->field_5974 = search->type;
		started = 1;
		if (search->field_1468 == 0)
			encoder->field_595c = 0.0f;
		else if (search->field_1468 == 2)
			encoder->field_595c = search->pitches[search->field_1474];
		else
			encoder->field_595c = search->pitch;
		prvExEBlockSynthSpch(encoder->field_2c, encoder->field_5998, encoder->real_fft, encoder->complex_fft, search, &encoder->field_7180,
			encoder->field_7170, encoder->field_7176, encoder->field_7174, encoder->field_7178, encoder->field_716c, encoder->field_7164,
			encoder->field_7168, encoder->field_716e, encoder->field_717c);
		prvUpdatePRNGSeed(&search->seed);
		prvCombinePackets(encoder->field_3280, search->packet, encoder->field_3280);
		if (i != count - 1)
			prvShiftEncodeStatus(search, state);
	}
	if (encoder->field_4624 == 0)
		prvExEOLASpeechAndMusicOutputs(encoder, superframe);
	prvInsertBits(encoder->field_3280, encoder->field_460c, 0, encoder->field_60);
	encoder->field_460c += encoder->field_60;
	encoder->field_327c = encoder->field_460c - encoder->field_4608;
	prvSaveEncodeMem(search, encoder->field_5998);
	encoder->field_4624 = 1;
	return WMAV_OK;
}
