// Speech codec "wmav": which modes are tried for a frame, when to stop, and which one wins.
// @flags /O1 /Oi
#include "wmav_lib.h"

double fabs(double);
#pragma intrinsic(fabs)

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define CHANGE(a, b) (fabs((a) - (b)) / MAX(a, b))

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
	s_wmav_bits *bits = encoder->mode_bits;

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
						if (most < searches[i]->field_198c)
						{
							most = searches[i]->field_198c;
							best = i;
						}
						if (searches[i]->field_198c > encoder->field_472c && (int)bits[choice->modes[i]].bits < least)
						{
							cheapest = i;
							least = (short)bits[choice->modes[i]].bits;
						}
					}
				}
				if (searches[cheapest]->field_198c <= encoder->field_472c)
					result = best;
				else
					result = cheapest;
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
	int best, i, k, wide, changed, wanted, part;     // best: first the class of the frame, then the richest mode it may use
	s_wmav_bits *bits;
	word picks[3];
	word count;
	s_wmav_sub_pcp *sub;
	float level, enough, enough_high;
	const s_mode_row *table;

	bits = encoder->mode_bits;
	for (i = 0; i < 3; i++)
		encoder->mode_choices[frame].tested[i] = 0;
	if (encoder->samples_per_second != 8000)
		return;
	if (encoder->bytes_per_second != 500 && encoder->bytes_per_second != 625)
		return;
	best = encoder->field_5970[frame];
	switch (best)
	{
	case 0:
	case 1:
		return;
	case 2:
	case 3:
		part = (encoder->superframes[superframe].field_4 / encoder->field_e + frame) * encoder->field_14;
		sub = &encoder->sub_pcp[part];
		level = (MAX(sub[0].energy, sub[1].energy) - encoder->pcp.noise_level) / (encoder->pcp.speech_level - encoder->pcp.noise_level);
		if (encoder->bytes_per_second == 625)
		{
			table = best == 2 ? data_430f40 : data_430fd0;
			enough = 10.0f;
			enough_high = 12.0f;
			wide = 1;
		}
		else
		{
			table = best == 2 ? data_431060 : data_4310f0;
			enough = 8.0f;
			wide = 0;
			enough_high = 10.0f;
		}
		if (level < 0.5f)
		{
			if (best == 2)
			{
				encoder->mode_choices[frame].count = 1;
				encoder->mode_choices[frame].modes[0] = 3;
				best = 3;
			}
			else
			{
				encoder->mode_choices[frame].count = 2;
				encoder->mode_choices[frame].modes[0] = 3;
				encoder->mode_choices[frame].modes[1] = 5;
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
			encoder->mode_choices[frame].count = table[best].count;
			encoder->mode_choices[frame].modes[0] = table[best].modes[0];
			encoder->mode_choices[frame].modes[1] = table[best].modes[1];
			encoder->mode_choices[frame].modes[2] = table[best].modes[2];
			encoder->field_472c = enough;
		}
		else
		{
			wanted = encoder->field_470c[frame];
			if (encoder->field_4708[frame] >= bits[13].bits)
				wanted = encoder->field_4708[frame];
			else if (encoder->field_4708[frame] >= bits[10].bits)
				wanted = (int)((encoder->field_4708[frame] - encoder->field_470c[frame]) * 0.8f + encoder->field_470c[frame]);
			else if (encoder->field_4708[frame] >= bits[7].bits)
				wanted = (int)((encoder->field_4708[frame] - encoder->field_470c[frame]) * 0.5f + encoder->field_470c[frame]);
			changed = 0;
			if (encoder->field_5974 == 2 || encoder->field_5974 == 3)
			{
				if (CHANGE(encoder->field_595c, encoder->field_5960[frame]) > 0.1f
					|| CHANGE(encoder->field_595c, encoder->sub_pcp[part].pitch) > 0.1f
					|| CHANGE(encoder->sub_pcp[part].pitch, encoder->sub_pcp[part + 1].pitch) > 0.1f)
				{
					changed = 1;
					if (!wide)
						wanted = encoder->field_4708[frame];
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
			encoder->mode_choices[frame].count = table[best].count;
			encoder->mode_choices[frame].modes[0] = table[best].modes[0];
			encoder->mode_choices[frame].modes[1] = table[best].modes[1];
			encoder->mode_choices[frame].modes[2] = table[best].modes[2];
			encoder->field_472c = enough_high;
		}
		if (encoder->field_4730 == 1)
		{
			count = 0;
			for (i = 0; i < 3; i++)
				picks[i] = 9999;
			for (k = 0; k < encoder->mode_choices[frame].count; k++)
			{
				if (bits[encoder->mode_choices[frame].modes[k]].bits <= (dword)encoder->field_4710[frame])
					picks[count++] = encoder->mode_choices[frame].modes[k];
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
				encoder->mode_choices[frame].count = 1;
				encoder->mode_choices[frame].modes[0] = best;
			}
			else
			{
				encoder->mode_choices[frame].count = count;
				encoder->mode_choices[frame].modes[0] = picks[0];
				encoder->mode_choices[frame].modes[1] = picks[1];
				encoder->mode_choices[frame].modes[2] = picks[2];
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
			encoder->mode_choices[frame].count = 1;
			encoder->mode_choices[frame].modes[0] = best;
		}
		break;
	}
}
