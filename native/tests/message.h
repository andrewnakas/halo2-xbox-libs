// How the program of a library talks with the test that started it: it reads numbers and blocks of bytes from the standard input, and writes its
// results to the standard output in the same form. A number has 32 bits, the lowest byte first. A block is its size as a number, then its bytes.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef k_around_the_original
#include <stdio.h>

// Ends the program: the test and the program do not agree about the message, or there is no memory.
static inline void give_up(const char *why)
{
	fprintf(stderr, "%s\n", why);
	exit(2);
}

// Reads bytes. Returns 0 if the message has not so many anymore.
static inline int read_bytes(void *to, uint32_t size) { return fread(to, 1, size, stdin) == size; }

static inline void put_bytes(const void *bytes, uint32_t size) { fwrite(bytes, 1, size, stdout); }
#else
// The same around the original, in the emulator (around_the_original.py): there the message and the answer lie in memory. The test sets these three,
// and the answer moves on with each byte that is written.
extern "C" { unsigned char *g_message, *g_message_end, *g_answer; }

static inline void give_up(const char *) { __builtin_trap(); }

static inline int read_bytes(void *to, uint32_t size)
{
	if (size > (uint32_t)(g_message_end - g_message))
		return 0;
	memcpy(to, g_message, size);
	g_message += size;
	return 1;
}

static inline void put_bytes(const void *bytes, uint32_t size)
{
	memcpy(g_answer, bytes, size);
	g_answer += size;
}
#endif

// Reads a number. Returns 0 at the end of the message, where only the first number of a case may be missing.
static inline int read_number(uint32_t *number)
{
	unsigned char bytes[4];

	if (!read_bytes(bytes, 4))
		return 0;
	*number = bytes[0] | bytes[1] << 8 | bytes[2] << 16 | (uint32_t)bytes[3] << 24;
	return 1;
}

// Reads a number that has to be there.
static inline uint32_t take_number(void)
{
	uint32_t number;

	if (!read_number(&number))
		give_up("the message ends too early");
	return number;
}

// Reads a block into memory of its own, which has exactly its size, so that a tool that watches memory sees each step beyond it. The caller frees it.
static inline unsigned char *take_block(uint32_t *size)
{
	unsigned char *block;

	*size = take_number();
	block = (unsigned char *)malloc(*size ? *size : 1);
	if (block == NULL)
		give_up("no memory");
	if (!read_bytes(block, *size))
		give_up("the message ends too early");
	return block;
}

static inline void put_number(uint32_t number)
{
	unsigned char bytes[4] = { (unsigned char)number, (unsigned char)(number >> 8), (unsigned char)(number >> 16), (unsigned char)(number >> 24) };

	put_bytes(bytes, 4);
}

static inline void put_block(const void *block, uint32_t size)
{
	put_number(size);
	put_bytes(block, size);
}
