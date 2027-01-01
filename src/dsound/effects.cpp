// The effects, which run on the first signal processor: loading an image of them, and changing their parameters. Begin with
// c_effects::load_image.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"
#include "layout_checks.h"

extern byte g_default_effects_image[];      // left out on purpose: an encrypted program for the first signal processor
enum { k_default_image_size = 0x5cc };

struct s_effect_program           // the head of the program, from 0x800 of the processor's memory on
{
	dword to;                     // 0x800: where a copy goes: in dwords, in the processor's own memory
	dword code_count;             // 0x804: dwords of code
	dword from;                   // 0x808: where it comes from: in bytes, in the shared memory
	dword data_count;             // 0x80c: dwords of data
	volatile dword command;       // 0x810: a k_effect_command_ number; the program sets it to 0 when it is done
	dword last_header_dword;      // 0x814: load_image copies it unchanged. The library never interprets it.
	byte code[1];                 // 0x818
};
CHECK_SIZE(s_effect_program, 0x1c);
struct s_effect_memory { byte system[0x800]; s_effect_program program; };
CHECK_SIZE(s_effect_memory, 0x81c);

#define k_effect_command_copy   2               // copies `data_count` dwords
#define k_effect_command_start  3               // loads the effects and runs them
#define k_effect_code_offset    0x818           // s_effect_program::code

// the processor's own memories, as the bus shows them; the first 0x200 bytes of the data memory are the program's
#define k_effect_data_address   (APU_BASE + APU_EFFECTS_DATA + 0x200)
#define k_effect_data_2_address (APU_BASE + APU_EFFECTS_DATA_2)
#define k_effect_code_address   (APU_BASE + APU_EFFECTS_CODE)

// Has no processor and no image yet; load_default_image and load_image do the rest.
// @retail 0x37e195
c_effects::c_effects()
{
	processor = 0;
	image = 0;
	unused_14 = 0x1000;
	unused_10 = 0;
	changed = k_effect_unchanged;
	changed_size = 0;
}

// Makes the memory of the effects processor and copies the image into it that comes with the library. Does not check whether
// there is memory for the objects.
// @retail 0x37e1b4
void c_effects::load_default_image()
{
	s_effect_image *standard = new s_effect_image;
	image = standard;
	standard->data = g_default_effects_image;
	standard->size = k_default_image_size;
	processor = new c_signal_processor(_signal_processor_effects);
	processor->map_memory(k_max_scratch_pages + k_encoder_input_pages + 1);   // the last one for what the effects return
	if (processor)
		processor->write(0, image->data, image->size);
}

// Starts the image that lies in the processor's memory: decrypts its effects, turns their addresses into those of the processor's
// own memories, and waits until the program has taken them. Fails if there is no memory, or if the effects need more scratch
// memory than the page table has room for; the table of effects is then null or empty. The parameter is not used.
// @retail 0x37e229
HRESULT c_effects::start_image(byte *)
{
	s_effect_memory *memory = (s_effect_memory *)processor->memory->address;
	s_effects_layout *layout = (s_effects_layout *)&((dword *)memory->program.code)[memory->program.data_count + memory->program.code_count];
	dword size = (layout->count - 1) * sizeof(s_effect_entry) + sizeof(s_effects_layout);
	FREE(description);
	description = (s_effects_layout *)sound_allocate(k_object_tag, size, 1);
	if (!description)
		return E_OUTOFMEMORY;
	HRESULT result = processor->allocate_scratch(layout->scratch_size);
	if (FAILED(result))
		return result;
	byte *code = memory->program.code;
	byte *start_vectors = (byte *)layout + size;      // one for each effect; they are encrypted, too
	byte key[k_cipher_key_size];
	make_image_key(key);
	result = decrypt_image_part(key, start_vectors, layout->count * k_cipher_vector_size, start_vectors, 0);
	result = HRESULT_FROM_WIN32(result);
	if (FAILED(result))
		return result;
	for (dword i = 0; i < layout->count; i++)
	{
		result = decrypt_image_part(start_vectors + i * k_cipher_vector_size, code, layout->entries[i].code_size, code, 0);
		result = HRESULT_FROM_WIN32(result);
		if (FAILED(result))
			return result;
		code += layout->entries[i].code_size;
		// the new addresses: the code goes after the default image, the data into the processor's own memories
		layout->entries[i].code += image->size + (k_effect_code_address - k_effect_code_offset);
		layout->entries[i].second_data_address += k_effect_data_2_address;
		layout->entries[i].state += (long)(k_effect_data_address - k_effect_code_offset) / 4 - memory->program.code_count;
		layout->entries[i].scratch += SHORT_ADDRESS(processor->scratch.address) - k_effects_memory_size;
	}
	memcpy(description, layout, size);
	memory->program.command = k_effect_command_start;
	while (memory->program.command) {}
	return 0;
}

// Finds the entry of an effect by its number. Fails if there is no such effect. An image with at least one effect must have been loaded
// before: without an image there is no table to look into, and in an empty table every number counts as valid.
// @retail 0x37e39e
HRESULT c_effects::find_effect(dword index, s_effect_entry **out)
{
	if (index > description->count - 1)
		return k_dserr_invalidcall;
	*out = &description->entries[index];
	return 0;
}

// Asks the running program to copy a range of parameters from the shared memory into the processor's own. `start` and `size` are
// in bytes, but the program copies whole dwords: a rest is left out. A size of 0 stands for the range that set_data has
// collected; if there is none the function does nothing. That range is forgotten with every copy, also with one of another range.
// Waits until the program has done what it was asked before, but not for this copy.
// @retail 0x37e3c5
void c_effects::commit(dword start, dword size)
{
	if (!size)
	{
		start = changed;
		size = changed_size;
		if (start == k_effect_unchanged)
			return;
		if (!size)
			return;
	}
	s_effect_program *program = &((s_effect_memory *)processor->memory->address)->program;
	while (program->command) {}
	program->to = start / 4 - program->code_count - k_effect_code_offset / 4;
	program->from = start;
	program->data_count = size / 4;
	program->command = k_effect_command_copy;
	changed_size = 0;
	changed = k_effect_unchanged;
}

// Lets the effects processor see the encoder's input, in which it writes.
// @retail 0x37e42a
void c_effects::map_encoder_input(const s_block *blocks, dword count)
{
	processor->map_blocks(blocks, count, &encoder_input);
}

// Lets the effects processor see the memory from which voices play what the effects return.
// @retail 0x37e43e
void c_effects::map_returns(const s_block *blocks, dword count)
{
	processor->map_blocks(blocks, count, &returns);
}

// Frees the effects processor, the image and its description.
// @retail 0x37e455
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

// Copies an effects image of `size` bytes into the processor's memory and starts it. Not copied are its first 0x800 bytes, and in the
// head of its program (s_effect_program) the command, which is 0 until start_image sets it. If `out` is not null it gets a pointer
// to the image's table of effects. The table belongs to this object, which frees it when the next image is started, even if that
// fails, and at its own end. Fails as start_image does; `out` then stays as it was.
// @retail 0x37e496
HRESULT c_effects::load_image(void *in, dword size, void **out)
{
	s_effect_memory *source = (s_effect_memory *)in;
	s_effect_program *from = &source->program;
	s_effect_program *program = &((s_effect_memory *)processor->memory->address)->program;
	memset(program, 0, sizeof(s_effect_header));
	program->to = from->to;
	program->code_count = from->code_count;
	program->from = from->from;
	program->data_count = from->data_count;
	program->last_header_dword = from->last_header_dword;
	processor->write(k_effect_code_offset, from->code, size - k_effect_code_offset);
	HRESULT result = start_image((byte *)in);
	if (SUCCEEDED(result))
	{
		if (out)
			*out = description;
		header = *(s_effect_header *)program;
	}
	return result;
}

// Changes `size` bytes of an effect's state, from `offset` on. With k_effect_deferred they only go into the shared memory, and
// `commit` brings them to the processor; without it they also go into the processor's own memory at once. Fails if there is no
// such effect. Whether the bytes lie in its state is not checked.
// @retail 0x37e52f
HRESULT c_effects::set_data(dword effect, dword offset, const void *data, dword size, dword flags)
{
	s_effect_entry *entry;
	HRESULT result = find_effect(effect, &entry);
	if (SUCCEEDED(result))
	{
		s_effect_memory *memory = (s_effect_memory *)processor->memory->address;
		dword start = SHORT_ADDRESS(entry->state) + memory->program.code_count * 4 - (k_effect_data_address - k_effect_code_offset) + offset;   // in the shared memory
		processor->write(start, data, size);
		if (flags & k_effect_deferred)
		{
			// One range for all that has changed, with the gaps between. What overlaps is counted twice, so the range may end after the
			// last changed byte. As in the original a first change at k_effect_unchanged (0x8000) or above does not count: its start stays
			// k_effect_unchanged, and commit takes that for no change until a lower one comes
			if (changed != k_effect_unchanged)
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
			memcpy((byte *)entry->state + offset, data, size);
		result = 0;
	}
	return result;
}

// Reads `size` bytes of an effect's state from the processor's own memory, from `offset` on. Fails if there is no such effect.
// Whether the bytes lie in its state is not checked.
// @retail 0x37e5d8
HRESULT c_effects::get_data(dword effect, dword offset, void *data, dword size)
{
	s_effect_entry *entry;
	HRESULT result = find_effect(effect, &entry);
	if (SUCCEEDED(result))
	{
		memcpy(data, (byte *)entry->state + offset, size);
		result = 0;
	}
	return result;
}
