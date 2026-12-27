// The encoder, the program of the second signal processor: begin with c_encoder::open. It hands the finished mix to the analog
// output and makes an encoded stream of it for a digital receiver.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern const dword g_encoder_start[], g_encoder_program[], g_encoder_settings[];
extern const dword g_encoder_part_0[], g_encoder_part_1[], g_encoder_part_2[], g_encoder_part_3[], g_encoder_part_4[], g_encoder_part_5[];

// The memory of the encoder, one after the other: g_encoder_start, a table that tells the program where all is,
// g_encoder_program, the six parts of the program, the settings, and memory that is free for the program. The input lies at the
// end.

// a dword of that memory, at an offset in bytes
#define MEMORY(offset) (((dword *)processor->memory->address)[(offset) / 4])
#define ENCODER_START_SIZE      0x320         // of g_encoder_start, in bytes
#define ENCODER_TABLE           0x400         // offset of the table
#define ENCODER_PROGRAM         0x600         // offset of g_encoder_program
#define ENCODER_PROGRAM_COUNT   0x17f         // and its size in dwords

// The entries of the table: a start and a count, both in dwords. 14 to 16 are not set.
#define PROGRAM_PARTS 6
enum
{
	TABLE_SIZES,                  // in place of these two: the size of the table itself, and the number of parts
	TABLE_PART_0,                 // the first of the parts
	TABLE_INPUT = TABLE_PART_0 + PROGRAM_PARTS,    // share_input fills it in, and the two functions behind that the next two
	TABLE_ANALOG_RING,            // the number of the ring in place of the start
	TABLE_DIGITAL_RING,           // the same
	TABLE_SETTINGS,
	TABLE_FREE_MEMORY = 17,
	TABLE_COUNT
};
#define TABLE_START_OF(entry)   (ENCODER_TABLE + (entry) * 8)        // offset of the start in an entry,
#define TABLE_COUNT_OF(entry)   (ENCODER_TABLE + (entry) * 8 + 4)    // and of the count

// sizes in dwords
#define PARTS_START             0x300         // what lies before the first part
#define PART_0_COUNT            0x2f2
#define PART_1_COUNT            0x862
#define PART_2_COUNT            0x652
#define PART_3_COUNT            0x6d3
#define PART_4_COUNT            0xbc
#define PART_5_COUNT            0xc9
#define SETTINGS_COUNT          0x18
#define FREE_MEMORY_COUNT       0x2000
#define INPUT_COUNT             0x600         // half of the three pages; nothing here shows why not all of them

// Has no processor and no settings yet; open does the rest.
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
	struct { dword start, count; } table[TABLE_COUNT];
	const dword *data;
	dword count;
	effects = in_effects;
	processor = new c_signal_processor(SIGNAL_PROCESSOR_ENCODER);
	processor->map_memory(0);
	processor->write(0, g_encoder_start, ENCODER_START_SIZE);
	data = g_encoder_program;
	count = ENCODER_PROGRAM_COUNT;
	processor->write(ENCODER_PROGRAM, data, count * 4);
	table[TABLE_SIZES].start = sizeof(table) / 4;
	table[TABLE_SIZES].count = PROGRAM_PARTS;
	dword position = PARTS_START;
	for (dword i = 0; i < PROGRAM_PARTS; i++)
	{
		encoder_get_part(i, &data, &count);
		processor->write(position * 4, data, count * 4);
		table[TABLE_PART_0 + i].start = position;
		table[TABLE_PART_0 + i].count = count;
		position += count;
	}
	table[TABLE_SETTINGS].start = position;
	table[TABLE_SETTINGS].count = SETTINGS_COUNT;
	processor->write(position * 4, g_encoder_settings, SETTINGS_COUNT * 4);
	settings = (dword *)((byte *)processor->memory->address + position * 4);
	position += SETTINGS_COUNT;
	table[11].start = 0;          // 11 to 13: nothing here shows what they are; set_digital_output sets the starts of 12 and 13
	table[11].count = 0;
	table[12].count = 0;
	table[13].count = 0;
	table[TABLE_FREE_MEMORY].start = position;
	table[TABLE_FREE_MEMORY].count = FREE_MEMORY_COUNT;
	processor->write(ENCODER_TABLE, table, sizeof(table));
	share_input(g_shared_memory[SHARED_ENCODER].size - ENCODER_INPUT_PAGES * PAGE_SIZE);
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
	s_block blocks[ENCODER_INPUT_PAGES];
	MEMORY(TABLE_START_OF(TABLE_INPUT)) = offset >> 2;
	MEMORY(TABLE_COUNT_OF(TABLE_INPUT)) = INPUT_COUNT;
	for (dword i = 0; i < ENCODER_INPUT_PAGES; i++)
	{
		blocks[i].address = (byte *)processor->memory->address + offset;
		blocks[i].physical = processor->memory->physical + offset;
		blocks[i].size = PAGE_SIZE;
		offset += PAGE_SIZE;
	}
	effects->map_encoder_input(blocks, ENCODER_INPUT_PAGES);
}

// Tells the encoder into which output ring the plain samples go, and the size of that ring in bytes.
// @retail 0x38558a
void c_encoder::set_analog_output(dword ring, dword size)
{
	MEMORY(TABLE_START_OF(TABLE_ANALOG_RING)) = ring;
	MEMORY(TABLE_COUNT_OF(TABLE_ANALOG_RING)) = size >> 2;
}

// Tells the encoder into which output ring the encoded stream goes, and the size of that ring in bytes.
// @retail 0x3855b2
void c_encoder::set_digital_output(dword ring, dword size)
{
	MEMORY(TABLE_START_OF(TABLE_DIGITAL_RING)) = ring;
	MEMORY(TABLE_START_OF(12)) = 1;
	MEMORY(TABLE_START_OF(13)) = 1;
	MEMORY(TABLE_COUNT_OF(TABLE_DIGITAL_RING)) = size >> 2;
}

// Returns how many bytes the encoder's program needs, without its input.
// @retail 0x38545e
dword __stdcall encoder_image_size()
{
	return (PARTS_START + PART_0_COUNT + PART_1_COUNT + PART_2_COUNT + PART_3_COUNT + PART_4_COUNT + PART_5_COUNT + SETTINGS_COUNT + FREE_MEMORY_COUNT) * 4;
}

// Gives one of the six parts of the encoder's program, and its size in dwords. For any other index both are 0.
// @retail 0x385464
void __stdcall encoder_get_part(dword index, const dword **data, dword *count)
{
	switch (index)
	{
	case 0:
		*data = g_encoder_part_0;
		*count = PART_0_COUNT;
		break;
	case 1:
		*data = g_encoder_part_1;
		*count = PART_1_COUNT;
		break;
	case 2:
		*data = g_encoder_part_2;
		*count = PART_2_COUNT;
		break;
	case 3:
		*data = g_encoder_part_3;
		*count = PART_3_COUNT;
		break;
	case 4:
		*data = g_encoder_part_4;
		*count = PART_4_COUNT;
		break;
	case 5:
		*data = g_encoder_part_5;
		*count = PART_5_COUNT;
		break;
	default:
		*data = 0;
		*count = 0;
		break;
	}
}
