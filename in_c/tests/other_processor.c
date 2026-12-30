// Runs the C versions on another processor for the tests: other_processor.py builds this program for it, together with the files of one library,
// starts it, in an emulator if need be, and talks to it through input and output.
//
// Every number in a message has 64 bits, the lowest byte first.
// At the start the program sends the size of a pointer, the address of some memory for the caller, and the addresses in g_variables.
// Then it gets calls: the size of the rest; which function of g_calls; how many arguments, writes and reads there are; the arguments; for each
// write an address, a size and the bytes to put there before the call; for each read an address and a size.
// The answer is the result of the function, or 0, and the bytes of the reads after the call. The program ends with its input.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "other_processor.h"

static _Alignas(64) unsigned char g_memory[0x4000000];

static void send(const void *data, size_t size)
{
	if (fwrite(data, 1, size, stdout) != size)
	{
		exit(1);
	}
}

static void send_number(uint64_t number)
{
	send(&number, sizeof number);
}

int main(void)
{
	unsigned char *message = 0;
	uint64_t size, room = 0;
	int i;

	send_number(sizeof(void *));
	send_number((uintptr_t)g_memory);
	for (i = 0; i < g_variable_count; i++)
	{
		send_number((uintptr_t)g_variables[i]);
	}
	fflush(stdout);
	while (fread(&size, sizeof size, 1, stdin) == 1)
	{
		uint64_t head[4], arguments[16], place[2];
		const unsigned char *next;

		if (size > room)
		{
			room = size;
			message = realloc(message, (size_t)room);
		}
		if (message == 0 || fread(message, 1, (size_t)size, stdin) != size)
		{
			return 1;
		}
		memcpy(head, message, sizeof head);
		next = message + sizeof head;
		memcpy(arguments, next, (size_t)head[1] * 8);
		next += head[1] * 8;
		for (; head[2] > 0; head[2]--)
		{
			memcpy(place, next, sizeof place);
			memcpy((void *)(uintptr_t)place[0], next + sizeof place, (size_t)place[1]);
			next += sizeof place + place[1];
		}
		send_number(head[0] < (uint64_t)g_call_count ? g_calls[head[0]](arguments) : 0);
		for (; head[3] > 0; head[3]--)
		{
			memcpy(place, next, sizeof place);
			send((const void *)(uintptr_t)place[0], (size_t)place[1]);
			next += sizeof place;
		}
		fflush(stdout);
	}
	return 0;
}
