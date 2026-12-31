// The console of usb_console.h: its memory, its chip at the address where the library looks for it, and what this library asks of the kernel besides
// native/console.
#include <stdio.h>
#include "kernel.h"
#include "registers.h"
#include "usb_chip.h"
#include "usb_console.h"
#include "win32_values.h"
#include "short_addresses.h"
#include "media_objects.h"

enum
{
	k_pages_size = 0x40000, k_pool_size = 0x40000,     // the library takes about 90,000 bytes
	k_usb_line = 1,                                    // on which the chip interrupts
	k_samples_per_frame = 48,                          // that the sound chip plays in a millisecond
};
const dword k_sound_registers = 0xfe802000;            // of the sound chip. The library looks at one of them, its clock, to keep headsets in step
const dword k_sound_clock = k_sound_registers + 0xc;
const int64 k_start_of_time = 127444320000000000LL;    // a day in 2004, in units of 100 ns since 1601

static byte g_memory[k_pages_size + k_pool_size] __attribute__((aligned(PAGE_SIZE)));
static s_usb_chip g_usb;
extern dword g_start_page_left;                        // of the library: how much is free at the end of the console's first page, at 0x80000000

void stop_with(const char *why, dword value)
{
	fprintf(stderr, "%s %x\n", why, (unsigned int)value);
	__builtin_trap();
}

// ---- the chip

// Where the chip can read and write. With 32 bits that is any memory of the program. With 64 its numbers lead 1 gigabyte in front of the memory of the console
// and as far behind it: there are the variables of the program. Some of the library have to be, into which a gamepad says what it is.
s_stretch memory_with_numbers()
{
#if __SIZEOF_POINTER__ == 4
	return { 0, 0xffffffff, 0 };
#else
	return { g_memory - 0x40000000, 0x80000000, PAGE_SIZE };
#endif
}
dword physical_address(const void *address) { return SHORT_ADDRESS(address); }
static byte *memory_of_chip(unsigned int address) { return FROM_SHORT_ADDRESS(byte, address); }

dword register_read(dword address, dword)
{
	return address == k_sound_clock ? g_usb.frames * k_samples_per_frame : usb_chip_read(&g_usb, address - k_usb_registers_at);
}
void register_written(dword address, dword, dword value) { usb_chip_write(&g_usb, address - k_usb_registers_at, value); }
void memory_looked_at(size_t) {}

// ---- what the kernel asks of the chips of a console

void devices_work()
{
	while ((int64)g_usb.frames * k_100ns_per_millisecond < kernel_time())
	{
		usb_chip_frame(&g_usb);
		if (g_usb.trouble != 0)
			stop_with(g_usb.trouble, 0);
	}
}
int64 devices_next_time() { return (int64)(g_usb.frames + 1) * k_100ns_per_millisecond; }
dword devices_interrupt() { return usb_chip_interrupts(&g_usb) << k_usb_line; }

// ---- for the program

void gamepads_start()
{
	const s_console_memory memory = { g_memory, k_pages_size, g_memory + k_pages_size, k_pool_size };

	g_usb.memory = memory_of_chip;
	usb_chip_start(&g_usb);
	if (!map_registers(k_usb_registers_at, k_usb_register_space) || !map_registers(k_sound_registers, PAGE_SIZE))
		stop_with("something else is where the registers of the chips belong", 0);
	kernel_start(&memory, k_start_of_time, 0);
	g_start_page_left = 0;                             // a program has no such page: the library asks the kernel instead
}

void gamepads_pass_time(dword milliseconds) { kernel_pass_time(milliseconds * k_100ns_per_millisecond); }

// What is to be done on the thread, and whether that is over.
struct s_work { void (*function)(void *); void *argument; bool is_done; };

static void do_work(void *parameter)
{
	s_work *work = (s_work *)parameter;

	work->function(work->argument);
	work->is_done = true;
}

void gamepads_wait_for(void (*function)(void *), void *argument)
{
	s_work work = { function, argument, false };

	kernel_start_thread(do_work, &work);
	while (!work.is_done)
		kernel_run(kernel_time() + k_100ns_per_millisecond);
}

void gamepad_plug(dword slot, bool is_there)
{
	usb_gamepad_plug(&g_usb, USB_PORT_OF_SLOT(slot), is_there);
	run_interrupts();
}

void gamepad_press(dword slot, const s_gamepad_data *data)
{
	CHECK_SIZE(s_gamepad_data, k_usb_gamepad_data);
	usb_gamepad_press(&g_usb, USB_PORT_OF_SLOT(slot), (const byte *)data);
}

void gamepad_motors(dword slot, word *left, word *right)
{
	*left = g_usb.gamepads[USB_PORT_OF_SLOT(slot)].motors[0];
	*right = g_usb.gamepads[USB_PORT_OF_SLOT(slot)].motors[1];
}

// ---- the kernel: what native/console does not have, because only this library asks for it

extern "C"
{
	XBOX_HARDWARE_INFO XboxHardwareInfo;               // no hub between the chip and the ports

	PVOID NTAPI MmAllocateContiguousMemory(SIZE_T size) { return MmAllocateContiguousMemoryEx(size, 0, 0xffffffff, 0, PAGE_READWRITE); }
	VOID NTAPI MmLockUnlockPhysicalPage(ULONG_PTR, BOOLEAN) {}
	ULONG NTAPI MmQueryAddressProtect(PVOID) { return PAGE_READWRITE; }
	VOID NTAPI MmSetAddressProtect(PVOID, ULONG, ULONG) {}
	BOOLEAN NTAPI HalIsResetOrShutdownPending() { return 0; }

	NTSTATUS NTAPI KeDelayExecutionThread(KPROCESSOR_MODE, BOOLEAN, PLARGE_INTEGER interval)
	{
		kernel_pass_time((dword)-interval->QuadPart);  // a time from now on is below 0
		return STATUS_SUCCESS;
	}

	VOID NTAPI RtlInitAnsiString(PANSI_STRING text, PCSZ from)
	{
		text->Buffer = (PCHAR)from;
		text->Length = from ? (USHORT)strlen(from) : 0;
		text->MaximumLength = from ? text->Length + 1 : 0;
	}

	// ---- the base library

	void *__stdcall XMemAlloc(unsigned long size, unsigned long) { return ExAllocatePoolWithTag(size, k_program_tag); }
	void __stdcall XMemFree(void *memory, unsigned long) { ExFreePool(memory); }
	void __stdcall XAutoPowerDownResetTimer() {}       // somebody plays, so the console does not switch itself off: a PC does not do so anyway
}

// The library cuts some memory into pieces itself. Its tests ask here what is in them (`asked` in native/build.py), a program does not need to.
extern "C" void *__real_usb_allocate_at_start(dword size, dword tag);
extern "C" void *__wrap_usb_allocate_at_start(dword size, dword tag) { return __real_usb_allocate_at_start(size, tag); }

// ---- memory units and headsets, which the chip does not have: the library never gets as far as these

#define NOT_HERE(head) head { stop_with("there are no memory units and no headsets here", 0); __builtin_unreachable(); }
extern "C"
{
	NTSTATUS NTAPI IoCreateDevice(PDRIVER_OBJECT, ULONG, PSTRING, DEVICE_TYPE, BOOLEAN, PDEVICE_OBJECT *) { return STATUS_NO_MEMORY; }
	NOT_HERE(ULONG NTAPI RtlNtStatusToDosError(NTSTATUS))
	NOT_HERE(VOID FASTCALL IofCompleteRequest(PIRP, CCHAR))
	NOT_HERE(NTSTATUS NTAPI IoInvalidDeviceRequest(PDEVICE_OBJECT, PIRP))
	NOT_HERE(VOID NTAPI IoMarkIrpMustComplete(PIRP))
	NOT_HERE(VOID NTAPI IoStartNextPacket(PDEVICE_OBJECT))
	NOT_HERE(VOID NTAPI IoStartPacket(PDEVICE_OBJECT, PIRP, PULONG))
	NOT_HERE(NTSTATUS NTAPI IoSynchronousDeviceIoControlRequest(ULONG, PDEVICE_OBJECT, PVOID, ULONG, PVOID, ULONG, PULONG, BOOLEAN))
	NOT_HERE(NTSTATUS NTAPI IoSynchronousFsdRequest(ULONG, PDEVICE_OBJECT, PVOID, ULONG, PLARGE_INTEGER))
}
NOT_HERE(void __stdcall sound_packet_begin(const s_media_packet *))
NOT_HERE(void __stdcall sound_packet_finish(const s_media_packet *, dword, packet_function, void *, dword))
