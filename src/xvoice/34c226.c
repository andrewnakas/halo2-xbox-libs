// Speech codec "wmav": bending the residual of a frame until its pitch follows a straight line, and the bits of a packet.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memcpy(void *, const void *, unsigned int);
#pragma intrinsic(memcpy)

void float_clear_WMSP(float *values, word count);
void float_copy_WMSP(const float *from, float *to, word count);
double absv(double value);
void prvLibIirFilter(float *out, const float *in, const float *filter, float *history, short count, short order, short load, short save);
void prvComputeEnergyContour(const float *in, float *out, word count, const s_shift_limits *limits);
void prvComputeDelayContour(float *lags, float from, float to, word count, const s_shift_limits *limits);
void prvUpdateResidualModifier(word type, float gain, float *pitch, float *shift, short *direction, short *start, short min_lag, short max_lag,
	const s_shift_limits *limits);
void prvComputeModifiedTarget(float *out, const float *in, const s_shift_limits *limits);
void prvWarpResidual(float *out, float *shift, float gain, const float *target, const float *residual, short part, short *start, float pitch,
	const float *energy, int bend, const s_shift_limits *limits);

void prvExEBlockModResidual(s_wmav_search *search)
{
	float energy[320];
	float saved[160];
	float target[170];
	float out[90];
	s_shift_limits limits;
	float pitch, difference, scale;
	float *at;
	word type;
	word half;
	short offset;
	short i;

	float_clear_WMSP(out, 90);
	limits.samples = search->field_8;
	half = limits.samples >> 1;
	limits.half = half;
	limits.ahead = limits.samples >> 4;
	scale = limits.samples * 0.00625f;
	limits.field_6 = (word)(2.0f * scale);
	limits.field_8 = (word)(4.0f * scale);
	limits.field_a = (word)(3.0f * scale);
	limits.field_c = (word)scale;
	limits.field_e = (word)(15.0f * scale);
	limits.field_10 = (word)(30.0f * scale);
	limits.field_18 = 0.2963f;
	limits.field_12 = (word)(10.0f * scale);
	limits.field_14 = (word)(20.0f * scale);
	float_copy_WMSP(search->field_a8, saved, 160);
	type = search->type;
	pitch = search->field_1c;
	prvUpdateResidualModifier(type, search->field_2c, &search->pitch, &search->field_a0, (short *)&search->field_a4, (short *)&search->field_a6,
		(word)search->min_lag, (word)search->max_lag, &limits);
	at = &search->pitch;
	difference = (float)absv(*at - pitch);
	if (search->field_18 == 1 || search->field_18 == 0 || (float)(difference / ((pitch + search->pitch) * 0.5f)) > 0.1f)
		pitch = search->pitch;
	search->field_144c[0] = (word)(*at * 0.25f + pitch * 0.75f + 0.5f);
	search->field_144c[1] = (word)(*at * 0.75f + pitch * 0.25f + 0.5f);
	if (type != 0 && type != 1)
	{
		prvComputeDelayContour(search->field_2d3c, pitch, search->pitch, search->field_8, &limits);
		if (search->field_1988 != 0 && search->field_8 + 160 <= 320)
			prvComputeEnergyContour(search->field_1478, energy, (word)(search->field_8 + 160), &limits);
		offset = 0;
		for (i = 0; i < 2; i++)
		{
			if ((short)search->field_a6 <= 90)
				float_copy_WMSP(search->field_38, out, search->field_a6);
			if (search->field_1988 != 0)
				prvComputeModifiedTarget(&target[offset], &search->field_2d3c[offset], &limits);
			prvWarpResidual(out, &search->field_a0, search->field_2c, &target[offset], &search->field_15b8[offset], i, (short *)&search->field_a6,
				search->field_144c[i], &energy[80 + offset], search->field_1988, &limits);
			if (half + offset <= 170)
				float_copy_WMSP(out, &target[offset], limits.half);
			if ((short)search->field_a6 <= 10)
				float_copy_WMSP(&out[half], search->field_38, search->field_a6);
			offset += limits.half;
		}
	}
	else
	{
		if (search->field_8 <= 170)
			float_copy_WMSP(search->field_15b8, target, search->field_8);
		float_clear_WMSP(search->field_2d3c, search->field_8);
	}
	if (search->field_8 <= 160)
		float_copy_WMSP(target, search->field_dbc, search->field_8);
	offset = 0;
	for (i = 0; i < search->field_1474; i++)
	{
		prvLibIirFilter(&search->field_2fe4[search->order + offset], &search->field_dbc[offset], search->field_103c[i], search->field_60,
			search->field_1978[i], search->order, 1, 1);
		offset += search->field_1978[i];
	}
}

void InitializePacket(s_wmav_packet *packet)
{
	packet->bits = 0;
	packet->read = 0;
}

void InsertBits(s_wmav_packet *packet, const short *values, short low, short high, short count)
{
	short range = high - low + 1;
	short power = 1;
	short width = 0;
	short i;

	while (power < range)
	{
		power += power;
		width++;
	}
	for (i = 0; i < count; i++)
	{
		prvInsertBits(packet->data, packet->bits, values[i] - low, width);
		packet->bits += width;
	}
}

void CopyPacket(const s_wmav_packet *from, s_wmav_packet *to)
{
	const int *bits = &from->bits;
	int size;

	to->bits = *bits;
	to->read = from->read;
	size = *bits / 8 + 1;
	if (size > 0x1388)
		size = 0x1388;
	memcpy(to->data, from->data, size);
}

// a packet and behind it the bits of another one
int prvCombinePackets(const s_wmav_packet *first, const s_wmav_packet *second, s_wmav_packet *out)
{
	short index, from;
	short bit, from_bit;
	short value;
	int count;
	short i;
	byte *at;

	out->read = 0;
	CopyPacket(first, out);
	index = out->bits / 8;
	bit = 7 - out->bits % 8;
	from = second->read / 8;
	from_bit = 7 - second->read % 8;
	value = second->data[from];
	count = second->bits;
	at = &out->data[index];
	*at &= 0xff << (bit + 1);
	for (i = 0; i < count; i++)
	{
		if ((short)(((1 << from_bit) & value) >> from_bit))
			*at |= (byte)1 << bit;
		bit--;
		from_bit--;
		if (bit == -1)
		{
			index++;
			bit = 7;
			if (index == 0x1388)
				break;
			at = &out->data[index];
			*at = 0;
		}
		if (from_bit == -1)
		{
			from++;
			from_bit = 7;
			value = second->data[from];
		}
		out->bits++;
	}
	return out->bits;
}
