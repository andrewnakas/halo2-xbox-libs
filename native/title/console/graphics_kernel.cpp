// What only the graphics library asks of the kernel, and of the base library of the console: memory by its attributes, the video encoder, which half of a
// picture is shown, the clock of the processor. native/d3d8/tests/graphics_console.py has the same for the tests of that library, with a word on each.
#include "devices.h"
#include "conio.h"
#include "title_memory.h"

// ---- memory

extern "C"
{
	void *__stdcall XMemAllocDefault(unsigned long size, unsigned long attributes)
	{
		void *memory;
		if (attributes & k_attribute_physical)         // whole pages, which a chip can read
		{
			dword alignment = attributes >> k_attribute_alignment_shift & k_attribute_alignment_mask;
			memory = MmAllocateContiguousMemoryEx(size, 0, 0xffffffff, alignment > 1 ? 1 << alignment : PAGE_SIZE, PAGE_READWRITE);
		}
		else
			memory = ExAllocatePoolWithTag(size, attributes & 0xffff);
		if (memory != 0 && (attributes & k_attribute_zero))
			memset(memory, 0, size);
		return memory;
	}

	void __stdcall XMemFreeDefault(void *memory, unsigned long attributes)
	{
		if (memory == 0)
			return;
		if (attributes & k_attribute_physical)
			MmFreeContiguousMemory(memory);
		else
			ExFreePool(memory);
	}

	// The end of the memory belongs to the graphics chip from now on. Returns the address behind it; `padding` gets how much lies behind that.
	PVOID NTAPI MmClaimGpuInstanceMemory(SIZE_T, SIZE_T *padding)
	{
		*padding = k_top_for_graphics - k_instance_size;
		return memory_at(k_memory) + 0x4000000 - *padding;
	}

	VOID NTAPI MmPersistContiguousMemory(PVOID, SIZE_T, BOOLEAN) {}            // whether it outlives a restart, which does not come here

	// ---- the display

	ULONG HalBootSMCVideoMode;    // the kind of video cable, for the sound library: whether the sound goes through it

	VOID NTAPI AvSendTVEncoderOption(PVOID, ULONG option, ULONG, ULONG *result)
	{
		const ULONG k_settings = 6, k_ordinary_cable = 0x400101;           // that question asks for cable, region and modes: America, 60 hertz
		if (result != 0)
			*result = option == k_settings ? k_ordinary_cable : graphics_shows_second_half();
	}

	// Switches the display to another mode, in steps, one after each retrace. Returns the next step, 0 = done.
	ULONG NTAPI AvSetDisplayMode(PVOID, ULONG step, ULONG, ULONG, ULONG, ULONG) { return step < 2 ? step + 1 : 0; }

	static PVOID g_saved_picture;
	PVOID NTAPI AvGetSavedDataAddress() { return g_saved_picture; }
	VOID NTAPI AvSetSavedDataAddress(PVOID address) { g_saved_picture = address; }

	VOID NTAPI HalReadWritePCISpace(ULONG, ULONG, ULONG, PVOID buffer, ULONG size, BOOLEAN write)            // the settings that the bus has of the chip
	{
		if (!write)
			memset(buffer, 0, size);
	}

	// ---- texts for a debugger, which is not here

	ULONG CDECL DbgPrint(const char *, ...) { return 0; }
	ULONG CDECL DbgPrint_36d1e2(const char *) { return 0; }
}

void debugger_stops() {}

// ---- clocks, which only the tool that films a game asks for

extern "C"
{
	int __stdcall QueryPerformanceCounter(LARGE_INTEGER *count) { count->QuadPart = KeQueryPerformanceCounter(); return 1; }
	int __stdcall QueryPerformanceFrequency(LARGE_INTEGER *count) { count->QuadPart = KeQueryPerformanceFrequency(); return 1; }
}

// ---- instructions and ports of the processor

unsigned int read_processor_clock() { return (dword)(kernel_time() * 733 / 10); }                  // it counts 733 times in a microsecond
const dword k_second_half = 0x20;                      // bit of the only port that the library reads: the display draws the second half of its lines
unsigned int _inp(unsigned short) { return graphics_shows_second_half() ? k_second_half : 0; }
unsigned int _outp(unsigned short, unsigned int value) { return value; }
