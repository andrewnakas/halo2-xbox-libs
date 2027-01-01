// Compares the variables that a library has taken from the executable, or calculated, with what the original has at the same places. The test sends that
// (compare_values.py), and gets two counts back, so that no value leaves the program.
#pragma once
#include "message.h"
#include "values.h"

enum { k_compare_values = -1 };        // the first number of such a message, where others have the number of a part

#ifndef k_around_the_original           // the original has its values

// Tells whether the next bytes of `theirs` are the same as these, and advances only on a match.
static inline int same_bytes(const unsigned char **theirs, const unsigned char *end, const void *ours, size_t size)
{
	int same = size <= (size_t)(end - *theirs) && memcmp(*theirs, ours, size) == 0;
	*theirs += same ? size : 0;
	return same;
}

// Tells whether a variable has the numbers and texts of the original: `theirs` has them one behind the other, without gaps and addresses. It goes through the
// form of the records by itself, and not with a function of values.c, which is what it judges.
static inline int same_value(const s_value *value, const unsigned char *theirs, uint32_t size)
{
	const unsigned char *end = theirs + size, *record = (const unsigned char *)value->variable;

	if (value->form == NULL)
		return same_bytes(&theirs, end, record, value->count * value->size) && theirs == end;
	for (uint32_t i = 0; i < value->count; i++, record += value->size)
	{
		size_t at = 0;
		for (const char *kind = value->form + (*value->form == 'p'); *kind != 0; kind++)
		{
			size_t size_here = *kind == 'b' ? 1 : *kind == 'w' ? 2 : *kind == 'd' ? 4 : sizeof(void *);
			at = *value->form == 'p' ? at : (at + size_here - 1) / size_here * size_here;
			const void *ours = record + at;
			if (*kind == 't')
			{
				memcpy(&ours, record + at, sizeof(ours));
				size_here = ours == NULL ? 0 : strlen((const char *)ours) + 1;
			}
			if (*kind != 'a' && !same_bytes(&theirs, end, ours, size_here))
				return 0;
			at += *kind == 't' ? sizeof(void *) : size_here;
		}
	}
	return theirs == end;
}

// Compares the variables of this program with those of the original, which it reads: their number, then the name and the bytes of each. Answers with two
// numbers: how many of them this program lacks or has with other bytes, and how many it has that the original did not send.
static inline void compare_values(void)
{
	uint32_t count = take_number(), wrong = 0, others = 0;

	for (const s_value *value = values_first(); value != NULL; value = value->next)
		others++;
	for (uint32_t i = 0; i < count; i++)
	{
		uint32_t name_size, size;
		unsigned char *name = take_block(&name_size), *theirs = take_block(&size);
		const s_value *value = values_first();
		while (value != NULL && (strlen(value->name) != name_size || memcmp(value->name, name, name_size) != 0))
			value = value->next;
		wrong += value == NULL || !same_value(value, theirs, size);
		others -= value != NULL;
		free(name);
		free(theirs);
	}
	put_number(wrong);
	put_number(others);
}
#endif
