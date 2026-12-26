// The sound library: its memory, the formats of voices, the default 3-D functions (distance, angles, cone, volumes, doppler),
// the program of the effects processor, and the first half of the processor object: voices, timers, interrupts.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	double sqrt(double);
	double log10(double);
	double fabs(double);
}

long __stdcall function_379d4b(float value);
long __stdcall function_379d54(float factor);
long __stdcall function_3801df(float factor);
float __stdcall function_380168(s_vector *vector);

// ---- memory

extern dword &data_3871c4;   // bytes taken from the pool
extern dword &data_3871c0;   // bytes of contiguous memory

enum { pool_block = 0x6c6f6f70, heap_block = 0x706f6c73 };

void *__stdcall function_37d88c(dword tag, dword size, long zero)
{
	void *block = ExAllocatePoolWithTag(size, tag);
	if (block)
	{
		dword allocated = ExQueryPoolBlockSize(block);
		data_3871c4 += allocated;
		if (zero)
			memset(block, 0, allocated);
	}
	return block;
}

void __stdcall function_37d8d3(void *block)
{
	data_3871c4 -= ExQueryPoolBlockSize(block);
	ExFreePool(block);
}

void *__stdcall function_37d8eb(dword size, dword alignment, dword protection, long zero)
{
	void *block = MmAllocateContiguousMemoryEx(size, 0, 0xffffffff, alignment, protection);
	if (block)
	{
		dword allocated = MmQueryAllocationSize(block);
		data_3871c0 += allocated;
		if (zero)
			memset(block, 0, allocated);
	}
	return block;
}

void __stdcall function_37d93a(void *block)
{
	data_3871c0 -= MmQueryAllocationSize(block);
	MmFreeContiguousMemory(block);
}

// from the heap in the processor's pages if there is room, else from the pool with a mark in front
void *__stdcall function_37d952(dword tag, dword size, long zero)
{
	void *block;
	if (data_38710c)
	{
		block = data_38710c->function_3805a7(size);
		if (block && zero)
			memset(block, 0, size);
	}
	else
		block = 0;
	if (!block)
	{
		dword *mark = (dword *)function_37d88c(tag, size + 4, zero);
		block = mark;
		if (mark)
		{
			*mark = pool_block;
			block = mark + 1;
		}
	}
	return block;
}

void __stdcall function_37d9ba(void *block)
{
	dword *mark = (dword *)block - 1;
	if (*mark == pool_block)
		function_37d8d3(mark);
	else if (*mark == heap_block)
	{
		if (data_38710c)
			data_38710c->function_3807c4(block);
	}
}

// ---- formats

void __stdcall function_37d9ee(s_voice_format *out, const s_wave_format *format)
{
	out->tag = 1;
	out->channels = (byte)format->channels;
	out->bits = (byte)format->bits;
	out->rate = format->rate;
	out->field_8 = (byte)format->block_size;
}

void __stdcall function_37da17(s_voice_format *out, const s_wave_format *format)
{
	out->tag = 0x69;
	out->channels = (byte)format->channels;
	out->bits = 4;
	out->rate = format->rate;
	out->field_8 = (byte)format->block_size;
}

struct s_guid { dword data[4]; };
struct s_wave_format_extensible { s_wave_format format; s_guid kind; };
extern const s_guid data_3857a8;   // plain samples
extern const s_guid data_385798;   // compressed

inline long same(const s_guid *a, const s_guid *b) { return !memcmp(a, b, sizeof(s_guid)); }

dword __stdcall function_37da3e(s_voice_format *out, const s_wave_format *format)
{
	const s_wave_format_extensible *extensible = (const s_wave_format_extensible *)format;
	if (same(&extensible->kind, &data_3857a8))
		function_37d9ee(out, format);
	else if (same(&extensible->kind, &data_385798))
		function_37da17(out, format);
	return format->channel_mask;
}

// returns the channel mask, if the format has one
dword __stdcall function_37da87(s_voice_format *out, const s_wave_format *format)
{
	dword mask = 0;
	switch (format->tag)
	{
	case 0xfffe:
		mask = function_37da3e(out, format);
		break;
	case 0x69:
		function_37da17(out, format);
		break;
	case 1:
		function_37d9ee(out, format);
		break;
	}
	return mask;
}

// @symbol _$E3 0x37daca
// @symbol _$E5 0x37dad5
static s_debug_setup debug_setup;
extern dword data_386ae0, data_386ae4;
dword &data_3871c4 = data_386ae0;
dword &data_3871c0 = data_386ae4;

// ---- 3-D

float __stdcall function_37dae0(const s_vector *vector);

// hundredths of a decibel by which the distance lowers the volume
long __stdcall function_37db07(float factor)
{
	if (factor >= 0.0f)
		return function_379d4b((float)log10(factor + 1.0f) * -2000.0f);
	return 0;
}

long __stdcall function_37db3e(float factor)
{
	if (factor <= 0.0f)
		return -10000;
	if (factor >= 1.0f)
		return 0;
	return function_379d4b((float)log10(factor) * 1000.0f);
}

void __stdcall function_37db87(const s_vector *a, const s_vector *b, s_vector *product)
{
	const s_vector *v = b;
	product->x = b->y * a->z - v->z * a->y;
	product->y = a->x * b->z - b->x * a->z;
	product->z = b->x * a->y - a->x * v->y;
}

// the angle between two directions
void __stdcall function_37dbc4(const s_vector *a, const s_vector *b, float *angle)
{
	s_vector v;
	v.x = a->x - b->x;
	v.y = a->y - b->y;
	v.z = a->z - b->z;
	float difference = function_37dae0(&v);
	v.x = a->x + b->x;
	v.y = b->y + a->y;
	v.z = b->z + a->z;
	float sum = function_37dae0(&v);
	if (sum < difference)
		*angle = (float)(sum / difference * 45.0f) * 4.0f;
	else
		*angle = (90.0f - difference / sum * 45.0f) * 4.0f;
}

// how fast the voice moves away from the listener
void __stdcall function_37dc5a(dword mode, const s_vector *listener, const s_vector *voice, const s_vector *offset, float *speed)
{
	if (mode == 1)
		*speed = voice->z * offset->z + voice->y * offset->y + voice->x * offset->x;
	else
		*speed = (voice->z - listener->z) * offset->z + (voice->y - listener->y) * offset->y + (voice->x - listener->x) * offset->x;
}

struct s_range { float from, to; };
inline float product(float a, float b) { return a * b; }
inline float mix_volatile(const volatile s_range *range, float share) { return share * (range->to - range->from) + range->from; }
inline float between(const s_range *range, float share) { return (range->to - range->from) * share + range->from; }
inline float between_values(float from, float to, float share) { return (to - from) * share + from; }

void __stdcall function_37dca5(float rolloff, float min_distance, float max_distance, const float *points, dword count, float distance, dword mute, long *volume)
{
	if (distance > min_distance)
	{
		if (mute && distance >= max_distance)
			*volume = -10000;
		else
		{
			if (distance > max_distance)
				distance = max_distance;
			if (points && count)
			{
				volatile s_range range;
				volatile float inverse;
				float position = distance - min_distance;
				float step = (max_distance - min_distance) / count;
				float once = 1.0f / step;
				inverse = once;
				dword index = (dword)(once * position);
				if (index >= count)
					index = count - 1;
				if (index == 0)
				{
					range.to = points[0];
					range.from = 1.0f;
				}
				else
				{
					range.from = points[index - 1];
					range.to = points[index];
					position -= index * step;
				}
				*volume = function_379d54(mix_volatile(&range, inverse * position));
				#undef inverse
			}
			else
				*volume = function_37db07((distance / min_distance - 1.0f) * rolloff);
		}
	}
	else
		*volume = 0;
}

void __stdcall function_37ddb6(dword inside, dword outside, long outside_volume, float angle, long *volume)
{
	if (angle <= (float)inside)
		*volume = 0;
	else if (inside < outside && angle >= (float)outside)
		*volume = outside_volume;
	else
	{
		*volume = function_379d4b((angle - (float)inside) * outside_volume / (1 > outside - inside ? 1 : outside - inside));
	}
}

void __stdcall function_37de46(float distance_factor, float doppler_factor, float speed, long *pitch)
{
	float value = distance_factor * doppler_factor * speed;
	if (value == 0.0f)
		*pitch = 0;
	else if (value >= 342.0f)
		*pitch = -32767;
	else if (value <= -342.0f)
		*pitch = 4096;
	else
		*pitch = function_3801df(1.0f - value * (1.0f / 342.0f));
}

void __stdcall function_37debf(dword mode, const s_vector *listener, const s_vector *voice, s_vector *offset, float *distance)
{
	offset->x = voice->x;
	offset->z = voice->z;
	if (mode != 1)
	{
		offset->x -= listener->x;
		offset->z -= listener->z;
	}
	*distance = function_380168(offset);
}

inline float dot(const s_vector *a, const s_vector *b) { return a->x * b->x + a->y * b->y + a->z * b->z; }

inline float dot_2(const s_vector *a, const s_vector *b) { return a->z * b->z + a->y * b->y + a->x * b->x; }
inline float dot_3(const s_vector *a, const s_vector *b) { return a->y * b->y + a->z * b->z + a->x * b->x; }

extern const s_vector data_385804;   // straight ahead
extern const s_vector data_385a48;   // to the right

void __stdcall function_37def9(dword mode, const s_vector *front, const s_vector *top, const s_vector *right, const s_vector *offset, float distance, float *azimuth, float *elevation)
{
	const s_vector *z_axis, *x_axis;
	const s_vector *v = offset;
	if (mode != 1)
	{
		x_axis = right;
		z_axis = front;
	}
	else
	{
		x_axis = &data_385a48;
		z_axis = &data_385804;
	}
	s_vector local;
	local.z = dot(z_axis, v);
	local.x = dot(x_axis, v);
	*elevation = 0.0f;
	if (distance != 0.0f)
	{
		float a = (float)fabs(local.z);
		float b = (float)fabs(local.x);
		if (a > b)
			*azimuth = b / a * 45.0f;
		else if (b == 0.0f)
			*azimuth = 0.0f;
		else
			*azimuth = 90.0f - a / b * 45.0f;
	}
	else
		*azimuth = 0.0f;
	if (local.z < 0.0f)
		*azimuth = 180.0f - *azimuth;
	if (local.x < 0.0f)
		*azimuth = -*azimuth;
}

// how much of the voice comes from the front and from the rear speakers
void __stdcall function_37dfe1(float distance_factor, float rolloff_factor, float azimuth, float elevation, dword surround, long *front, long *rear)
{
	if (surround)
	{
		float scale = distance_factor * rolloff_factor;
		float angle = (float)fabs(azimuth);
		float share = ((angle * (1.0f / 90.0f) - 1.0f + 1.0f) * 0.5f) * 2.0f - 0.5f;
		if (share > 1.0f)
			share = 1.0f;
		else if (share < 0.0f)
			share = 0.0f;
		if (scale < 0.5f)
			share = ((share - 0.5f) * scale + 1.0f) * 0.5f;
		*front = function_37db3e(1.0f - share);
		*rear = function_37db3e(share);
	}
	else
	{
		*front = 0;
		*rear = -10000;
	}
}

struct s_head_filter { byte data[32]; };
extern const s_head_filter data_385a58[];   // two for each three degrees

void __stdcall function_37e098(float azimuth, float elevation, dword surround, const s_head_filter **out)
{
	long angle = function_379d4b((float)fabs(azimuth) + 1.5f) / 3 * 3;
	if (surround && angle > 90)
		angle = 180 - angle;
	if (angle > 180)
		angle = 0;
	long index = (180 - angle) / 3;
	index *= 2;
	if (azimuth >= 0.0f)
	{
		out[0] = &data_385a58[index];
		out[1] = &data_385a58[index + 1];
	}
	else
	{
		out[1] = &data_385a58[index];
		out[0] = &data_385a58[index + 1];
	}
}

void __stdcall function_37e112(float, float, long *volume, long *other)
{
	*volume = 0;
	*other = -10000;
}

extern void *data_3871c8, *data_3871cc, *data_3871d0, *data_3871d4, *data_3871d8, *data_3871dc, *data_3871e0, *data_3871e4, *data_3871e8, *data_3871ec;
extern dword data_3871f0;

void function_37e126()
{
	data_3871c8 = function_37debf;
	data_3871cc = function_37def9;
	data_3871d0 = function_37dbc4;
	data_3871d4 = function_37dc5a;
	data_3871d8 = function_37dca5;
	data_3871dc = function_37ddb6;
	data_3871e0 = function_37dfe1;
	data_3871e4 = function_37e112;
	data_3871e8 = function_37de46;
	data_3871ec = function_37e098;
	data_3871f0 = 2;
}

// ---- the effects processor's program

c_effects::c_effects()
{
	processor = 0;
	image = 0;
	field_14 = 0x1000;
	field_10 = 0;
	changed = 0x8000;
	changed_size = 0;
}

extern byte data_386b38[];

void c_effects::function_37e1b4()
{
	s_effect_image *standard = new s_effect_image;
	image = standard;
	standard->data = data_386b38;
	standard->size = 0x5cc;
	processor = new c_signal_processor(1);
	processor->function_383c74(0x204);
	if (processor)
		processor->function_383d79(0, image->data, image->size);
}

struct s_effect_program        // of the processor's memory from 0x800 on
{
	dword field_0;             // 0x800
	dword field_4;             // 0x804
	dword field_8;             // 0x808
	dword field_c;             // 0x80c
	volatile dword command;    // 0x810
	dword field_14;            // 0x814
	byte code[1];              // 0x818
};
struct s_effect_memory { byte system[0x800]; s_effect_program program; };

// unlocks the image that was copied into the memory of the processor and moves its addresses to where it stands
HRESULT c_effects::function_37e229(byte *)
{
	s_effect_memory *memory = (s_effect_memory *)processor->memory->address;
	s_effects_layout *layout = (s_effects_layout *)&((dword *)memory->program.code)[memory->program.field_c + memory->program.field_4];
	dword size = (layout->count - 1) * sizeof(s_effect_entry) + sizeof(s_effects_layout);
	FREE(description);
	description = (s_effects_layout *)function_37d952(object_tag, size, 1);
	if (!description)
		return 0x8007000e;
	HRESULT result = processor->function_383da1(layout->size);
	if (FAILED(result))
		return result;
	byte *code = memory->program.code;
	byte *table = (byte *)layout + size;
	byte key[8];
	function_383ef2(key);
	result = function_383f1f(key, table, layout->count * 8, table, 0);
	result = HRESULT_FROM_WIN32(result);
	if (FAILED(result))
		return result;
	for (dword i = 0; i < layout->count; i++)
	{
		result = function_383f1f(table + i * 8, code, layout->entries[i].field_4, code, 0);
		result = HRESULT_FROM_WIN32(result);
		if (FAILED(result))
			return result;
		code += layout->entries[i].field_4;
		layout->entries[i].field_0 += image->size - 0x17c6818;
		layout->entries[i].field_10 += 0xfe836000;
		*(dword **)&layout->entries[i].data += 0xffa0be7a - memory->program.field_4;
		layout->entries[i].field_18 += (dword)processor->scratch.address - 0xc000;
	}
	memcpy(description, layout, size);
	memory->program.command = 3;
	while (memory->program.command) {}
	return 0;
}

HRESULT c_effects::function_37e39e(dword index, s_effect_entry **out)
{
	if (index > description->count - 1)
		return 0x88780032;
	*out = &description->entries[index];
	return 0;
}

// tells the program which parameters have changed; without a range: those that were collected
void c_effects::function_37e3c5(dword start, dword size)
{
	if (!size)
	{
		start = changed;
		size = changed_size;
		if (start == 0x8000)
			return;
		if (!size)
			return;
	}
	s_effect_program *program = &((s_effect_memory *)processor->memory->address)->program;
	while (program->command) {}
	program->field_0 = start / 4 - program->field_4 - 0x206;
	program->field_8 = start;
	program->field_c = size / 4;
	program->command = 2;
	changed_size = 0;
	changed = 0x8000;
}

void c_effects::function_37e42a(const s_block *blocks, dword count)
{
	processor->function_383d27(blocks, count, &field_0);
}

void c_effects::function_37e43e(const s_block *blocks, dword count)
{
	processor->function_383d27(blocks, count, &field_4);
}

__forceinline void destroy(c_signal_processor *processor)
{
	processor->function_383c46();
	function_37d9ba(processor);
}

c_effects::~c_effects()
{
	if (processor)
	{
		destroy(processor);
		processor = 0;
	}
	FREE(image);
	FREE(description);
}

HRESULT c_effects::function_37e496(void *in, dword size, void **out)
{
	s_effect_memory *source = (s_effect_memory *)in;
	s_effect_program *from = &source->program;
	s_effect_program *program = &((s_effect_memory *)processor->memory->address)->program;
	memset(program, 0, 0x18);
	program->field_0 = from->field_0;
	program->field_4 = from->field_4;
	program->field_8 = from->field_8;
	program->field_c = from->field_c;
	program->field_14 = from->field_14;
	processor->function_383d79(0x818, from->code, size - 0x818);
	HRESULT result = function_37e229((byte *)in);
	if (SUCCEEDED(result))
	{
		if (out)
			*out = description;
		header = *(s_effect_header *)program;
	}
	return result;
}

HRESULT c_effects::function_37e52f(dword effect, dword offset, const void *data, dword size, dword flags)
{
	s_effect_entry *entry;
	HRESULT result = function_37e39e(effect, &entry);
	if (SUCCEEDED(result))
	{
		s_effect_memory *memory = (s_effect_memory *)processor->memory->address;
		dword start = entry->data + memory->program.field_4 * 4 + 0x17d0618 + offset;
		processor->function_383d79(start, data, size);
		if (flags & 1)
		{
			if (changed != 0x8000)
			{
				if (changed + changed_size < start)
					size += start - changed_size - changed;
				else if (changed > start + size)
					size = changed - start;
			}
			dword first = changed < start ? changed : start;
			changed_size += size;
			changed = first;
		}
		else
			memcpy((byte *)entry->data + offset, data, size);
		result = 0;
	}
	return result;
}

HRESULT c_effects::function_37e5d8(dword effect, dword offset, void *data, dword size)
{
	s_effect_entry *entry;
	HRESULT result = function_37e39e(effect, &entry);
	if (SUCCEEDED(result))
	{
		memcpy(data, (byte *)entry->data + offset, size);
		result = 0;
	}
	return result;
}

// ---- the processor

inline c_hardware_voice *active_voice(s_list *entry) { return (c_hardware_voice *)((byte *)entry - 0x4c); }
inline c_hardware_voice *ended_voice(s_list *entry) { return (c_hardware_voice *)((byte *)entry - 0x54); }

void __stdcall function_37e612(s_list *list, s_list *entry)
{
	entry->next->prev = entry->prev;
	entry->prev->next = entry->next;
	list_insert_tail(list, entry);
}

extern dword data_386af0, data_386af4;

c_processor::c_processor(c_device_settings *settings) : c_hardware(settings), field_58(&data_386af0), field_5c(&data_386af4)
{
	for (dword i = 0; i < 3; i++)
		LIST_INIT(active[i]);
	LIST_INIT(ended);
	LIST_INIT(timers);
	LIST_INIT(events);
	*field_58 = 192;
	*field_5c = 64;
}

// stops all voices, then the processor
void c_processor::function_37e6d4()
{
	c_irql_lock lock;
	busy++;
	for (dword i = 0; i < 3; i++)
	{
		for (s_list *entry = active[i].next; entry != &active[i]; entry = entry->next)
			active_voice(entry)->function_381ef8(0);
	}
	busy--;
	function_384b2e();
}

// gives the voice as many hardware voices as it needs; the first 64 are for voices in space
HRESULT c_processor::function_37e737(c_hardware_voice *voice)
{
	HRESULT result;
	c_irql_lock lock;
	busy++;
	dword *free;
	dword first = 0;
	if (voice->settings->flags & 0x200010)
		free = field_5c;
	else
	{
		free = field_58;
		first = 64;
	}
	if (voice->voice_count <= *free)
	{
		*free -= voice->voice_count;
		byte found = 0;
		for (dword i = first; found < voice->voice_count; i++)
		{
			if (!voices[(word)i])
			{
				voice->voices[found] = (word)i;
				voices[(word)i] = voice;
				found++;
			}
		}
		result = 0;
	}
	else
		result = 0x88780032;
	busy--;
	return result;
}

void c_processor::function_37e7c8(c_hardware_voice *voice)
{
	c_irql_lock lock;
	busy++;
	for (word i = 0; i < voice->voice_count; i++)
	{
		dword number = voice->voices[i];
		voice->voices[i] = 0xffff;
		voices[number] = 0;
		if (number < 64)
			++*field_5c;
		else
			++*field_58;
	}
	busy--;
}

extern dword data_387104;         // number of the last mark that went through the processor

// waits until the front end has worked off what stands in its queue
void c_processor::function_37e835()
{
	dword tries = 100;
	volatile dword *mark = (volatile dword *)data_387280[2].address;
	dword *number = &data_387104;
	*mark = ~++*number;
	function_384494(1);
	APU(0x1324) = data_387280[2].physical;
	APU(0x1334) = data_387104;
	function_384494(0);
	while (*mark != data_387104 && tries--)
		KeStallExecutionProcessor(1);
}

// the next voice that came to its end, taken out of the list
__forceinline bool take_ended_voice(c_processor *processor, c_hardware_voice **voice)
{
	processor->busy++;
	s_list *entry = list_remove_379c60(processor->ended.next);
	processor->busy--;
	if (&processor->ended == entry)
		return false;
	*voice = ended_voice(entry);
	return true;
}

void c_processor::function_37e898()
{
	function_37e835();
	for (dword i = 0; i < 3; i++)
	{
		s_list *entry = active[i].next;
		while (entry != &active[i])
		{
			active_voice(entry)->poll();
			busy++;
			s_list *next = entry->next;
			entry = next != entry ? next : active[i].next;
			busy--;
		}
	}
	c_hardware_voice *voice;
	while (take_ended_voice(this, &voice))
		voice->poll();
}

// runs with the interrupt held off
BOOLEAN __stdcall function_37e911(void *context)
{
	c_processor *processor = (c_processor *)context;
	processor->pending |= take_bits(&processor->interrupts);
	return 1;
}

extern dword data_386afc, data_386ad8;

// the effects processor stopped by an error
void c_processor::function_37e93d()
{
	data_386afc++;
	function_384526(0);
	if (output.channels[0])
		output.channels[0]->function_384f0a();
	if (output.channels[1])
		output.channels[1]->function_384f0a();
	function_38467b();
	APU(0x5fffc) = 1;
	function_384200();
	if (output.channels[0])
		output.channels[0]->function_384fca(-1);
	if (output.channels[1])
		output.channels[1]->function_384fca(-1);
	function_384526(1);
}

extern dword data_386a90[2];

inline dword effects_size() { return data_386a90[0] / 4; }

// @symbol ?size@?1??function_37e9ab@c_processor@@QAEXXZ@4KA 0x385768
void c_processor::function_37e9ab()
{
	data_386ad8++;
	output.channels[1]->function_384f0a();
	output.channels[0]->function_384f0a();
	function_384526(0);
	APU(0x3fffc) = 1;
	APU(0x3ff10) = 1;
	APU(0x3ff14) = 0xff;
	APU(0x302c) = 0;
	APU(0x3fffc) = 3;
	APU(0x5fffc) = 1;
	APU(0x5ff10) = 1;
	APU(0x5ff14) = 0xffffffff;
	APU(0x5fffc) = 3;
	static dword size = effects_size();
	APU(0x2008) = size;
	APU(0x200c) = 0;
	APU(0x2020) = 0x600;
	APU(0x402c) = 0x600;
	APU(0x403c) = data_386a90[0] + 0x1800;
	KeStallExecutionProcessor(10000);
	function_384526(1);
	output.channels[1]->function_384fca(-1);
	output.channels[0]->function_384fca(-1);
}

// a hardware voice has come to its end
void c_processor::function_37ea92(dword number)
{
	if (number < 256 && !busy && !(data_3872b0[number].field_00[1] & 0x800000))
	{
		c_hardware_voice *voice = voices[number];
		if (number == voice->voices[voice->voice_count - 1] && voice->list_4c.next != &voice->list_4c)
			voice->function_380ee1(1);
	}
}

long c_processor::function_37eae2(s_voice_timer *timer)
{
	if (!(timer->flags & 2))
		list_insert_before(&events, &timer->entry);
	return 1;
}

void c_processor::function_37eb07(s_voice_timer *old)
{
	long first = &old->entry == timers.next;
	function_379c60(&old->entry);
	s_voice_timer *next = (s_voice_timer *)timers.next;
	if (&next->entry == &timers)
	{
		KeCancelTimer(&timer);
		KeRemoveQueueDpc(&timer_dpc);
	}
	else if (first)
		KeSetTimer(&timer, *(LARGE_INTEGER *)&next->time, &timer_dpc);
}

void c_processor::function_37eb69()
{
	c_irql_lock lock;
	s_voice_timer *next;
	while ((next = (s_voice_timer *)timers.next) != (s_voice_timer *)&timers)
	{
		LARGE_INTEGER now;
		KeQuerySystemTime(&now);
		if ((int64)next->time > now.QuadPart)
		{
			KeSetTimer(&timer, *(LARGE_INTEGER *)&next->time, &timer_dpc);
			break;
		}
		next->flags &= ~2;
		function_379c60(&next->entry);
		next->voice->handle(next->index, next->value);
	}
}

extern dword *data_387108;

// what the title calls from time to time: handles the events
void c_processor::function_37ebeb()
{
	s_list due;
	LIST_INIT(due);
	{
	c_irql_lock lock;
	while (events.next != &events)
		function_37e612(&due, events.next);
	s_voice_timer *event;
	while ((event = (s_voice_timer *)list_remove_379c60(due.next)) != (s_voice_timer *)&due)
	{
		if (event->flags & 4)
			list_insert_before(&events, &event->entry);
		else
			event->flags &= ~2;
		lock.function_379cb2();
		event->voice->handle(event->index, event->value);
		lock.function_379c90();
	}
	}
	if (*data_387108 != 0xcccccc)
		function_37e9ab();
}
