// Speech codec "wmav": which modes are tried for a frame, when to stop, and which one wins.
// @flags /O1 /Oi
#include "wmav_lib.h"

double fabs(double);
void *memset(void *, int, unsigned int);
#pragma intrinsic(fabs, memset)

#define MAX(a, b) ((a) > (b) ? (a) : (b))

typedef struct { word count; word modes[3]; } s_mode_row;

extern const s_mode_row data_430f40[18];  // 625 bytes a second: voiced, transition; by the richest mode allowed
extern const s_mode_row data_430fd0[18];
extern const s_mode_row data_431060[18];  // 500 bytes a second
extern const s_mode_row data_4310f0[18];

word prvSelectWinner(s_wmav_encoder *encoder, s_wmav_search **searches, s_wmav_mode_choice *choice)
{
	short i;
	short tested = 0;
	short last = 0;
	short result, best, cheapest;
	short least;
	float most;
	float *ratio;

	for (i = 0; i < choice->count; i++)
	{
		if (choice->tested[i])
		{
			tested++;
			last = i;
		}
	}
	result = last;
	if (encoder->samples_per_second == 8000)
	{
		if (encoder->bytes_per_second == 1000)
			result = tested == 1 ? last : 0;
		if (encoder->bytes_per_second == 500 || encoder->bytes_per_second == 625)
		{
			if (tested == 1)
				result = last;
			else
			{
				best = last;
				cheapest = last;
				most = searches[last]->field_198c;
				least = 0x7fff;
				for (i = 0; i < choice->count; i++)
				{
					if (choice->tested[i])
					{
						ratio = &searches[i]->field_198c;
						if (most < *ratio)
						{
							most = *ratio;
							best = i;
						}
						if (*ratio > encoder->field_472c && (int)encoder->mode_bits[choice->modes[i]].bits < least)
						{
							least = (short)encoder->mode_bits[choice->modes[i]].bits;
							cheapest = i;
						}
					}
				}
				if (searches[cheapest]->field_198c > encoder->field_472c)
					result = cheapest;
				else
					result = best;
			}
		}
	}
	return result;
}

int prvContinueTesting(s_wmav_encoder *encoder, word tried, s_wmav_search **searches, s_wmav_mode_choice *choice)
{
	choice->tested[tried] = 1;
	if (encoder->samples_per_second == 8000 && encoder->bytes_per_second == 1000 && tried == 0 && choice->count == 2)
	{
		if (searches[0]->field_198c > encoder->field_472c)
			choice->count = 1;
	}
	{
		int more = 0;

		if (tried != choice->count - 1)
			more = 1;
		return more;
	}
}

void prvDetermineModeList(s_wmav_encoder *encoder, int superframe, short frame)
{
	s_wmav_bits *bits = encoder->mode_bits;
	s_wmav_mode_choice *choice = &encoder->mode_choices[frame];
	const s_mode_row *table;
	s_wmav_sub_pcp *sub;
	word picks[3];
	word count;
	float level, enough, enough_high;
	int type, best, i, k, wide, changed, wanted, most;

	memset(choice->tested, 0, sizeof(choice->tested));
	if (encoder->samples_per_second != 8000)
		return;
	if (encoder->bytes_per_second != 500 && encoder->bytes_per_second != 625)
		return;
	type = encoder->field_5970[frame];
	switch (type)
	{
	case 0:
	case 1:
		break;
	case 2:
	case 3:
		sub = &encoder->sub_pcp[(encoder->superframes[superframe].field_4 / encoder->field_e + frame) * encoder->field_14];
		level = (MAX(sub[0].energy, sub[1].energy) - encoder->pcp.noise_level) / (encoder->pcp.speech_level - encoder->pcp.noise_level);
		if (encoder->bytes_per_second == 625)
		{
			table = data_430f40;
			if (type != 2)
				table = data_430fd0;
			enough = 10.0f;
			enough_high = 12.0f;
			wide = 1;
		}
		else
		{
			table = data_431060;
			if (type != 2)
				table = data_4310f0;
			enough = 8.0f;
			wide = 0;
			enough_high = 10.0f;
		}
		if (level < 0.5f)
		{
			if (type == 2)
			{
				choice->count = 1;
				choice->modes[0] = 3;
				best = 3;
			}
			else
			{
				choice->count = 2;
				choice->modes[0] = 3;
				choice->modes[1] = 5;
				best = 5;
			}
			encoder->field_472c = 6.0f;
		}
		else if (level < 0.7f)
		{
			best = 0;
			for (i = 0; i < 18; i++)
			{
				if (table[i].count != 0)
				{
					if (encoder->field_470c[frame] < bits[i].bits)
						break;
					best = i;
				}
			}
			if (best < 3)
				best = 3;
			choice->count = table[best].count;
			choice->modes[0] = table[best].modes[0];
			choice->modes[1] = table[best].modes[1];
			choice->modes[2] = table[best].modes[2];
			encoder->field_472c = enough;
		}
		else
		{
			wanted = encoder->field_470c[frame];
			most = encoder->field_4708[frame];
			if ((dword)most >= bits[13].bits)
				wanted = most;
			else if ((dword)most >= bits[10].bits)
				wanted = (int)((most - encoder->field_470c[frame]) * 0.8f + encoder->field_470c[frame]);
			else if ((dword)most >= bits[7].bits)
				wanted = (int)((most - encoder->field_470c[frame]) * 0.5f + encoder->field_470c[frame]);
			changed = 0;
			if (encoder->field_5974 == 2 || encoder->field_5974 == 3)
			{
				if (fabs(encoder->field_595c - encoder->field_5960[frame]) / MAX(encoder->field_595c, encoder->field_5960[frame]) > 0.1f
					|| fabs(encoder->field_595c - sub[0].pitch) / MAX(encoder->field_595c, sub[0].pitch) > 0.1f
					|| fabs(sub[0].pitch - sub[1].pitch) / MAX(sub[0].pitch, sub[1].pitch) > 0.1f)
				{
					changed = 1;
					if (!wide)
						wanted = most;
				}
			}
			best = 0;
			for (i = 0; i < 18; i++)
			{
				if (table[i].count != 0)
				{
					if (wanted < (int)bits[i].bits)
						break;
					best = i;
				}
			}
			if (best < 3)
				best = 3;
			if (changed == 1 && wide)
			{
				if (best < 10 && bits[10].bits < (dword)encoder->field_4710[frame])
					best = 10;
				else if (best < 8 && bits[8].bits < (dword)encoder->field_4710[frame])
					best = 8;
				else if (best < 7 && bits[7].bits < (dword)encoder->field_4710[frame])
					best = 7;
				else if (best < 5 && bits[5].bits < (dword)encoder->field_4710[frame])
					best = 5;
			}
			choice->count = table[best].count;
			choice->modes[0] = table[best].modes[0];
			choice->modes[1] = table[best].modes[1];
			choice->modes[2] = table[best].modes[2];
			encoder->field_472c = enough_high;
		}
		if (encoder->field_4730 == 1)
		{
			count = 0;
			for (i = 0; i < 3; i++)
				picks[i] = 9999;
			for (k = 0; k < choice->count; k++)
			{
				if (bits[choice->modes[k]].bits <= (dword)encoder->field_4710[frame])
					picks[count++] = choice->modes[k];
			}
			if (count == 0)
			{
				best = 0;
				for (i = 0; i < 18; i++)
				{
					if (table[i].count != 0)
					{
						if ((dword)encoder->field_4710[frame] < bits[i].bits)
							break;
						best = i;
					}
				}
				choice->count = 1;
				choice->modes[0] = best;
			}
			else
			{
				choice->count = count;
				choice->modes[0] = picks[0];
				choice->modes[1] = picks[1];
				choice->modes[2] = picks[2];
			}
		}
		else if (bits[best].bits > (dword)encoder->field_4710[frame])
		{
			best = 0;
			for (i = 0; i < 18; i++)
			{
				if (table[i].count != 0)
				{
					if ((dword)encoder->field_4710[frame] < bits[i].bits)
						break;
					best = i;
				}
			}
			choice->count = 1;
			choice->modes[0] = best;
		}
		break;
	}
}
