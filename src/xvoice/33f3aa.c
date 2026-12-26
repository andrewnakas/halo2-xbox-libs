// Speech codec "wmav": setting up and computing the pitch and voicing of a frame, and the rate control: how many bits each
// superframe gets and which speech modes that allows.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memset(void *, int, unsigned int);
double log10(double);
double sqrt(double);
double fabs(double);
float _Stof(const float *a, const float *b, int count);
void dspSmoothEnergy(s_wmav_pcp *pcp, float energy);
float dspZeroCrosCount(const float *samples, int count);
void dspPitchLPF(const float *samples, float *out, int size, int count, dword samples_per_second);
void dspPitchCandidates(const float *samples, float *work, int size, s_wmav_sub_pcp *sub);

typedef struct s_rate_entry         // 0xe8 bytes: modes allowed at one bit rate
{
	dword samples_per_second;
	dword bits_per_second;
	s_wmav_mode_set sets[4];
} s_rate_entry;
extern const s_rate_entry data_419068[7];

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

void prvDeletePCP(s_wmav_pcp *pcp)
{
	if (pcp->energies)
		function_33e157(pcp->energies);
	if (pcp->decimated)
		function_33e157(pcp->decimated);
	if (pcp->filtered)
		function_33e157(pcp->filtered);
	if (pcp->correlation)
		function_33e157(pcp->correlation);
	if (pcp->peaks)
		function_33e157(pcp->peaks);
	if (pcp->field_54)
		function_33e157(pcp->field_54);
}

void prvInitializeSubPCP(s_wmav_sub_pcp *sub, s_wmav_pcp *pcp, dword samples_per_second, short min_lag, int step)
{
	sub->max_lag = (int)(samples_per_second * 0.015 + 0.2);
	sub->min_lag = min_lag;
	sub->step = step;
	sub->values = pcp->correlation;
	sub->peaks = pcp->peaks;
	sub->field_70 = pcp->field_54;
}

HRESULT prvInitializePCP(s_wmav_pcp *pcp, dword samples_per_second, word samples, word parts, int field_8, int filtered_count, dword step, short max_lag)
{
	int i, size;
	float ratio;

	pcp->field_6 = samples;
	pcp->field_4 = parts;
	ratio = (float)pcp->field_4 / pcp->field_6;
	pcp->field_8 = field_8;
	pcp->energies = 0;
	pcp->decimated = 0;
	pcp->filtered = 0;
	pcp->samples_per_second = samples_per_second;
	pcp->field_24 = 0;
	pcp->field_28 = 0;
	pcp->field_2c = 0;
	pcp->last_energy = 30.0f;
	pcp->field_34 = 0.1f;
	pcp->energy_count = (int)(ratio * (samples_per_second * 1.52f) + 0.2f);
	pcp->energies = function_33e14b(pcp->energy_count * sizeof(float));
	if (pcp->energies == 0)
		return WMAV_NO_MEMORY;
	for (i = 0; i < pcp->energy_count; i++)
		pcp->energies[i] = 100.0f;
	pcp->smoothed = 100.0f;
	pcp->filtered_count = filtered_count;
	pcp->minimum = 100.0f;
	pcp->field_40 = 0;
	pcp->energy_index = 0;
	pcp->speech_level = 60.0f;
	pcp->noise_level = 30.0f;
	pcp->decimated = function_33e14b(filtered_count * sizeof(float) / step + 3 * sizeof(float));
	if (pcp->decimated == 0)
		return WMAV_NO_MEMORY;
	pcp->filtered = function_33e14b(pcp->filtered_count * sizeof(float));
	if (pcp->filtered == 0)
		return WMAV_NO_MEMORY;
	for (i = 0; i < pcp->filtered_count; i++)
		pcp->filtered[i] = 0.0f;
	pcp->correlation = 0;
	pcp->peaks = 0;
	pcp->field_54 = 0;
	size = (max_lag + 1) * sizeof(float);
	pcp->correlation = function_33e14b(size);
	if (pcp->correlation == 0)
		return WMAV_NO_MEMORY;
	pcp->peaks = function_33e14b(size);
	if (pcp->peaks == 0)
		return WMAV_NO_MEMORY;
	pcp->field_54 = function_33e14b(size);
	if (pcp->field_54 == 0)
		return WMAV_NO_MEMORY;
	return WMAV_OK;
}

void prvComputePCParameter(s_wmav_pcp *pcp, const float *samples, s_wmav_sub_pcp *sub)
{
	int count = pcp->field_6 / pcp->field_4;
	int i;
	float energy, inverse, mean, sum;

	energy = _Stof(samples, samples, count);
	if (energy < 1e-5f)
		energy = 1e-5f;
	sub->energy = 10.0f * (float)log10(energy);
	inverse = 1.0f / count;
	mean = 1.0f / count * energy;
	sub->field_50 = mean;
	sub->zero_crossings = dspZeroCrosCount(samples, count);
	sum = 0.0f;
	for (i = 0; i < count; i++)
		sum += (float)fabs(samples[i]);
	if (sum < 1e-6f)
		sum = 1e-6f;
	sub->field_58 = (float)sqrt(mean) / (1.0f / count * sum);
	dspPitchLPF(samples, pcp->filtered, pcp->filtered_count, count, pcp->samples_per_second);
	dspPitchCandidates(pcp->filtered, pcp->decimated, pcp->filtered_count, sub);
}

void prvInitSmoothEnergy(s_wmav_pcp *pcp, const float *samples, int parts)
{
	int count = pcp->field_6 / pcp->field_4;
	int offset = 0;
	int i;
	float energy, inverse;

	for (i = 0; i < parts; i++)
	{
		energy = _Stof(&samples[offset], &samples[offset], count);
		offset += count;
		if (energy < 1e-5f)
			energy = 1e-5f;
		inverse = 1.0f / count;
		dspSmoothEnergy(pcp, inverse * energy);
	}
}

HRESULT prvBitRateControl_Initialize(s_wmav_encoder *encoder)
{
	s_wmav_rate_control *control = encoder->rate_control;
	const s_rate_entry *entry = 0;
	int i, parts, mode, other, header;
	dword k;

	if (control == 0)
		return WMAV_FAIL;
	for (k = 0; k < 7; k++)
	{
		if (encoder->samples_per_second == data_419068[k].samples_per_second && encoder->bytes_per_second * 8 == data_419068[k].bits_per_second)
		{
			entry = &data_419068[k];
			break;
		}
	}
	if (entry == 0)
		return WMAV_FAIL;
	for (i = 0; i < 4; i++)
		control->sets[i] = entry->sets[i];
	control->bits_per_part = (int)(((float)encoder->field_e / (encoder->field_14 * encoder->samples_per_second)) * (encoder->bytes_per_second * 8) + 0.2f);
	parts = encoder->field_12 * encoder->field_10 * encoder->field_14;
	header = encoder->header_bits;
	control->field_c = control->bits_per_part * parts;
	control->field_8 = (encoder->field_18 + encoder->field_16 + 1) * (control->bits_per_part * parts - header);
	control->field_10 = (dword)encoder->field_9248 / encoder->field_924c;
	control->bits_per_sample = (1.0f / encoder->samples_per_second) * (encoder->bytes_per_second * 8);
	mode = control->sets[0].modes[control->sets[0].level];
	other = control->sets[1].modes[control->sets[1].level];
	for (i = control->sets[2].level; i > 0; i--)
		if (control->sets[2].modes[i - 1] == mode || control->sets[2].modes[i - 1] == other)
			break;
	control->field_38 = i;
	control->field_3c = mode;
	if (encoder->field_4724)
		control->sets[0].level = control->sets[0].field_4;
	if (encoder->field_4728)
		control->sets[1].level = control->sets[1].field_4;
	return WMAV_OK;
}

HRESULT prvBitRateControl_SetAvgMode(s_wmav_encoder *encoder)
{
	s_wmav_rate_control *control = encoder->rate_control;
	int i;

	for (i = 0; i < 4; i++)
		control->levels[i] = control->average_levels[i] = control->sets[i].level;
	control->music_bits = (int)((dword)encoder->field_9248 * control->bits_per_sample);
	return WMAV_OK;
}

int prvBitRateControl_GetSpeechBits(s_wmav_encoder *encoder, const int *levels, int superframe, int by_frame)
{
	int bits = 0;
	int part_samples = encoder->field_e / encoder->field_14;
	int first = encoder->superframes[superframe].field_4 / part_samples;
	s_wmav_sub_pcp *sub = &encoder->sub_pcp[first];
	s_wmav_rate_control *control = encoder->rate_control;
	const s_wmav_bits *mode_bits = encoder->mode_bits;
	int i, j, type, silent;

	if (by_frame == 0)
	{
		for (i = 0; i < encoder->field_10 * encoder->field_14; i++)
		{
			type = sub[i].type;
			bits += mode_bits[control->sets[type].modes[levels[type]]].bits;
			control->counts[type]++;
			if (type == 0 && encoder->field_4724 && sub->energy < 30.0)
			{
				bits += mode_bits[control->field_3c].bits - mode_bits[control->sets[0].modes[levels[0]]].bits;
				control->field_50++;
				control->counts[0]--;
			}
		}
		bits /= encoder->field_14;
	}
	else
	{
		for (i = 0; i < encoder->field_10; i++)
		{
			type = encoder->field_5970[i];
			bits += mode_bits[control->sets[type].modes[levels[type]]].bits;
			control->counts[type] += encoder->field_14;
			if (type == 0 && encoder->field_4724)
			{
				silent = 1;
				for (j = 0; j < encoder->field_14; j++)
				{
					if (sub[encoder->field_14 * i + j].energy >= 30.0)
					{
						silent = 0;
						break;
					}
				}
				if (silent)
				{
					bits += mode_bits[control->field_3c].bits - mode_bits[control->sets[0].modes[levels[0]]].bits;
					control->field_50 += encoder->field_14;
					control->counts[0] -= encoder->field_14;
				}
			}
		}
	}
	return bits + 1;
}

int prvBitRateControl_AdjustBitRateAndMode(s_wmav_encoder *encoder, int *levels, int first, int last_superframe, int bits, int low, int high)
{
	int best = 0;
	int result = bits;
	int start = bits;
	int last = bits;
	int current = bits;
	const s_wmav_bits *mode_bits = encoder->mode_bits;
	s_wmav_rate_control *control = encoder->rate_control;
	int first_state = 1;
	int state;
	int delta[4];
	int i, mode, total, samples, change, level;

	if (bits < low)
		first_state = 3;
	else if (bits > low)
	{
		first_state = 5;
		best = control->sets[0].modes[levels[0]];
		for (i = 1; i < 4; i++)
		{
			mode = control->sets[i].modes[levels[i]];
			if (best <= mode)
				best = mode;
		}
	}
	total = 0;
	samples = encoder->field_e / encoder->field_14;
	for (i = 0; i < 4; i++)
		total += control->counts[i] * samples;
	if (total == 0)
		total = samples;
	state = first_state;
	while (state != 0)
	{
		switch (state)
		{
		case 0:
			goto done;
		case 1:
			goto done;
		case 2:
			goto done;
		case 3:
			change = 0;
			for (i = 0; i < 4; i++)
			{
				switch (i)
				{
				case 0:
				case 1:
					delta[i] = 0;
					break;
				case 2:
				case 3:
					level = levels[i] + 1;
					if (level < 12 && control->sets[i].modes[level] != -1)
					{
						delta[i] = (mode_bits[control->sets[i].modes[level]].bits - mode_bits[control->sets[i].modes[levels[i]]].bits) / encoder->field_14;
						change += control->counts[i] * delta[i];
					}
					break;
				}
			}
			current += change;
			if (current - last == 0)
			{
				state = 2;
				result = current;
			}
			else if (current > high)
			{
				state = 1;
				result = last;
			}
			else
				state = 7;
			last = current;
			break;
		case 7:
			for (i = 0; i < 4; i++)
			{
				switch (i)
				{
				case 2:
				case 3:
					level = levels[i] + 1;
					if (level < 12 && control->sets[i].modes[level] != -1)
						levels[i] = level;
					break;
				}
			}
			if (current > low)
			{
				state = 1;
				result = current;
			}
			else
				state = 4;
			break;
		case 4:
			change = (int)((float)(current - start) / total * (dword)encoder->field_9248);
			control->music_bits += change;
			current += control->music_count * change;
			if (current <= low && current <= high)
				state = 3;
			else
			{
				state = 1;
				result = current;
				if (result >= high)
					result = high;
			}
			last = current;
			start = current;
			break;
		case 5:
			for (i = 0; i < 4; i++)
			{
				delta[i] = 0;
				mode = control->sets[i].modes[levels[i]];
				if (mode == best)
				{
					level = levels[i] - 1;
					if (level >= 0)
					{
						delta[i] = (mode_bits[control->sets[i].modes[levels[i]]].bits - mode_bits[control->sets[i].modes[level]].bits) / encoder->field_14;
						levels[i] = level;
						current -= control->counts[i] * delta[i];
					}
				}
			}
			best = control->sets[0].modes[levels[0]];
			for (i = 1; i < 4; i++)
				best = control->sets[i].modes[levels[i]];
			if (current < low)
			{
				state = 1;
				result = current;
			}
			else if (best == control->sets[0].modes[0])
			{
				state = 0;
				result = current;
			}
			else if (current - last == 0)
			{
				state = 2;
				result = current;
			}
			else
				state = 6;
			last = current;
			break;
		case 6:
			change = (int)((float)(start - current) / total * (dword)encoder->field_9248);
			control->music_bits -= change;
			current -= control->music_count * change;
			if (current < low)
			{
				state = 1;
				result = current;
			}
			else
				state = 5;
			start = current;
			last = current;
			break;
		default:
			state = 0;
			break;
		}
	}
done:
	return result;
}

void prvShiftPacketStructureInfo(s_wmav_encoder *encoder, int count)
{
	encoder->superframes[-1].type = encoder->superframes[count - 1].type;
	encoder->superframes[-1].field_14 = encoder->superframes[count - 1].field_14;
}

HRESULT prvRealignWMABitstreamBuffer(s_wmav_encoder *encoder, int superframe)
{
	int bytes = (int)((dword)encoder->field_4620 * encoder->rate_control->bits_per_sample) >> 3;
	int left, count, used;

	if (encoder->superframes[superframe].type == 0)
	{
		left = encoder->left_bits + encoder->header_bits + encoder->buffer_bits;
		if (encoder->superframes[superframe - 1].type == 0)
		{
			if (superframe == 0)
				if ((int)((dword)encoder->buffer_bits >> 3) < encoder->field_4628)
					encoder->field_4628 = encoder->buffer_bits >> 3;
		}
		else if (encoder->superframes[superframe - 1].type == 1)
		{
			used = encoder->field_71a0;
			count = (encoder->field_18 + encoder->field_16 + 1) * bytes;
			if (used >= count)
				count++;
			encoder->field_4628 = (left >> 3) - (int)((float)(left >> 3) / count * used);
			encoder->field_4628 = MAX(encoder->field_4628, 0);
			encoder->field_4628 = MIN(encoder->field_4628, encoder->field_462c);
		}
		else
			return WMAV_FAIL;
	}
	return WMAV_OK;
}

int prvBitRateControl_GetExpectBits(s_wmav_encoder *encoder, const int *levels, int first, int last, int by_frame)
{
	int total = 0;
	s_wmav_rate_control *control = encoder->rate_control;
	int i;

	control->music_count = 0;
	memset(control->counts, 0, sizeof(control->counts));
	control->field_50 = 0;
	for (i = first; i < last; i++)
	{
		if (encoder->superframes[i].type == 1)
			total += prvBitRateControl_GetSpeechBits(encoder, levels, i, by_frame);
		else
		{
			total += encoder->rate_control->music_bits;
			control->music_count++;
		}
	}
	return total;
}

HRESULT prvBitRateControl_GetSpeechSuperframeBitsAndMode(s_wmav_encoder *encoder, int superframe, int extra)
{
	s_wmav_rate_control *control = encoder->rate_control;
	int part = encoder->superframes[superframe].field_4 / encoder->field_e * encoder->field_14;
	s_wmav_sub_pcp *sub = &encoder->sub_pcp[part];
	const s_wmav_bits *mode_bits = encoder->mode_bits;
	dword modes[3], low_modes[3];
	int i, j, type, silent, base, wanted, lowest;

	for (i = 0; i < encoder->field_10; i++)
	{
		type = encoder->field_5970[i];
		modes[i] = control->sets[type].modes[control->levels[type]];
		low_modes[i] = control->sets[type].modes[control->average_levels[type]];
		if (type == 0 && encoder->field_4724)
		{
			silent = 1;
			for (j = 0; j < encoder->field_14; j++)
			{
				if (sub[encoder->field_14 * i + j].energy >= 30.0)
				{
					silent = 0;
					break;
				}
			}
			if (silent)
				modes[i] = low_modes[i] = control->field_3c;
		}
		encoder->field_470c[i] = mode_bits[modes[i]].bits;
		encoder->field_4708[i] = encoder->field_14 * extra + mode_bits[low_modes[i]].bits;
	}
	if (encoder->samples_per_second == 8000 && (encoder->bytes_per_second == 500 || encoder->bytes_per_second == 625))
	{
		for (i = 0; i < encoder->field_10; i++)
		{
			switch (encoder->field_5970[i])
			{
			case 0:
			case 1:
				break;
			case 3:
				part = encoder->field_14 * i;
				if (encoder->bytes_per_second == 625)
				{
					if (encoder->field_470c[i] < mode_bits[12].bits && encoder->field_4708[i] >= mode_bits[12].bits)
						modes[i] = 12;
				}
				else if (encoder->sub_pcp[part].energy > (encoder->pcp.noise_level * 0.2) + encoder->pcp.speech_level * 0.8)
				{
					if (encoder->field_470c[i] < mode_bits[12].bits && encoder->field_4708[i] >= mode_bits[12].bits)
						modes[i] = 12;
				}
				else if (encoder->sub_pcp[part].energy > (encoder->pcp.noise_level * 0.4) + encoder->pcp.speech_level * 0.6)
				{
					if (encoder->field_470c[i] < mode_bits[7].bits && encoder->field_4708[i] >= mode_bits[7].bits)
						modes[i] = 7;
				}
				break;
			case 2:
				if (encoder->field_470c[i] >= mode_bits[7].bits && encoder->field_4708[i] >= mode_bits[12].bits)
					modes[i] = 12;
				break;
			default:
				return 0x80010004;
			}
			encoder->mode_choices[i].count = 1;
			encoder->mode_choices[i].modes[0] = (word)modes[i];
		}
	}
	else if (encoder->samples_per_second == 8000 && encoder->bytes_per_second == 1000)
	{
		for (i = 0; i < encoder->field_10; i++)
		{
			encoder->mode_choices[i].count = 1;
			encoder->mode_choices[i].modes[0] = (word)modes[i];
			if (encoder->field_5970[i] == 2 || encoder->field_5970[i] == 3)
			{
				if (modes[i] == 10 && encoder->field_4708[i] >= mode_bits[13].bits)
				{
					encoder->mode_choices[i].count = 2;
					encoder->mode_choices[i].modes[1] = 13;
				}
				if (modes[i] == 13 && encoder->field_4708[i] >= mode_bits[15].bits)
				{
					encoder->mode_choices[i].count = 2;
					encoder->mode_choices[i].modes[1] = 15;
				}
				if (modes[i] == 15 && encoder->field_4708[i] >= mode_bits[16].bits)
				{
					encoder->mode_choices[i].count = 2;
					encoder->mode_choices[i].modes[1] = 16;
				}
			}
		}
	}
	else if (encoder->samples_per_second == 11025 && encoder->bytes_per_second == 1250)
	{
		for (i = 0; i < encoder->field_10; i++)
		{
			switch (encoder->field_5970[i])
			{
			case 0:
			case 1:
				break;
			case 3:
				if (modes[i] < 23 && encoder->field_4708[i] >= mode_bits[23].bits)
					modes[i] = 23;
				else if (modes[i] < 20 && encoder->field_4708[i] >= mode_bits[20].bits)
					modes[i] = 20;
				break;
			case 2:
				if (modes[i] < 20 && encoder->field_4708[i] >= mode_bits[20].bits)
					modes[i] = 20;
				break;
			default:
				return 0x80010004;
			}
			encoder->mode_choices[i].count = 1;
			encoder->mode_choices[i].modes[0] = (word)modes[i];
		}
	}
	else if (encoder->samples_per_second == 16000 && encoder->bytes_per_second == 1500)
	{
		for (i = 0; i < encoder->field_10; i++)
		{
			switch (encoder->field_5970[i])
			{
			case 0:
			case 1:
				break;
			case 2:
			case 3:
				if (modes[i] < 29 && encoder->field_4708[i] >= mode_bits[29].bits)
					modes[i] = 29;
				else if (modes[i] < 28 && encoder->field_4708[i] >= mode_bits[28].bits)
					modes[i] = 28;
				break;
			default:
				return 0x80010004;
			}
			encoder->mode_choices[i].count = 1;
			encoder->mode_choices[i].modes[0] = (word)modes[i];
		}
	}
	else if (encoder->samples_per_second == 16000 && encoder->bytes_per_second == 2000)
	{
		for (i = 0; i < encoder->field_10; i++)
		{
			switch (encoder->field_5970[i])
			{
			case 0:
			case 1:
				break;
			case 3:
				if (modes[i] < 31 && encoder->field_4708[i] >= mode_bits[31].bits)
					modes[i] = 31;
				else if (modes[i] < 28 && encoder->field_4708[i] >= mode_bits[28].bits)
					modes[i] = 28;
				break;
			case 2:
				if (modes[i] < 28 && encoder->field_4708[i] >= mode_bits[28].bits)
					modes[i] = 28;
				break;
			default:
				return 0x80010004;
			}
			encoder->mode_choices[i].count = 1;
			encoder->mode_choices[i].modes[0] = (word)modes[i];
		}
	}
	else if (encoder->samples_per_second == 22050 && encoder->bytes_per_second == 2500)
	{
		for (i = 0; i < encoder->field_10; i++)
		{
			switch (encoder->field_5970[i])
			{
			case 0:
			case 1:
				break;
			case 3:
				if (modes[i] < 39 && encoder->field_4708[i] >= mode_bits[39].bits)
					modes[i] = 39;
				else if (modes[i] < 36 && encoder->field_4708[i] >= mode_bits[36].bits)
					modes[i] = 36;
				break;
			case 2:
				if (modes[i] < 36 && encoder->field_4708[i] >= mode_bits[36].bits)
					modes[i] = 36;
				break;
			default:
				return 0x80010004;
			}
			encoder->mode_choices[i].count = 1;
			encoder->mode_choices[i].modes[0] = (word)modes[i];
		}
	}
	else
		return 0x80010004;

	for (i = encoder->field_10 - 1; i >= 0; i--)
	{
		modes[i] = encoder->field_470c[i];
		low_modes[i] = encoder->field_4708[i];
		if (i < encoder->field_10 - 1)
		{
			modes[i] += modes[i + 1];
			low_modes[i] += low_modes[i + 1];
		}
	}
	base = encoder->left_bits + encoder->buffer_bits;
	wanted = prvBitRateControl_GetExpectBits(encoder, control->levels, superframe + 1, encoder->field_4618, 0) + base;
	lowest = prvBitRateControl_GetExpectBits(encoder, control->average_levels, superframe + 1, encoder->field_4618, 0) + base;
	lowest = low_modes[0] - wanted + lowest;
	encoder->field_4710[encoder->field_10 - 1] = lowest;
	for (i = encoder->field_10 - 2; i >= 0; i--)
		encoder->field_4710[i] = lowest - modes[i + 1];
	return WMAV_OK;
}
