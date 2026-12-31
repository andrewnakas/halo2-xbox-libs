// The console on which every step of a library is compared: native/d3d8, native/xapilib, native/xpp and others run on it. It knows nothing of any of
// them. The test, in Python, is the kernel, the chips and the game; this program only stands between them and the library:
//
//   main.cpp       talks with the test: calls the functions that the test names, passes on what the library asks for meanwhile, and changes from one
//                  thread of the console to another when the test says so
//   memory.cpp     puts the console's memory at its addresses, and asks the test about each register of a chip
//   kernel.cpp     the functions of the kernel: each asks the test
//   short_addresses.cpp   the numbers for real addresses that a library has to keep in 32 bits
//   system_on_linux.cpp, system_on_windows.cpp   what main.cpp and memory.cpp ask of the system
//
// A library has a folder `console` of its own with the rest: a file with the functions that the test can name, such as usb_functions.cpp, and what it
// calls of the game and of libraries that are not built with it, mostly in others.cpp.
//
// Both sides speak in messages of one form, s_message, over the standard input and output. All memory of the console is shared with the test: what the
// kernel gives out, the stacks of the threads, and the variables of the library. So its contents need no messages.
//
// Which addresses who sees. The kernel, the chips and the runs of the test only know the addresses of the console, which have 32 bits; they are called
// numbers here. This program and the library only know real addresses. With 32 bits both are the same. With 64 bits the memory lies far above the first 4
// gigabytes, so that an address that somebody has cut leads nowhere, and the test turns one kind into the other, in what a message says and in the records in
// memory: native/system/tests/whole_addresses.py. This program does so only where it puts the memory in its place, with memory_at.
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
	_message_watch,          // from now on each look at the values[1] bytes at values[0] is told; values[2] = 0: no longer. It is sent back when that is so

	// from this program
	_message_done,           // a function that the test has called has come back with values[0]
	_message_ask,            // the library calls `name`, a function of the kernel, with `values`
	_message_read,           // it reads the register at values[0], values[1] bytes; the answer is what it gets
	_message_write,          // it has written values[2] to the register at values[0], values[1] bytes
	_message_look,           // it is about to read the watched memory at values[0]
	_message_data            // the bytes of _message_copy follow; values[2] is the address at which this program begins
};

struct s_message
{
	dword kind;
	dword thread;                 // from the test: which thread goes on; from this program: which one runs
	size_t values[k_most_values]; // numbers and real addresses
	char name[64];
};
CHECK_LAYOUT(sizeof(s_message) == 2 * sizeof(dword) + k_most_values * sizeof(size_t) + 64);

// ---- main.cpp

// Sends a message and does what the test says until it gives this thread its answer, which is returned. Before that other threads may run, and the
// test may have functions called on this one, such as the library's own for an interrupt.
size_t ask_test(s_message *message);

// Puts an argument behind those that a message has already. Where an address has 32 bits, a number of 64 is two values.
template <class t_argument> void add_argument(size_t *&end, t_argument argument)
{
	*end++ = (size_t)argument;
	if (sizeof(argument) > sizeof(size_t))
		*end++ = (size_t)((qword)argument >> 32);
}

// The library calls something that is not built here, a function of the kernel, of another library or of the game. The test gets the name and the arguments,
// up to k_most_values, and its answer is returned.
template <class... t_arguments> size_t ask(const char *name, t_arguments... arguments)
{
	s_message message = { _message_ask };
	size_t *end = message.values;
	const int in_this_order[] = { 0, (add_argument(end, arguments), 0)... };
	snprintf(message.name, sizeof(message.name), "%s", name);
	return ask_test(&message);
}

// Ends the program: says why, and a number in hexadecimal behind it.
void stop_with(const char *text, size_t number);

// ---- memory.cpp

// The memory of the console, by its numbers. The test has the same ones in native/system/tests/console_memory.py.
#define k_physical_address 0x80000000          // the 64 MB of the console
#define k_physical_size 0x4000000
#define k_heap_address 0x2000000               // what the kernel gives out besides, and what belongs to the game
#define k_heap_size 0x1000000
#define k_stacks_address 0xb1000000            // the stacks of the threads
#define k_stack_size 0x40000                   // of each
#define k_thread_storage 0x1000                // the upper end of it: there the console keeps the variables of the thread
#define k_most_threads 32
#define k_stack_of_chips 29                    // the number of the stack for what a chip calls while a thread touches one of its registers
#define k_processor_address 0x3fde0000         // the kernel's record of the processor, to which fs points on the console
#define k_processor_size 0x1000
#define k_executable_address 0x10000           // the header of the running program
#define k_executable_size 0x1000
#define k_callback_address 0x1f00000           // functions of the game that the library calls, 16 bytes each
#define k_callback_count 64

// The file that is shared with the test has it all, one region behind the other. Each begins at a multiple of 64 KB, because Windows wants that.
#define IN_THE_FILE(size) (((size) + 0xffff) & ~0xffffu)

// Where the memory really begins with 64 bits: a number is the distance from here. The stacks lie apart, because no library may have a short address (see
// native/include/short_addresses.h) of what is on a stack. The test has the same two in whole_addresses.py. Neither is a multiple of 4 gigabytes, because then
// the lower half of an address would be as good as its number, and both lie behind the memory that the address sanitizer needs for itself.
#define k_far_memory 0x300012340000
#define k_far_stacks 0x200012340000

// Returns the real address for a number: with 32 bits the same. Not for chips: the libraries reach their registers and their memory at fixed addresses.
inline byte *memory_at(dword number)
{
#if __SIZEOF_POINTER__ == 4
	return (byte *)number;
#else
	return (byte *)(number - k_stacks_address < k_most_threads * k_stack_size ? k_far_stacks : k_far_memory) + number;
#endif
}

// Puts the console's memory in its place. `more` says what there is besides the regions above, as texts. In the file the first three come behind the regions,
// in this order:
//
//   variables:404000-409000         pages of this program with variables of the library. With 64 bits they are counted from where the program begins
//   records:3000000-4000000         only with 64 bits: memory for records that are longer than on the console
//   memory:fd700000-fd800000        memory that a chip has
//   mirror:f0000000-f4000000        the first region of the file once more, at these addresses
//   registers:fed00000-fed01000     registers of a chip
void map_memory(int count, char **more);
size_t program_start();                        // the address from which the pages with variables are counted: 0 with 32 bits

// The functions that stand for those of the game, by their numbers from 0 on. With 32 bits their addresses say everything.
void *callback_at(dword which);
bool find_callback(const volatile void *function, dword *which);      // false for any other function

// ---- short_addresses.cpp

// Says that something of this program has a number, though it is not in the memory of the console: `size` bytes from `start` on. There are few such things,
// and only with 64 bits they need this.
struct c_known_numbers
{
	const byte *start;
	dword size, number;
	const c_known_numbers *next;
	c_known_numbers(const void *start, dword size, dword number);
};

// ---- system_on_linux.cpp, system_on_windows.cpp

void free_addresses(char **arguments);         // sees to it that nothing of the system lies where the console has its memory
size_t first_address();                        // where this program begins
void open_shared_memory(const char *path);     // the file that this program and the test share
bool share_memory(void *place, dword size, dword offset);            // puts a part of it at an address; false if something else is there
void share_variables(byte *place, dword size, dword offset);         // the same for pages of this program: the file gets what they hold
void variables_to_file();                      // before the test looks into the file: what the library has written into these pages is there now,
void variables_from_file();                    // and after that: what the test has written is in the pages
bool make_code_page(void *place);              // a page for a few instructions

// The threads of the console, by their numbers: for the system all of them are one.
void make_context(dword thread, void *stack, dword size, void (*begin)());         // `begin` runs on this stack when the thread is changed to
void change_context(dword from, dword to);     // comes back when somebody changes to `from` again
struct s_own_variables { byte *address; dword size; };
s_own_variables own_variables();               // where the variables lie of which each thread of the system has its own

// ---- the functions that the test can name. Each library has a list of its own

// Calls a function with the values of a message.
typedef size_t (*t_caller)(void *function, const size_t *values);

struct s_function { const char *name; void *function; t_caller caller; };

// Puts a list in front of those that are known already.
struct c_known_functions
{
	const s_function *functions;
	dword count;
	const c_known_functions *next;
	c_known_functions(const s_function *functions, dword count);
};

#if __SIZEOF_POINTER__ == 4 && !defined(__arm__)
// All arguments are dwords on the stack, and the caller takes them off: so it does no harm that a function gets more than it has parameters, and its
// declaration need not name them.
inline size_t call_with_dwords(void *function, const size_t *v)
{
	typedef dword (*t_function)(dword, dword, dword, dword, dword, dword, dword, dword, dword, dword, dword, dword, dword, dword);
	return ((t_function)function)(v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10], v[11], v[12], v[13]);
}
#define CALLER_OF(name) call_with_dwords
#else
#include "typed_calls.h"
#define CALLER_OF(name) caller_of(name)
#endif
#define FUNCTION_CALLED(text, name) { text, (void *)name, CALLER_OF(name) }
#define FUNCTION(name) FUNCTION_CALLED(#name, name)
#define KNOWN_FUNCTIONS(list) static c_known_functions g_known_##list(list, sizeof(list) / sizeof(list[0]));
