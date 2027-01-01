// Has the coprocessor of this computer do single instructions of the original, as in_c/tests/original.py does it from Python; the codecs run hundreds
// of thousands of them. The emulator calls coprocessor_hook in front of each such instruction. Only for the tests, and only for an x86.
#include <stdint.h>
#include <string.h>
#include "../../in_c/tests/host_coprocessor.c"

// Functions of the emulator, and its numbers of registers.
typedef struct s_emulator
{
	int (*read_register)(void *emulator, int number, void *value);
	int (*write_register)(void *emulator, int number, const void *value);
	int (*read_memory)(void *emulator, uint64_t address, void *bytes, uint64_t size);
	int status, control, tags, first_place, instruction_pointer;        // first_place: the one of the eight places that has the number 0
} s_emulator;

void coprocessor_hook(void *emulator, uint64_t address, uint32_t size, const s_emulator *e)
{
	unsigned char code[2], st[20], value[16];
	uint16_t status = 0, control = 0, tags = 0, after;       // in the status, bits 11 to 13 are the place that has the number 0, and 0x477f the results
	uint32_t next = (uint32_t)address + 2;                   // each of these instructions has two bytes
	int top, place;

	(void)size;
	e->read_memory(emulator, address, code, 2);
	e->read_register(emulator, e->status, &status);
	e->read_register(emulator, e->control, &control);
	top = status >> 11 & 7;
	for (place = 0; place < 2; place++)
	{
		memset(value, 0, sizeof(value));
		e->read_register(emulator, e->first_place + ((top + place) & 7), value);
		memcpy(st + 10 * place, value, 10);
	}
	after = run_on_host(code[1], st, control);
	if (code[1] == 0xf1 || code[1] == 0xf3)         // fyl2x and fpatan take one number off
	{
		e->read_register(emulator, e->tags, &tags);
		tags |= 3 << 2 * top;
		top = (top + 1) & 7;
		status = (uint16_t)((status & ~0x3800) | top << 11);
		e->write_register(emulator, e->tags, &tags);
	}
	memset(value, 0, sizeof(value));
	memcpy(value, st, 10);
	e->write_register(emulator, e->first_place + top, value);
	status = (uint16_t)((status & ~0x4700) | (after & 0x477f));
	e->write_register(emulator, e->status, &status);
	e->write_register(emulator, e->instruction_pointer, &next);
}
