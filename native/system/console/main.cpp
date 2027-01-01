// Talks with the test, and runs the threads of the console, one at a time. Begin with obey.
//
// A thread stops only where it asks the test something, so all of them wait in obey but one. The answer names the thread that goes on. A thread that has
// not run yet begins when the test has it call a function.
#include <stdio.h>
#pragma push_macro("long")                     // this header needs the `long` of the compiler, for which port.h has another meaning with 64 bits
#undef long
#include <unistd.h>
#pragma pop_macro("long")
#include "console.h"
#include "registers.h"
#include "rounding.h"
#include "values.h"

enum { k_most_own = 256 };                     // bytes of the variables of which each thread has its own

static struct { bool begun; byte own[k_most_own]; } g_threads[k_most_threads];
static dword g_thread;                         // the one that runs. The last one is this program itself; it keeps the first values of `own`
static s_message g_message;                    // the last one from the test

// Reads or writes all `size` bytes. Ends the program if the test has gone.
static void take(void *data, dword size)
{
	for (byte *at = (byte *)data; size != 0;)
	{
		long count = read(0, at, size);
		if (count <= 0)
			_exit(0);
		at += count;
		size -= count;
	}
}

static void give(const void *data, dword size)
{
	for (const byte *at = (const byte *)data; size != 0;)
	{
		long count = write(1, at, size);
		if (count <= 0)
			_exit(0);
		at += count;
		size -= count;
	}
}

// The same for a part of the program that the test asks for. Of a text it asks for as much as one can be long, so this may read beyond the end, byte by byte:
// the address sanitizer shall not take that for a fault of the library.
__attribute__((no_sanitize("address"))) static void give_part(const volatile byte *from, dword size)
{
	while (size != 0)
	{
		byte part[256];
		dword count = size < sizeof(part) ? size : sizeof(part);
		for (dword i = 0; i < count; i++)
			part[i] = from[i];
		give(part, count);
		from += count;
		size -= count;
	}
}

// Sends a message to the test, or takes the next one. Meanwhile the test may read and change the variables of the library.
static void send(const s_message *message)
{
	variables_to_file();
	give(message, sizeof(*message));
}

static void take_message()
{
	s_message message;
	take(&message, sizeof(message));
	variables_from_file();
	g_message = message;                       // only now: its page is among those that have just come back, and holds what it held before
}

void stop_with(const char *text, size_t number)
{
	fprintf(stderr, "%s %08zx\n", text, number);
	_exit(2);
}

static const c_known_functions *g_known_functions;

c_known_functions::c_known_functions(const s_function *functions, dword count) : functions(functions), count(count), next(g_known_functions)
{
	g_known_functions = this;
}

// Returns what the lists have with this name, or null.
static const s_function *find_function(const char *name)
{
	for (const c_known_functions *list = g_known_functions; list != 0; list = list->next)
		for (dword i = 0; i < list->count; i++)
			if (strcmp(list->functions[i].name, name) == 0)
				return &list->functions[i];
	return 0;
}

// Calls a function of the library with the values of a message. Without a name the last value is the address, which the library itself has told before; no
// such function has a float among its parameters.
static size_t call(const char *name, const size_t *v)
{
	typedef size_t (*t_function)(size_t, size_t, size_t, size_t, size_t, size_t, size_t, size_t, size_t, size_t, size_t, size_t, size_t);
	if (*name == 0)
		return ((t_function)v[k_most_values - 1])(v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10], v[11], v[12]);
	const s_function *found = find_function(name);
	if (found == 0)
	{
		fprintf(stderr, "no KNOWN_FUNCTIONS has %s\n", name);
		_exit(2);
	}
	return found->caller(found->function, v);
}

static void run_thread();

// The variables of which each thread has its own. For the system this program is one thread, so there is one place for them, and they are moved in and out.
static s_own_variables g_own;

// Goes on with another thread, if the last message is for another one. Comes back when a message is for this one again.
static void change_thread()
{
	dword from = g_thread, to = g_message.thread;
	if (from == to)
		return;
	g_thread = to;
	memcpy(g_threads[from].own, g_own.address, g_own.size);
	memcpy(g_own.address, g_threads[to].begun ? g_threads[to].own : g_threads[k_most_threads - 1].own, g_own.size);
	if (!g_threads[to].begun)
	{
		g_threads[to].begun = true;
		make_context(to, memory_at(k_stacks_address + to * k_stack_size), k_stack_size - k_thread_storage, run_thread);
	}
	change_context(from, to);
}

// Carries out the message that the test has sent to this thread, and those that follow, until an answer comes, which is returned.
static size_t carry_out()
{
	for (;;)
	{
		if (g_message.kind == _message_answer)
			return g_message.values[0];
		if (g_message.kind == _message_call)
		{
			s_message message = g_message;
			message.values[0] = call(message.name, message.values);
			message.kind = _message_done;
			message.thread = g_thread;
			send(&message);
		}
		else if (g_message.kind == _message_copy)
		{
			const byte *from = (const byte *)g_message.values[0];
			dword size = g_message.values[1];
			g_message.kind = _message_data;
			g_message.values[2] = program_start();
			send(&g_message);
			give_part(from, size);
		}
		else if (g_message.kind == _message_watch)
		{
			watch_memory(g_message.values[0], g_message.values[1], g_message.values[2] != 0);
			send(&g_message);
		}
		take_message();
		change_thread();
	}
}

// Waits for messages and does what they say until this thread gets an answer, which is returned.
static size_t obey()
{
	take_message();
	change_thread();
	return carry_out();
}

// A new thread begins with the message that has woken it.
static void run_thread()
{
	round_as_the_console();
	carry_out();
	stop_with("an answer without a question came to thread", g_thread);
}

size_t ask_test(s_message *message)
{
	message->thread = g_thread;
	send(message);
	return obey();
}

// The first argument is the path of the file that holds the console's memory; for the others see map_memory.
int main(int count, char **arguments)
{
	if (count < 2)
	{
		fprintf(stderr, "native/run_tests.py starts this program\n");
		return 2;
	}
	values_read_or_end();
	free_addresses(arguments);
	open_shared_memory(arguments[1]);
	map_memory(count - 2, arguments + 2);
	g_thread = k_most_threads - 1;             // the program's own; the threads of the console count from 0
	g_threads[g_thread].begun = true;
	g_own = own_variables();
	if (g_own.size > k_most_own)
		stop_with("the variables of a thread need more than k_most_own bytes:", g_own.size);
	variables_to_file();                       // the first message brings them back
	obey();
	return 0;
}
