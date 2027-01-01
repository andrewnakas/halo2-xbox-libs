// What this console asks of Linux: memory at certain addresses, shared with the test, and more than one thread inside of one. Begin with
// free_addresses, which main calls after reading the tables.
#include <errno.h>
#include <stdio.h>
#include "linux_functions.h"
#include "console.h"
#include "registers.h"

// Linux puts its own things at addresses that change from run to run, now and then where the console has its memory. With 32 bits this program tries
// to restart without address randomization. With 64 bits it leaves the setting alone.
void free_addresses(char **arguments)
{
	if (sizeof(void *) == 8)
		return;
	int old = personality(0xffffffff);
	if (!(old & ADDR_NO_RANDOMIZE) && personality(old | ADDR_NO_RANDOMIZE) != -1)
		execv("/proc/self/exe", arguments);
}

extern "C" byte __executable_start;            // from the linker
size_t first_address() { return (size_t)&__executable_start; }

// ---- memory

static int g_file;                             // with the memory of the console

void open_shared_memory(const char *path)
{
	g_file = open(path, O_RDWR);
	if (g_file < 0)
		stop_with("the shared file cannot be opened: error", errno);
}

bool share_memory(void *place, dword size, dword offset)
{
	const int k_how = (size_t)place <= 0xffffffff ? k_place_of_a_chip : MAP_FIXED_NOREPLACE;
	return mmap(place, size, PROT_READ | PROT_WRITE, k_how | MAP_SHARED, g_file, offset) == place;
}

#if __SIZEOF_POINTER__ == 8
// These two ask the system without the C library, because the address sanitizer listens there. It has closed the gaps between variables, and they shall stay
// closed: so it takes the first one for a mistake, and would open them for the second one.
static ssize_t write_to_file(const byte *from, dword size, dword offset) { return syscall(SYS_pwrite64, g_file, from, (size_t)size, (size_t)offset); }
static bool put_file(byte *place, dword size, dword offset)
{
	return syscall(SYS_mmap, place, (size_t)size, PROT_READ | PROT_WRITE, MAP_FIXED | MAP_SHARED, g_file, (size_t)offset) == (ssize_t)place;
}
#else
static ssize_t write_to_file(const byte *from, dword size, dword offset) { return pwrite(g_file, from, size, offset); }
static bool put_file(byte *place, dword size, dword offset)
{
	return mmap(place, size, PROT_READ | PROT_WRITE, MAP_FIXED | MAP_SHARED, g_file, offset) == place;
}
#endif

// Writes what the pages hold to the file, and puts the file in their place. Where nothing is yet, as in a page with variables of the game alone, the file
// gives zeros.
void share_variables(byte *place, dword size, dword offset)
{
	for (dword at = 0; at < size; at += k_page)
		if (write_to_file(place + at, k_page, offset + at) != k_page && errno != EFAULT)
			stop_with("these variables cannot be shared:", (size_t)(place + at));
	if (!put_file(place, size, offset))
		stop_with("these variables cannot be shared:", (size_t)place);
}

// The pages with variables are the file, so nothing has to be done for a message.
void variables_to_file() {}
void variables_from_file() {}

bool make_code_page(void *place)
{
	const int k_all = PROT_READ | PROT_WRITE | PROT_EXEC;
	return mmap(place, k_page, k_all, MAP_FIXED_NOREPLACE | MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) == place;
}

// ---- threads

static ucontext_t g_contexts[k_most_threads];

void make_context(dword thread, void *stack, dword size, void (*begin)())
{
	getcontext(&g_contexts[thread]);
	g_contexts[thread].uc_stack.ss_sp = stack;
	g_contexts[thread].uc_stack.ss_size = size;
	g_contexts[thread].uc_link = 0;
	makecontext(&g_contexts[thread], begin, 0);
}

void change_context(dword from, dword to) { swapcontext(&g_contexts[from], &g_contexts[to]); }

static s_own_variables g_own;

// The variables of which a thread has its own are the program's segment PT_TLS. On an x86 they end where the pointer of the thread points; on an ARM they
// begin behind the two addresses that stand there.
static int find_own(dl_phdr_info *info, size_t, void *)
{
	for (int i = 0; i < info->dlpi_phnum; i++)
		if (info->dlpi_phdr[i].p_type == PT_TLS)
		{
			dword align = info->dlpi_phdr[i].p_align;
			g_own.size = info->dlpi_phdr[i].p_memsz;
#if defined(__aarch64__) || defined(__arm__)
			const dword k_two_addresses = 2 * sizeof(void *);
			g_own.address = (byte *)__builtin_thread_pointer() + MAX(align, k_two_addresses);
#else
			g_own.address = (byte *)__builtin_thread_pointer() - ((g_own.size + align - 1) & ~(align - 1));
#endif
		}
	return 1;
}

s_own_variables own_variables()
{
	dl_iterate_phdr(find_own, 0);
	return g_own;
}
