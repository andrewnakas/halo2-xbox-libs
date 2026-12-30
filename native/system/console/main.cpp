// Talks with the test, and runs the threads of the console, one at a time. Begin with obey.
//
// A thread stops only where it asks the test something, so all of them wait in obey but one. The answer names the thread that goes on. A thread that has
// not run yet begins when the test has it call a function.
#include <link.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/personality.h>
#include <ucontext.h>
#include <unistd.h>
#include "console.h"
#include "registers.h"
#include "rounding.h"

enum { k_most_own = 256 };                     // bytes of the variables of which each thread has its own

static struct { ucontext_t context; bool begun; byte own[k_most_own]; } g_threads[k_most_threads];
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

static const c_known_functions *g_known_functions;

c_known_functions::c_known_functions(const s_function *functions, dword count) : functions(functions), count(count), next(g_known_functions)
{
	g_known_functions = this;
}

// Returns the address of a function, or null if no list has its name.
static void *find_function(const char *name)
{
	for (const c_known_functions *list = g_known_functions; list != 0; list = list->next)
		for (dword i = 0; i < list->count; i++)
			if (strcmp(list->functions[i].name, name) == 0)
				return list->functions[i].function;
	return 0;
}

// Calls a function of the library. All arguments are dwords on the stack, and the caller takes them off: so it does no harm that a function gets more
// than it has parameters. Without a name the last value is the address, which the library itself has told before.
static dword call(const char *name, const dword *v)
{
	typedef dword (*function)(dword, dword, dword, dword, dword, dword, dword, dword, dword, dword, dword, dword, dword, dword);
	function found = (function)(*name != 0 ? find_function(name) : (void *)v[k_most_values - 1]);
	if (found == 0)
	{
		fprintf(stderr, "no KNOWN_FUNCTIONS has %s\n", name);
		_exit(2);
	}
	return found(v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10], v[11], v[12], v[13]);
}

static void run_thread();

// The variables of which each thread has its own. For Linux this program is one thread, so there is one place for them, and they are moved in and out.
static byte *g_own;
static dword g_own_size;

static int find_own(dl_phdr_info *info, size_t, void *)
{
	for (int i = 0; i < info->dlpi_phnum; i++)
		if (info->dlpi_phdr[i].p_type == PT_TLS)
		{
			dword align = info->dlpi_phdr[i].p_align;
			g_own_size = info->dlpi_phdr[i].p_memsz;
			g_own = (byte *)__builtin_thread_pointer() - ((g_own_size + align - 1) & ~(align - 1));
		}
	return 1;
}

// Goes on with another thread, if the last message is for another one. Comes back when a message is for this one again.
static void change_thread()
{
	dword from = g_thread, to = g_message.thread;
	if (from == to)
		return;
	g_thread = to;
	memcpy(g_threads[from].own, g_own, g_own_size);
	memcpy(g_own, g_threads[to].begun ? g_threads[to].own : g_threads[k_most_threads - 1].own, g_own_size);
	if (!g_threads[to].begun)
	{
		g_threads[to].begun = true;
		getcontext(&g_threads[to].context);
		g_threads[to].context.uc_stack.ss_sp = (void *)(k_stacks_address + to * k_stack_size);
		g_threads[to].context.uc_stack.ss_size = k_stack_size - k_thread_storage;
		g_threads[to].context.uc_link = 0;
		makecontext(&g_threads[to].context, run_thread, 0);
	}
	swapcontext(&g_threads[from].context, &g_threads[to].context);
}

// Carries out the message that the test has sent to this thread, and those that follow, until an answer comes, which is returned.
static dword carry_out()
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
			give(&message, sizeof(message));
		}
		else if (g_message.kind == _message_copy)
		{
			const void *from = (const void *)g_message.values[0];
			dword size = g_message.values[1];
			g_message.kind = _message_data;
			give(&g_message, sizeof(g_message));
			give(from, size);
		}
		else if (g_message.kind == _message_watch)
			watch_memory(g_message.values[0], g_message.values[1], g_message.values[2] != 0);
		take(&g_message, sizeof(g_message));
		change_thread();
	}
}

// Waits for messages and does what they say until this thread gets an answer, which is returned.
static dword obey()
{
	take(&g_message, sizeof(g_message));
	change_thread();
	return carry_out();
}

// A new thread begins with the message that has woken it.
static void run_thread()
{
	round_as_the_console();
	carry_out();
	fprintf(stderr, "thread %u got an answer without a question\n", (unsigned)g_thread);
	_exit(2);
}

dword ask_test(s_message *message)
{
	message->thread = g_thread;
	give(message, sizeof(*message));
	return obey();
}

// The first argument is the number of the open file that holds the console's memory; for the others see map_memory.
int main(int count, char **arguments)
{
	if (count < 2)
	{
		fprintf(stderr, "native/run_tests.py starts this program\n");
		return 2;
	}
	// Linux puts its own things at addresses that change from run to run, now and then where the console has its memory. So this program starts
	// itself once more without that
	int old = personality(0xffffffff);
	if (!(old & ADDR_NO_RANDOMIZE) && personality(old | ADDR_NO_RANDOMIZE) != -1)
		execv("/proc/self/exe", arguments);
	map_memory(atoi(arguments[1]), count - 2, arguments + 2);
	g_thread = k_most_threads - 1;             // the program's own; the threads of the console count from 0
	g_threads[g_thread].begun = true;
	dl_iterate_phdr(find_own, 0);
	if (g_own_size > k_most_own)
	{
		fprintf(stderr, "the variables of a thread need %u bytes\n", (unsigned)g_own_size);
		return 2;
	}
	obey();
	return 0;
}
