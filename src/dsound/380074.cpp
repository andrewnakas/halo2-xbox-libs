// The sound library: the rest of the streams, the page table of the voices, the heap in the shared pages, and the hardware
// voices: mix bins, volumes, pitch, taking a voice out of the processor's lists, pausing, head filters.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	double sqrt(double);
}

void __stdcall function_37e612(s_list *list, s_list *entry);

inline void wait_for_room(dword count) { while (APU(0x20010) >> 2 < count) {} }
inline c_hardware_voice *active_voice(s_list *entry) { return (c_hardware_voice *)((byte *)entry - 0x4c); }

void __fastcall function_3808be(volatile word *flags, word set) { *(word *)flags |= set; }
void __fastcall function_3824ea(volatile word *flags, word kept) { *(word *)flags &= kept; }

// ---- streams

HRESULT c_hardware_stream::function_380074(dword how)
{
	if (how == 0)
	{
		if (flags & 0x20)
		{
			flags &= ~0x20;
			function_37fcee();
		}
		return function_3811fa(flags & ~0x44);
	}
	else if (how == 1)
		return function_3811fa(flags & ~0x40 | 4);
	else if (how == 2)
		return function_3811fa(flags & ~4 | 0x40);
	else if (how == 3)
	{
		if ((flags & 3) == 3)
			return function_3811fa(flags & ~0x44);
		else
		{
			flags |= 0x20;
			return 0;
		}
	}
	return 0x80004005;
}

void c_hardware_stream::handle(dword message, dword value)
{
	switch (message)
	{
	case 5:
		function_380074(value);
		break;
	case 4:
		function_37f51f(value);
		break;
	case 3:
		function_37fcde();
		break;
	case 2:
		function_37fae6();
		break;
	case 1:
		function_37f89c();
		break;
	case 0:
		function_3811a6();
		break;
	}
}

// ---- 3-D

inline float length(float x, float z) { return (float)sqrt(z * z + x * x); }

// makes the vector a unit vector on the ground; returns how long it was
float __stdcall function_380168(s_vector *vector)
{
	vector->y = 0.0f;
	if (vector->x == 0.0f && vector->z == 0.0f)
		return 0.0f;
	if (3.4028235e+38f == vector->x || 3.4028235e+38f == vector->z)
		return 3.4028235e+38f;
	float distance = length(vector->x, vector->z);
	float scale = 1.0f / distance;
	vector->x *= scale;
	vector->z *= scale;
	return distance;
}

// a factor as a pitch: 4096 for each octave
long __stdcall function_3801df(float factor)
{
	float octave = 4096.0f;
	long pitch;
	__asm
	{
		fld octave
		fld factor
		fyl2x
		fistp pitch
	}
	return pitch;
}

// ---- the page table

extern dword data_386ae8, data_386aec, data_386af8;
extern dword &data_387270;        // bytes given to the heap
extern dword &data_38726c;        // bytes taken from it

s_pages *c_page_pool::function_3801fd(s_pages *range, word first, word count, s_list *list)
{
	list_insert_head(list, &range->entry);
	range->first = first;
	range->count = count;
	range->references = 0;
	range->base = 0;
	return range;
}

s_heap_block *c_shared_heap::function_380233(void *memory, dword size, s_list *list)
{
	s_heap_block *block = (s_heap_block *)memory;
	list_insert_head(list, &block->entry);
	block->size = size;
	block->tag = 0;
	return block;
}

c_page_pool::c_page_pool() : free_count(&data_386af8)
{
	LIST_INIT(ranges);
	LIST_INIT(unused);
}

c_page_pool::~c_page_pool()
{
	FREE(entries);
	*free_count = 0;
}

HRESULT c_page_pool::function_38029c(word count)
{
	*free_count = count;
	entries = (s_pages *)function_37d952(data_tag, (count + 1) * sizeof(s_pages), 1);
	HRESULT result = HRESULT_FROM_POINTER(entries);
	if (SUCCEEDED(result))
	{
		largest = function_3801fd(entries, 0, count, &ranges);
		for (dword i = 1; i < (dword)count + 1; i++)
			list_insert_tail(&unused, &entries[i].entry);
	}
	return result;
}

// takes a range out of the smallest free one that is large enough
s_pages *c_page_pool::function_380327(dword base, word count)
{
	s_pages *found = 0;
	if (largest && largest->count >= count)
	{
		s_pages *range;
		for (range = (s_pages *)ranges.next; range != (s_pages *)&ranges; range = (s_pages *)range->entry.next)
		{
			if (!range->references && range->count >= count && (!found || range->count < found->count))
				found = range;
		}
		if (found)
		{
			if (count < found->count)
			{
				s_pages *rest = (s_pages *)list_remove_379c60(unused.next);
				function_3801fd(rest, found->first + count, found->count - count, &found->entry);
				found->count = count;
			}
			found->references = 1;
			found->base = base;
			*free_count -= found->count;
			if (found == largest)
			{
				largest = 0;
				for (range = (s_pages *)ranges.next; range != (s_pages *)&ranges; range = (s_pages *)range->entry.next)
				{
					if (!range->references && (!largest || range->count > largest->count))
						largest = range;
				}
			}
		}
	}
	return found;
}

s_pages *c_page_pool::function_3803f8(s_pages *range, s_pages *next)
{
	range->count += next->count;
	function_37e612(&unused, &next->entry);
	return range;
}

// shows memory to the voices
void __stdcall function_380419(dword first, dword base, dword count)
{
	c_irql_level level;
	MmLockUnlockBufferPages((void *)base, count << 12, 0);
	for (; count; count--)
	{
		dword physical = MmGetPhysicalAddress((void *)base);
		level.function_379c90();
		APU_WAIT(8);
		APU(0x20804) = first;
		APU(0x20808) = physical;
		level.function_379cb2();
		base += 0x1000;
		first++;
	}
}

void __stdcall function_380486(dword base, dword count)
{
	MmLockUnlockBufferPages((void *)base, count << 12, 1);
}

// ---- the heap

c_shared_heap::c_shared_heap()
{
	data_38710c = this;
	LIST_INIT(regions);
	LIST_INIT(blocks);
}

c_shared_heap::~c_shared_heap()
{
	c_irql_lock lock;
	data_38710c = 0;
	s_heap_region *region;
	while ((region = (s_heap_region *)list_remove_379c60(regions.next)) != (s_heap_region *)&regions)
	{
		if (region->memory)
			function_37d93a(region->memory);
	}
	data_387270 = 0;
	data_38726c = 0;
}

// adds what is left at the end of a piece of memory; false if that is too little
long c_shared_heap::function_380523(void *memory, dword size, dword used)
{
	c_irql_lock lock;
	dword left = size - used;
	long result = left > 0x5c;
	if (result)
	{
		s_heap_region *region = (s_heap_region *)((byte *)memory + used);
		region->memory = memory;
		list_insert_tail(&regions, &region->entry);
		s_heap_block *block = function_380233(region + 1, left - sizeof(s_heap_region), &blocks);
		if (!largest || block->size > largest->size)
			largest = block;
		data_387270 += size;
	}
	return result;
}

void *c_shared_heap::function_3805a7(dword size)
{
	s_heap_block *found = 0;
	c_irql_lock lock;
	size = (size + sizeof(s_heap_block) + 7) / 8 * 8;
	if (largest && largest->size >= size)
	{
		s_heap_block *block;
		for (block = (s_heap_block *)blocks.next; block != (s_heap_block *)&blocks; block = (s_heap_block *)block->entry.next)
		{
			if (!block->tag && block->size >= size && (!found || block->size < found->size))
				found = block;
		}
		if (found)
		{
			if (size + 0x50 < found->size)
			{
				function_380233((byte *)found + size, found->size - size, &found->entry);
				found->size = size;
			}
			found->tag = 0x706f6c73;
			if (found == largest)
			{
				largest = 0;
				for (block = (s_heap_block *)blocks.next; block != (s_heap_block *)&blocks; block = (s_heap_block *)block->entry.next)
				{
					if (!block->tag && (!largest || block->size > largest->size))
						largest = block;
				}
			}
			data_38726c += found->size;
			add_reference();
		}
	}
	return found ? found + 1 : 0;
}

s_heap_block *c_shared_heap::function_380688(s_heap_block *block, s_heap_block *next)
{
	block->size += next->size;
	function_379c60(&next->entry);
	return block;
}

// shows memory of the title to the voices; memory that is shown already is only counted
s_pages *c_page_pool::function_3806be(void *data, dword size)
{
	c_irql_lock lock;
	dword base = (dword)data & ~0xfff;
	word count = (word)((((dword)data & 0xfff) + size + 0xfff) >> 12);
	for (s_pages *range = (s_pages *)ranges.next; range != (s_pages *)&ranges; range = (s_pages *)range->entry.next)
	{
		if (range->references && base == range->base && count == range->count)
		{
			range->references++;
			return range;
		}
	}
	s_pages *found = function_380327(base, count);
	if (found)
	{
		lock.function_379cb2();
		function_380419(found->first, base, count);
	}
	return found;
}

void c_page_pool::function_38074d(s_pages *range)
{
	s_pages *other;
	*free_count += range->count;
	while ((other = (s_pages *)range->entry.next) != (s_pages *)&ranges)
	{
		if (other->references)
			break;
		range = function_3803f8(range, other);
	}
	while ((other = (s_pages *)range->entry.prev) != (s_pages *)&ranges)
	{
		if (other->references)
			break;
		range = function_3803f8(other, range);
	}
	if (!largest || range->count > largest->count)
		largest = range;
}

void c_shared_heap::function_3807c4(void *memory)
{
	s_heap_block *block = (s_heap_block *)memory - 1;
	s_heap_block *other;
	c_irql_lock lock;
	data_38726c -= block->size;
	block->tag = 0;
	while ((other = (s_heap_block *)block->entry.next) != (s_heap_block *)&blocks)
	{
		if (other->tag || (s_heap_block *)((byte *)block + block->size) != other)
			break;
		block = function_380688(block, other);
	}
	while ((other = (s_heap_block *)block->entry.prev) != (s_heap_block *)&blocks)
	{
		if (other->tag || (s_heap_block *)((byte *)other + other->size) != block)
			break;
		block = function_380688(other, block);
	}
	if (!largest || block->size > largest->size)
		largest = block;
	release();
}

void c_page_pool::function_38085d(s_pages *range)
{
	c_irql_lock lock;
	if (!--range->references)
	{
		dword base = range->base;
		dword count = range->count;
		function_38074d(range);
		lock.function_379cb2();
		function_380486(base, count);
	}
}

// @symbol _$E3 0x3808a8
// @symbol _$E5 0x3808b3
static s_debug_setup debug_setup;
dword &data_387270 = data_386ae8;
dword &data_38726c = data_386aec;

// ---- voices


struct s_head_filter { byte data[32]; };
typedef void (__stdcall *head_filter_function)(float azimuth, float elevation, dword surround, const s_head_filter **out);
extern head_filter_function data_3871ec;

void __stdcall function_3808c2(float azimuth, float elevation, dword surround, const s_head_filter **out)
{
	data_3871ec(azimuth, elevation, surround, out);
}

void c_notifier::function_3808e4()
{
	for (dword i = 0; i < count; i++)
		entries[i].state = 0x80;
}

HRESULT c_hardware_voice::function_380900(dword stream)
{
	HRESULT result = 0;
	if (stream)
		field_14 |= 0x1000000;
	if (settings->flags & 0x2000)
		field_14 |= 0x43f0000;
	if (stream)
		field_18 |= 0x800000;
	if (!(settings->flags & 0x182000))
		field_14 |= 0xe000;
	if (settings->flags & 0x2000)
		voice_count = 1;
	else
		result = set_format();
	return result;
}

HRESULT c_hardware_voice::set_format()
{
	HRESULT result = 0;
	c_irql_lock lock;
	byte count = (byte)(((settings->format.channels - 1) >> 1) + 1);
	if (count != voice_count)
	{
		if (flags & 1)
		{
			result = 0x88780032;
			goto done;
		}
		voice_count = count;
	}
	switch (settings->format.tag)
	{
	case 1:
		switch (settings->format.bits)
		{
		case 8:
			sample_size = 0;
			break;
		case 16:
			sample_size = 5;
			break;
		case 24:
			sample_size = 14;
			break;
		case 32:
			sample_size = 15;
			break;
		}
		break;
	case 0x69:
		sample_size = 10;
		break;
	}
	channels = settings->format.channels - 1;
	if (settings->format.channels == 1)
		stereo = 0;
	else
		stereo = 1;
	if (flags & 1)
	{
		wait_for_room(voice_count * 2);
		for (dword i = 0; i < voice_count; i++)
		{
			APU(0x202f8) = voices[i];
			dword value = field_14;
			if (i)
				value |= 0x400000;
			APU(0x20304) = value;
		}
	}
done:
	return result;
}

// gives the hardware voices back
void c_hardware_voice::function_380a5e()
{
	c_irql_lock lock;
	if (flags & 1)
	{
		for (dword i = 0; i < voice_count; i++)
		{
			memset(&data_3872b0[voices[i]], 0, sizeof(s_voice_registers));
			data_3872b0[voices[i]].field_00[31] = voices[i];
		}
		notifier.entries = 0;
		notifier.count = 0;
		processor->function_37e7c8(this);
		function_3824ea(&flags, 0x10);
	}
}

// the numbers of the eight mix bins, those that are not used filled up with others
void c_hardware_voice::function_380ae6(dword *bins, dword *more_bins)
{
	dword used[8];
	dword count, i;
	for (count = 0; count < settings->mixbin_count; count++)
		used[count] = settings->mixbins[count];
	for (dword mixbin = 0; count < 8; mixbin++)
	{
		for (i = 0; i < count; i++)
		{
			if (mixbin == used[i])
				break;
		}
		if (i >= count)
			used[count++] = mixbin;
	}
	*bins = 0;
	for (i = 0; i < 3; i++)
		*bins |= used[i] << i * 5;
	for (; i < 6; i++)
		*bins |= used[i] << i * 5 + 1;
	*more_bins &= ~0x3ff;
	for (; i < 8; i++)
		*more_bins |= used[i] << i * 5 - 30;
}

inline long limit(long value, long low, long high) { return value < low ? low : value > high ? high : value; }

// the volumes of the eight mix bins as the voices take them: 12 bits each, of the last two four bits in each value
void c_hardware_voice::function_380b97(dword *volumes)
{
	dword values[8];
	long placed = 0;
	long all, front, rear, center, low;
	if (settings->result_3d && (settings->flags & 0x1000000))
	{
		all = settings->result_3d->cone_volume + settings->result_3d->distance_volume;
		all = limit(all, -10000, 0);
		front = settings->result_3d->field_1c + settings->result_3d->field_14 + settings->result_3d->front_volume + all;
		front = limit(front, -10000, 0);
		rear = settings->result_3d->field_1c + settings->result_3d->rear_volume + all;
		rear = limit(rear, -10000, 0);
		center = settings->result_3d->field_1c + settings->result_3d->field_18 + settings->result_3d->front_volume + all;
		center = limit(center, -10000, 0);
		low = settings->result_3d->field_20 + all;
		low = limit(low, -10000, 0);
		placed = 1;
	}
	dword each = settings->mixbin_count / voice_count;
	for (dword v = 0; v < voice_count; v++)
	{
		for (dword i = 0; i < 8; i++)
		{
			if (i >= v * each && i < (v + 1) * each)
			{
				values[i] = -(settings->volumes[settings->mixbins[i]] + settings->volume);
				if (placed)
				{
					switch (settings->mixbins[i])
					{
					default:
						values[i] -= all;
						break;
					case 6:
					case 7:
						values[i] -= front;
						break;
					case 8:
					case 9:
						values[i] -= rear;
						break;
					case 10:
						values[i] -= low;
						break;
					case 2:
						values[i] -= center;
						break;
					}
				}
				values[i] = values[i] * 64 / 100;
				if (values[i] > 0xfff)
					values[i] = 0xfff;
			}
			else
				values[i] = 0xfff;
		}
		volumes[v] = values[1] << 20 | (values[7] & 0xf) << 16 | (values[0] & 0xfff) << 4 | values[6] & 0xf;
		volumes[v + 3] = values[3] << 20 | (values[7] >> 4 & 0xf) << 16 | (values[2] & 0xfff) << 4 | values[6] >> 4 & 0xf;
		volumes[v + 6] = values[5] << 20 | (values[7] >> 8 & 0xf) << 16 | (values[4] & 0xfff) << 4 | values[6] >> 8 & 0xf;
	}
}

void c_hardware_voice::function_380deb(dword *pitch)
{
	long value;
	if (settings->flags & 0x182000)
		value = 0;
	else
	{
		value = settings->pitch;
		if (settings->result_3d && (settings->flags & 0x1000000))
			value += settings->result_3d->doppler_pitch;
		if (settings->output && settings->output->hardware)
		{
			c_hardware_buffer *output = settings->output->hardware;
			value += output->settings->pitch;
			if (output->settings->result_3d)
				value += output->settings->result_3d->doppler_pitch;
		}
		value = limit(value, -32767, 8191);
	}
	*pitch = value << 16;
}

// which of the processor's lists the voice belongs into and after which other voice
void c_hardware_voice::function_380e6d(byte *list, c_hardware_voice **after)
{
	if (settings->output && settings->output->hardware && (((c_hardware_voice *)settings->output->hardware)->settings->flags & 0x82000))
	{
		*list = 2;
		s_list *entry = settings->output->hardware->list_4c.prev;
		if (&processor->active[2] == entry)
			*after = 0;
		else
			*after = active_voice(entry);
	}
	else
	{
		if (settings->flags & 0x182000)
			*list = 2;
		else if (settings->flags & 0x200010)
			*list = 1;
		else
			*list = 0;
		*after = 0;
	}
}

struct s_list_registers { dword top, current, next; };
extern const s_list_registers data_38699c[3];

// takes the voice out of the list that the processor works through
void c_hardware_voice::function_380ee1(long report)
{
	dword top = APU(data_38699c[list_index].top);
	dword current = APU(data_38699c[list_index].current);
	dword next = APU(data_38699c[list_index].next);
	s_list *list = &processor->active[list_index];
	c_hardware_voice *before, *after;
	dword before_number, after_number;
	if (list == list_4c.prev)
	{
		before = 0;
		before_number = 0xffff;
	}
	else
	{
		before = active_voice(list_4c.prev);
		before_number = before->voices[before->voice_count - 1];
	}
	if (list == list_4c.next)
	{
		after = 0;
		after_number = 0xffff;
	}
	else
	{
		after = active_voice(list_4c.next);
		after_number = after->voices[0];
	}
	if (before)
		data_3872b0[before_number].field_00[31] = data_3872b0[before_number].field_00[31] & 0xffff0000 | after_number;
	else
	{
		top = after_number;
		APU(data_38699c[list_index].top) = after_number;
	}
	long is_current = 0, is_next = 0;
	for (dword i = 0; i < voice_count; i++)
	{
		if (current == voices[i])
			is_current = 1;
		if (next == voices[i])
			is_next = 1;
		data_3872b0[voices[i]].field_00[31] = data_3872b0[voices[i]].field_00[31] & 0xffff0000 | voices[i];
	}
	if (is_current)
	{
		if (after)
		{
			current = after_number;
			next = data_3872b0[after_number].field_00[31] & 0xffff;
			if (next == 0xffff)
				next = top;
		}
		else
		{
			current = 0xffff;
			next = top;
		}
		APU(data_38699c[list_index].current) = current;
		APU(data_38699c[list_index].next) = next;
	}
	else if (is_next)
	{
		if (after)
			next = after_number;
		else
			next = top;
		APU(data_38699c[list_index].next) = next;
	}
	function_379c60(&list_4c);
	list_index = 0xff;
	if (flags & 0x8000)
		function_3824ea(&flags, 0x7fff);
	else
	{
		notifier.entries[3].state = 1;
		if (report)
		{
			list_insert_before(&processor->ended, &list_54);
			processor->interrupts |= 0x40;
			KeInsertQueueDpc(&processor->dpc, 0, 0);
		}
	}
}

extern dword data_387110;

// ends a voice that does not come to its end by itself
void c_hardware_voice::function_3810bd()
{
	c_irql_lock lock;
	data_387110++;
	long waits = processor->function_384a36(1);
	if ((flags & 0x8001) == 0x8001)
		function_380ee1(0);
	if (waits)
		processor->function_384a36(0);
	poll();
}

void c_hardware_voice::function_381122()
{
	c_irql_lock lock;
	if ((flags & 3) == 3)
	{
		function_3808be(&flags, 8);
		field_14 &= ~0x800000;
		wait_for_room(voice_count * 3);
		for (dword i = 0; i < voice_count; i++)
		{
			APU(0x202f8) = voices[i];
			dword value = field_14;
			if (i)
				value |= 0x400000;
			APU(0x20304) = value;
			APU(0x2012c) = voices[i];
		}
	}
}

// looks after a voice that should have stopped
void c_hardware_voice::function_3811a6()
{
	LARGE_INTEGER now;
	KeQuerySystemTime(&now);
	if ((flags & 0x8001) == 0x8001)
	{
		if (now.QuadPart >= stop_time.QuadPart + 5000000)
			function_3810bd();
	}
	else
		stop_timer(0);
}

// pauses the voice or lets it go on
HRESULT c_hardware_voice::function_3811fa(dword how)
{
	HRESULT result = 0;
	c_irql_lock lock;
	how &= 0x444;
	if ((flags & 0x444) != how)
	{
		if ((how & 0x40) != (flags & 0x40))
		{
			if (how & 0x40)
				result = processor->function_37ed0f(this);
			else
				processor->function_37ed36(this);
		}
		if (((flags & 0x444) != 0) != (how != 0) && (flags & 3) == 3)
		{
			dword count = voice_count;
			dword value = how ? 0x40000 : 0;
			wait_for_room(count);
			for (dword i = 0; i < voice_count; i++)
				APU(0x20140) = value & 0xffff0000 | voices[i];
		}
		function_3824ea(&flags, (word)~0x444);
		function_3808be(&flags, (word)how);
	}
	return result;
}

extern const s_head_filter data_3869c0;   // lets the sound through unchanged

void c_hardware_voice::function_3812e0(const s_voice_3d *voice, const s_voice_3d_result *result)
{
	c_irql_lock lock;
	const s_head_filter *filters[2];
	if (!voice && settings->voice_3d)
		voice = settings->voice_3d;
	if (!result)
		result = settings->result_3d;
	if (result && (!voice || voice->values.mode != 2))
		function_3808c2(result->azimuth, result->elevation, (data_386b04 & 0xffff) == 2 || (data_386b04 & 0x10000) ? 1 : 0, filters);
	else
		filters[0] = filters[1] = &data_3869c0;
	dword number = voices[0] * 2 + filter_set;
	filter_set = !filter_set;
	APU_WAIT(0x4c);
	number &= 0xffff;
	APU(0x20160) = number;
	const byte *left = filters[0]->data;
	const byte *right = filters[1]->data;
	dword i;
	for (i = 0; i < 15; i++)
		(&APU(0x20400))[i] = right[i * 2 + 1] << 24 | left[i * 2 + 1] << 16 | right[i * 2] << 8 | left[i * 2];
	long delay;
	if (result)
		delay = result->azimuth >= 0.0f ? left[31] : -right[31];
	else
		delay = 0;
	APU(0x2043c) = delay << 25 | right[i * 2] << 8 | left[i * 2];
	APU(0x202f8) = voices[0];
	APU(0x2031c) = number;
}
