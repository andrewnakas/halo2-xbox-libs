// The encoder, the program of the second signal processor: begin with c_encoder::open. It hands the finished mix to the analog
// output and makes an encoded stream of it for a digital receiver.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern const dword g_encoder_start[];       // left out on purpose: the start of the memory of the second signal processor, with its program
extern const dword g_encoder_program[];     // left out on purpose: a program for the second signal processor
extern const dword g_encoder_part_0[];      // left out on purpose: a part of that program
extern const dword g_encoder_part_1[];      // left out on purpose: a part of that program
extern const dword g_encoder_part_2[];      // left out on purpose: a part of that program
extern const dword g_encoder_part_3[];      // left out on purpose: a part of that program
extern const dword g_encoder_part_4[];      // left out on purpose: a part of that program
extern const dword g_encoder_part_5[];      // left out on purpose: a part of that program
extern const dword g_encoder_settings[];    // left out on purpose: numbers for that program; what they mean does not show, one may be a key

// The memory of the encoder, one after the other: g_encoder_start, a table that tells the program where all is,
// g_encoder_program, the six parts of the program, the settings, and memory that is free for the program. The input lies at the
// end.

// Stands for a dword of that memory, at an offset in bytes.
#define MEMORY(offset) (((dword *)processor->memory->address)[(offset) / 4])
#define k_encoder_start_size      0x320         // of g_encoder_start, in bytes
#define k_encoder_table           0x400         // offset of the table
#define k_encoder_program         0x600         // offset of g_encoder_program
#define k_encoder_program_count   0x17f         // and its size in dwords

// The entries of the table: each has a start and a count, both in dwords. 14 to 16 are not set.
#define k_program_parts 6
enum e_table_entry
{
	_table_sizes,                  // the size of the table itself in place of the start, and the number of parts as the count
	_table_part_0,                 // the first of the parts
	_table_input = _table_part_0 + k_program_parts,    // share_input fills it in, and the two functions after that the next two
	_table_analog_ring,            // the number of the ring in place of the start
	_table_digital_ring,           // the same
	_table_settings,
	_table_free_memory = 17,
	k_table_count
};
#define TABLE_START_OF(entry)   (k_encoder_table + (entry) * 8)        // offset of the start in an entry,
#define TABLE_COUNT_OF(entry)   (k_encoder_table + (entry) * 8 + 4)    // and of the count

// sizes in dwords
#define k_parts_start             0x300         // what lies before the first part
#define k_part_0_count            0x2f2
#define k_part_1_count            0x862
#define k_part_2_count            0x652
#define k_part_3_count            0x6d3
#define k_part_4_count            0xbc
#define k_part_5_count            0xc9
#define k_settings_count          0x18
#define k_free_memory_count       0x2000
#define k_input_count             0x600         // half of the three pages; nothing here shows why not all of them

// Makes an encoder without a processor and without settings; open gets both.
// @retail 0x385502
c_encoder::c_encoder() : effects(0)
{
	processor = 0;
	settings = 0;
}

// Copies the program with its table into the memory of the second signal processor and shares the input with the first one, which
// runs `in_effects`. Does not check whether there is memory for the object.
// @retail 0x385614
void c_encoder::open(c_effects *in_effects)
{
	struct { dword start, count; } table[k_table_count];
	const dword *data;
	dword count;
	effects = in_effects;
	processor = new c_signal_processor(_signal_processor_encoder);
	processor->map_memory(0);
	processor->write(0, g_encoder_start, k_encoder_start_size);
	data = g_encoder_program;
	count = k_encoder_program_count;
	processor->write(k_encoder_program, data, count * 4);
	table[_table_sizes].start = sizeof(table) / 4;
	table[_table_sizes].count = k_program_parts;
	dword position = k_parts_start;
	for (dword i = 0; i < k_program_parts; i++)
	{
		encoder_get_part(i, &data, &count);
		processor->write(position * 4, data, count * 4);
		table[_table_part_0 + i].start = position;
		table[_table_part_0 + i].count = count;
		position += count;
	}
	table[_table_settings].start = position;
	table[_table_settings].count = k_settings_count;
	processor->write(position * 4, g_encoder_settings, k_settings_count * 4);
	settings = (dword *)((byte *)processor->memory->address + position * 4);
	position += k_settings_count;
	table[11].start = 0;          // 11 to 13: nothing here shows what they are; set_digital_output sets the starts of 12 and 13
	table[11].count = 0;
	table[12].count = 0;
	table[13].count = 0;
	table[_table_free_memory].start = position;
	table[_table_free_memory].count = k_free_memory_count;
	processor->write(k_encoder_table, table, sizeof(table));
	share_input(g_shared_memory[_shared_encoder].size - k_encoder_input_pages * PAGE_SIZE);
}

// Frees the signal processor of the encoder.
// @retail 0x3855f7
void c_encoder::close()
{
	if (processor)
	{
		destroy(processor);
		processor = 0;
	}
}

// Gives the settings that the running encoder reads.
// @retail 0x38550f
dword *c_encoder::get_settings()
{
	return settings;
}

// Tells the encoder where its input is, at `offset` bytes in its memory, and lets the effects processor see these three pages,
// because the effects write there.
// @retail 0x385513
void c_encoder::share_input(dword offset)
{
	s_block blocks[k_encoder_input_pages];
	MEMORY(TABLE_START_OF(_table_input)) = offset >> 2;
	MEMORY(TABLE_COUNT_OF(_table_input)) = k_input_count;
	for (dword i = 0; i < k_encoder_input_pages; i++)
	{
		blocks[i].address = (byte *)processor->memory->address + offset;
		blocks[i].physical = processor->memory->physical + offset;
		blocks[i].size = PAGE_SIZE;
		offset += PAGE_SIZE;
	}
	effects->map_encoder_input(blocks, k_encoder_input_pages);
}

// Tells the encoder into which output ring the plain samples go, and the size of that ring. `size` is in bytes; the encoder gets
// it in whole dwords.
// @retail 0x38558a
void c_encoder::set_analog_output(dword ring, dword size)
{
	MEMORY(TABLE_START_OF(_table_analog_ring)) = ring;
	MEMORY(TABLE_COUNT_OF(_table_analog_ring)) = size >> 2;
}

// Tells the encoder into which output ring the encoded stream goes, and the size of that ring. `size` is in bytes; the encoder
// gets it in whole dwords. Also sets two entries of the table that nothing here explains.
// @retail 0x3855b2
void c_encoder::set_digital_output(dword ring, dword size)
{
	MEMORY(TABLE_START_OF(_table_digital_ring)) = ring;
	MEMORY(TABLE_START_OF(12)) = 1;
	MEMORY(TABLE_START_OF(13)) = 1;
	MEMORY(TABLE_COUNT_OF(_table_digital_ring)) = size >> 2;
}

// Returns how many bytes the encoder's program needs, without its input.
// @retail 0x38545e
dword __stdcall encoder_image_size()
{
	return (k_parts_start + k_part_0_count + k_part_1_count + k_part_2_count + k_part_3_count + k_part_4_count
		+ k_part_5_count + k_settings_count + k_free_memory_count) * 4;
}

// Gives one of the six parts of the encoder's program, and its size in dwords. For any other index both are 0.
// @retail 0x385464
void __stdcall encoder_get_part(dword index, const dword **data, dword *count)
{
	switch (index)
	{
	case 0:
		*data = g_encoder_part_0;
		*count = k_part_0_count;
		break;
	case 1:
		*data = g_encoder_part_1;
		*count = k_part_1_count;
		break;
	case 2:
		*data = g_encoder_part_2;
		*count = k_part_2_count;
		break;
	case 3:
		*data = g_encoder_part_3;
		*count = k_part_3_count;
		break;
	case 4:
		*data = g_encoder_part_4;
		*count = k_part_4_count;
		break;
	case 5:
		*data = g_encoder_part_5;
		*count = k_part_5_count;
		break;
	default:
		*data = 0;
		*count = 0;
		break;
	}
}
