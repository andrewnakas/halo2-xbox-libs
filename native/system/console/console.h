// The console on which every step of a library is compared: native/xapilib, native/voice and others run on it. It knows nothing of any of them. The
// test, in Python, is the kernel, the chips and the game; this program only stands between them and the library:
//
//   main.cpp       talks with the test: calls the functions that the test names, passes on what the library asks for meanwhile, and changes from one
//                  thread of the console to another when the test says so
//   memory.cpp     puts the console's memory at its addresses, and asks the test about each register of a chip
//   kernel.cpp     the functions of the kernel: each asks the test
//
// A library has a folder `console` of its own with the rest: a file with the functions that the test can name, such as voice_functions.cpp, and what it
// calls of the game and of libraries that are not built with it, mostly in others.cpp.
//
// Both sides speak in messages of one form, s_message, over the standard input and output. All memory of the console is shared with the test: what the
// kernel gives out, the stacks of the threads, and the variables of the library. So its contents need no messages.
#pragma once
#include <stdio.h>
#include "xl.h"
#include "layout_checks.h"

#define k_most_values 14

enum e_message
{
	// from the test
	_message_call,           // the thread calls the function `name` with `values`; without a name the one at the address in the last value
	_message_answer,         // values[0] is the answer to what the thread asked last
	_message_copy,           // sends values[1] bytes from the address values[0]
	_message_watch,          // from now on each look at the values[1] bytes at values[0] is told; values[2] = 0: no longer

	// from this program
	_message_done,           // a function that the test has called has come back with values[0]
	_message_ask,            // the library calls `name`, a function of the kernel, with `values`
	_message_read,           // it reads the register at values[0], values[1] bytes; the answer is what it gets
	_message_write,          // it has written values[2] to the register at values[0], values[1] bytes
	_message_look,           // it is about to read the watched memory at values[0]
	_message_data            // the bytes of _message_copy follow
};

struct s_message
{
	dword kind;
	dword thread;                 // from the test: which thread goes on; from this program: which one runs
	dword values[k_most_values];
	char name[64];
};
CHECK_SIZE(s_message, 0x80);

// ---- main.cpp

// Sends a message and does what the test says until it gives this thread its answer, which is returned. Before that other threads may run, and the
// test may have functions called on this one, such as the library's own for a timer.
dword ask_test(s_message *message);

// The library calls something that is not built here, a function of the kernel, of another library or of the game. The test gets the name and up to
// k_most_values arguments, and its answer is returned.
template <class... arguments> dword ask(const char *name, arguments... values)
{
	s_message message = { _message_ask, 0, { (dword)values... } };
	snprintf(message.name, sizeof(message.name), "%s", name);
	return ask_test(&message);
}

// ---- memory.cpp

// The memory of the console. The test has the same numbers in native/system/tests/console_memory.py.
#define k_physical_address 0x80000000          // the 64 MB of the console
#define k_physical_size 0x4000000
#define k_heap_address 0x2000000               // what the kernel gives out besides, and what belongs to the game
#define k_heap_size 0x1000000
#define k_stacks_address 0xb1000000            // the stacks of the threads
#define k_stack_size 0x40000                   // of each
#define k_thread_storage 0x1000                // the upper end of it: there the console keeps the variables of the thread
#define k_most_threads 32
#define k_stack_of_chips 29                    // the number of the stack for what a chip calls while a thread touches one of its registers
#define k_processor_address 0x3ffe0000         // the kernel's record of the processor, to which fs points on the console
#define k_processor_size 0x1000
#define k_executable_address 0x10000           // the header of the running program
#define k_executable_size 0x1000
#define k_callback_address 0x1f00000           // functions of the game that the library calls, 16 bytes each
#define k_callback_count 64

// Puts the console's memory in its place: the file has it all, one region behind the other. `more` says what there is besides the regions above, as texts:
//
//   memory:408000-409000            pages with variables of the library, or memory that a chip has. They come last in the file, in this order
//   mirror:f0000000-f4000000        the first region of the file once more, at these addresses
//   registers:fed00000-fed01000     registers of a chip
void map_memory(int file, int count, char **more);

// ---- the functions that the test can name. Each library has a list of its own

struct s_function { const char *name; void *function; };

// Puts a list in front of those that are known already.
struct c_known_functions
{
	const s_function *functions;
	dword count;
	const c_known_functions *next;
	c_known_functions(const s_function *functions, dword count);
};

#define FUNCTION(name) { #name, (void *)name }
#define KNOWN_FUNCTIONS(list) static c_known_functions g_known_##list(list, sizeof(list) / sizeof(list[0]));
