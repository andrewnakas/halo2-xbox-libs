// Notices each access of a library to the registers of a chip, and each look at watched memory. Begin with map_registers.
//
// Nobody may touch these pages. When the library does it all the same, the system tells of it. On an x86 it calls page_is_touched: that asks the console for
// the value of the register, puts it there and opens the page, and the processor does this one instruction. Then instruction_is_done closes the page again
// and tells what was written. On an ARM registers_on_arm.cpp does the instruction itself.
#ifndef k_around_the_original
#include <stdio.h>
#include "registers.h"

enum { k_most_places = 4 };

struct s_place { size_t address; dword size; };
struct s_open                     // what page_is_touched leaves for instruction_is_done
{
	size_t pages[2];              // that are open for the instruction, 0 = none
	dword written;                // the register that it writes, 0 = none
	dword size;                   // of that, in bytes
};

// All of this has a page of its own: in one with variables of the library it would be closed together with these, and could not be read.
static struct __attribute__((aligned(k_page))) { s_place registers[k_most_places], watched[k_most_places]; s_open open; } g_notes;

// ---- the places

// Whether an address lies in one of these places.
static bool is_in(const s_place (&places)[k_most_places], size_t address)
{
	for (const s_place &place : places)
		if (address - place.address < place.size)
			return true;
	return false;
}

bool is_register(size_t address) { return is_in(g_notes.registers, address); }
bool is_watched(size_t address) { return is_in(g_notes.watched, address); }

// Whether a page is closed because a part of it is watched.
bool page_is_watched(size_t address)
{
	for (const s_place &watched : g_notes.watched)
		if (watched.size != 0 && address / k_page >= watched.address / k_page && address / k_page <= (watched.address + watched.size - 1) / k_page)
			return true;
	return false;
}

// The place that begins at this address; 0 finds one that is free.
static s_place *find_place(s_place (&places)[k_most_places], size_t address)
{
	for (s_place &place : places)
		if (place.address == address)
			return &place;
	fprintf(stderr, "too much is watched\n");
	_Exit(2);
}

bool map_registers(dword address, dword size)
{
	s_place *place = find_place(g_notes.registers, 0);
	begin_to_notice();
	place->address = address;
	place->size = size;
	return reserve_registers(address, size);
}

void watch_memory(size_t address, dword size, bool on)
{
	s_place *watched = find_place(g_notes.watched, on ? 0 : address);
	begin_to_notice();
	watched->address = on ? address : 0;
	watched->size = on ? size : 0;
	size_t first = address & ~(size_t)(k_page - 1), end = (address + size + k_page - 1) & ~(size_t)(k_page - 1);
	open_pages(first, (dword)(end - first), !on);
}

#if defined(__i386__) || defined(__x86_64__)
// ---- one instruction

// Finds out how many bytes an instruction reads or writes in memory, and whether one that writes reads there first. Knows the instructions that
// compilers use for a dword, a word or a byte.
static dword access_size(const byte *code, bool is_write, bool *reads_first)
{
	dword size = 4;
	*reads_first = false;
	// the bytes in front of an instruction: 0x66 makes a word of a dword, the others say nothing about the size. Those from 0x40 on are only there with 64
	// bits; with 32 they are instructions that touch no memory
	while (*code == 0x66 || (*code & 0xf0) == 0x40 || *code == 0xf2 || *code == 0xf3 || *code == 0x2e || *code == 0x3e || *code == 0xf0)
	{
		if (*code == 0x66)
			size = 2;
		code++;
	}
	if (*code == 0x0f)
	{
		byte second = code[1];
		if (second == 0xb6 || second == 0xbe)        // movzx, movsx
			return 1;
		if (second == 0xb7 || second == 0xbf)        // the same for a word
			return 2;
		*reads_first = is_write;
		return size;
	}
	if (is_write)        // all but plain moves and stos also read
		*reads_first = !((*code & 0xfe) == 0x88 || (*code & 0xfe) == 0xc6 || (*code & 0xfe) == 0xa2 || (*code & 0xfe) == 0xaa);
	return *code & 1 || *code == 0x83 ? size : 1;    // the lowest bit of these instructions says whether it is a byte
}

// The number at the place of a register, and setting it: a byte, a word or a dword.
static dword get_number(dword address, dword size)
{
	const void *place = (const void *)(size_t)address;
	return size == 1 ? *(volatile byte *)place : size == 2 ? *(volatile word *)place : *(volatile dword *)place;
}

static void put_number(dword address, dword size, dword value)
{
	void *place = (void *)(size_t)address;
	if (size == 1)
		*(volatile byte *)place = (byte)value;
	else if (size == 2)
		*(volatile word *)place = (word)value;
	else
		*(volatile dword *)place = value;
}

// Opens a page until the instruction is done.
static void open_page(size_t address)
{
	size_t page = address & ~(size_t)(k_page - 1);
	open_pages(page, k_page, true);
	g_notes.open.pages[g_notes.open.pages[0] != 0] = page;       // one instruction can touch two: movs
}

// Asks the console for the value of the register, or tells it that watched memory is read, and opens the page. An address that is neither ends the program.
void page_is_touched(size_t place, bool is_write, const byte *instruction)
{
	if (is_register(place))
	{
		dword address = (dword)place;                // all registers lie below 4 gigabytes
		bool reads_first;
		dword size = access_size(instruction, is_write, &reads_first);
		dword value = !is_write || reads_first ? register_read(address, size) : 0;

		open_page(address);
		put_number(address, size, value);
		if (is_write)
		{
			g_notes.open.written = address;
			g_notes.open.size = size;
		}
	}
	else if (page_is_watched(place))
	{
		if (!is_write && is_watched(place))
			memory_looked_at(place);
		open_page(place);
	}
	else
	{
		fprintf(stderr, "the library %s the address %p, where nothing is, at %p\n", is_write ? "writes to" : "reads", (void *)place, instruction);
		_Exit(3);
	}
}

// Closes the pages of the instruction again, and tells the console what was written into a register.
void instruction_is_done()
{
	dword written = g_notes.open.written, size = g_notes.open.size, value = written != 0 ? get_number(written, size) : 0;

	for (size_t &page : g_notes.open.pages)
	{
		if (page != 0)
			open_pages(page, k_page, false);
		page = 0;
	}
	g_notes.open.written = 0;
	if (written != 0)
		register_written(written, size, value);
}
#endif
#endif
