// Lets a test call single functions of a library: for what no run of the whole library shows, such as a result that its only caller does not look at, or a small
// mistake in a number on which a decision hangs. The program of the library has a list of such functions, g_single_functions, made with SINGLE, and hands over
// to call_single for a message of the test. The other side is single_calls.py.
#pragma once
#include "message.h"
typedef size_t (*t_caller)(void *function, const size_t *values);
#include "../system/console/typed_calls.h"

// The result of a function, as it goes into the answer: a float or a double as a block, a pointer as whether there is one, anything else as a number.
inline void put_result(float value) { put_block(&value, sizeof(value)); }
inline void put_result(double value) { put_block(&value, sizeof(value)); }
template <class t_value> void put_result(t_value *value) { put_number(value != 0); }
template <class t_value> void put_result(t_value value) { put_number((uint32_t)value); }

template <class t_result, class... t_parameters, int... places>
void answer_typed(t_result (*function)(t_parameters...), const size_t *values, s_places<places...>)
{
	put_result(function(*(t_parameters *)&values[place_of_argument<t_parameters...>(places)]...));
}

template <class... t_parameters, int... places>
void answer_typed(void (*function)(t_parameters...), const size_t *values, s_places<places...>)
{
	function(*(t_parameters *)&values[place_of_argument<t_parameters...>(places)]...);
}

template <class t_result, class... t_parameters> void answer_as_declared(void *function, const size_t *values)
{
	answer_typed((t_result (*)(t_parameters...))function, values, typename s_places_up_to<sizeof...(t_parameters)>::made());
}

typedef void (*t_answerer)(void *function, const size_t *values);
template <class t_result, class... t_parameters> t_answerer answerer_of(t_result (*)(t_parameters...)) { return answer_as_declared<t_result, t_parameters...>; }

struct s_single_function { const char *name; void *function; t_answerer answer; };
#define SINGLE(function) { #function, (void *)function, answerer_of(function) }
extern const s_single_function g_single_functions[];          // the last one has no name

// Takes a message and calls the function that it names. After the name comes for each argument a letter and what belongs to it:
//   i  a number of 32 bits, also a float by its bits     q  a number of 64 bits, also a double by its bits
//   b  a block, whose address is the argument            p  the number of an earlier block, and how many bytes from its beginning the address lies
//   h  a block that is no argument                       a  no argument, but where the address of a block is put into another one: the number of the block
//                                                           with the place, how many bytes from its beginning that is, and the number of the other block
//   n  no argument, but where the function puts an address into a block: the number of the block, and how many bytes from its beginning that is. The answer has
//      8 bytes there: 1 if there is one, else 0
// and a 0 at the end. The answer is the result, unless the function has none, and then all blocks as they are afterwards, with the 32-bit addresses
// inserted by `a` cleared and the results of `n` marked as above.
extern "C" void call_single(void);

#ifdef SINGLE_FUNCTIONS                   // in the one file that has the list
const s_single_function g_single_functions[] = { SINGLE_FUNCTIONS, { 0, 0, 0 } };

void call_single(void)
{
	enum { k_most = 20 };
	uint32_t size, letter, block_count = 0, value_count = 0, address_count = 0, new_count = 0, sizes[k_most];
	unsigned char *addresses[k_most], *new_addresses[k_most];
	unsigned char *name = take_block(&size), *blocks[k_most];
	size_t values[2 * k_most] = { 0 };
	const s_single_function *found = g_single_functions;

	while ((letter = take_number()) != 0)
	{
		uint32_t number = 0;

		if (value_count + 2 > 2 * k_most || block_count == k_most || address_count == k_most || new_count == k_most)
			give_up("too many arguments");
		if (letter != 'b' && letter != 'h')
			number = take_number();
		if (letter == 'q')
		{
			uint64_t whole = number | (uint64_t)take_number() << 32;

			memcpy(&values[value_count], &whole, sizeof(whole));
			value_count += sizeof(whole) / sizeof(size_t);
		}
		else if (letter == 'b' || letter == 'h')
		{
			blocks[block_count] = take_block(&sizes[block_count]);
			if (letter == 'b')
				values[value_count++] = (size_t)blocks[block_count];
			block_count++;
		}
		else if (letter == 'a')
		{
			unsigned char *place = addresses[address_count++] = blocks[number] + take_number();
			uint32_t address = (uint32_t)(size_t)blocks[take_number()];

			memcpy(place, &address, sizeof(address));
		}
		else if (letter == 'n')
			new_addresses[new_count++] = blocks[number] + take_number();
		else
			values[value_count++] = letter == 'p' ? (size_t)blocks[number] + take_number() : number;
	}
	while (found->name != 0 && strcmp(found->name, (const char *)name) != 0)
		found++;
	if (found->name == 0)
		give_up((const char *)name);
	found->answer(found->function, values);
	while (address_count > 0)
		memset(addresses[--address_count], 0, sizeof(uint32_t));
	while (new_count > 0)
	{
		unsigned char *place = new_addresses[--new_count];
		void *address;

		memcpy(&address, place, sizeof(address));
		uint64_t is_there = address != 0;
		memcpy(place, &is_there, sizeof(is_there));
	}
	for (uint32_t i = 0; i < block_count; i++)
	{
		put_block(blocks[i], sizes[i]);
		free(blocks[i]);
	}
	free(name);
}
#endif
