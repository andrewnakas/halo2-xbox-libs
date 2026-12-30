// A network chip in software, for the library's own driver (src/xnet/chip.cpp). It does as much of the real one as that driver uses: it reads the blocks
// of the packets that go out, fills those for packets that come in, and asks for attention with interrupts. xnet.h names its registers. A console
// has it in place of the driver of cable_driver.cpp if the test says so (s_console_setup::chip). Begin with chip_works.
//
// The library reaches the registers at a fixed address, 0xfef00000. Some change by themselves when they are written, so somebody has to notice each
// access: on Linux registers_on_linux.cpp, in the emulator original_console.py. Both keep the values in g_chip_registers, where this file finds them.
#include "console.h"

extern "C" { dword g_chip_registers[k_chip_register_count]; }

enum                              // bits of k_chip_interrupts that xnet.h has no name for, because the library does the same for all of them
{
	k_interrupt_received = 2,
	k_interrupt_sent = 0x10,
};
enum { k_cable_changed = 8 };     // in k_chip_cable_change

static KINTERRUPT *g_interrupt;   // the one that the library has connected
dword g_send_place, g_receive_place;    // not static, so that original_console.py finds them: numbers of the blocks that are next in both rings
static int64 g_line_free;         // when the last packet has left

static dword &chip_register(dword offset) { return g_chip_registers[offset / sizeof(dword)]; }

static s_chip_block *block_of(dword list, dword place)
{
	return (s_chip_block *)chip_register(list) + place;    // physical addresses are the usual ones here
}

// Called after the library has written to a register. The first four only lose the bits that are written as ones.
extern "C" void chip_register_written(dword offset, dword value)
{
	if (offset == k_chip_interrupts || offset == k_chip_cable_change || offset == k_chip_send_status || offset == k_chip_receive_status)
		chip_register(offset) &= ~value;
	else
		chip_register(offset) = value;
	if (offset == k_chip_command && (value & k_command_stop))
		chip_register(offset) |= k_command_stopped;
	if (offset == k_chip_command && (value & k_command_reset))
		g_send_place = g_receive_place = 0;
}

// Sends the packets whose time has come. The next one begins when the one before it has left.
static void send_packets()
{
	static byte frame[2048];
	while (chip_register(k_chip_send) && chip_register(k_chip_send_blocks) != 0)
	{
		dword last_place = chip_register(k_chip_block_counts) & 0xffff;
		dword size = 0, place = g_send_place;
		s_chip_block *block;
		do                            // a packet may lie in several blocks
		{
			block = block_of(k_chip_send_blocks, place);
			if (!(block->control & k_block_chip))
				return;
			dword part = (block->control & k_block_size) + 1;
			if (size + part > sizeof(frame))
				stop_with("a packet this long goes to the chip", size + part);
			memcpy(frame + size, (void *)block->address, part);
			size += part;
			place = place == last_place ? 0 : place + 1;
		}
		while (!(block->control & k_block_last));
		if (g_line_free == 0)
			g_line_free = kernel_time() + WIRE_BITS(size) / k_bits_per_100ns + 1;
		if (g_line_free > kernel_time())
			return;
		g_line_free = 0;
		if (cable_is_in())
			frame_goes_out(frame, size);
		for (; g_send_place != place; g_send_place = g_send_place == last_place ? 0 : g_send_place + 1)
			block_of(k_chip_send_blocks, g_send_place)->control &= ~k_block_chip;
		chip_register(k_chip_interrupts) |= k_interrupt_sent;
	}
}

// Lets the chip work, up to the present time: the kernel calls this whenever it has the processor, and while the library waits for the chip.
void chip_works()
{
	send_packets();
	// an interrupt stays until the library has cleared it, or switches it off
	while (g_interrupt != 0 && (chip_register(k_chip_interrupts) & chip_register(k_chip_interrupt_mask)))
	{
		byte level = g_interrupt_level;
		g_interrupt_level = (byte)g_interrupt->Irql;
		((PKSERVICE_ROUTINE)g_interrupt->ServiceRoutine)(g_interrupt, g_interrupt->ServiceContext);
		KfLowerIrql(level);           // and now the deferred call runs that the library has queued
	}
}

// Returns when the chip has something to do by itself.
int64 chip_next_time()
{
	return g_line_free != 0 ? g_line_free : k_no_time;
}

// A packet comes in: takes it if it is for this console or for everybody.
void chip_receives(const void *data, dword size)
{
	const s_ethernet_header *header = (const s_ethernet_header *)data;
	if (!chip_register(k_chip_receive) || !cable_is_in() || size > chip_register(k_chip_largest_packet))
		return;
	if (!MAC_IS_EVERYBODY(header->destination) && (*(const dword *)header->destination.bytes != chip_register(k_chip_mac_low)
		|| *(const word *)&header->destination.bytes[4] != (word)chip_register(k_chip_mac_high)))
		return;
	s_chip_block *block = block_of(k_chip_receive_blocks, g_receive_place);
	if (!(block->control & k_block_chip))
		chip_register(k_chip_interrupts) |= k_interrupt_no_buffers;    // the packet is lost
	else
	{
		memcpy((void *)block->address, data, size);
		block->control = size | k_block_last;
		g_receive_place = g_receive_place == chip_register(k_chip_block_counts) >> 16 ? 0 : g_receive_place + 1;
		chip_register(k_chip_interrupts) |= k_interrupt_received;
	}
	chip_works();
}

void chip_cable_changes()
{
	chip_register(k_chip_cable_change) |= k_cable_changed;
	chip_register(k_chip_interrupts) |= k_interrupt_cable;
	chip_works();
}

// ---- the functions of the kernel that only a driver for this chip asks for

extern "C"
{
	NTSTATUS NTAPI PhyInitialize(BOOLEAN, PVOID) { return STATUS_SUCCESS; }

	ULONG NTAPI HalGetInterruptVector(ULONG line, PKIRQL level)
	{
		*level = (KIRQL)(26 - line);
		return line + 0x30;
	}

	VOID NTAPI KeInitializeInterrupt(PKINTERRUPT interrupt, PKSERVICE_ROUTINE routine, PVOID context, ULONG, KIRQL level, KINTERRUPT_MODE, BOOLEAN)
	{
		memset(interrupt, 0, sizeof(*interrupt));
		interrupt->ServiceRoutine = (PVOID)routine;
		interrupt->ServiceContext = context;
		interrupt->Irql = level;
	}

	BOOLEAN NTAPI KeConnectInterrupt(PKINTERRUPT interrupt)
	{
		interrupt->Connected = 1;
		g_interrupt = interrupt;
		return TRUE;
	}

	BOOLEAN NTAPI KeDisconnectInterrupt(PKINTERRUPT interrupt)
	{
		interrupt->Connected = 0;
		g_interrupt = 0;
		return TRUE;
	}

	// Memory in one piece, at the start of a page. There is room for the one that the library asks for.
	enum { k_contiguous_size = 0x10000 };
	static byte g_contiguous[k_contiguous_size] __attribute__((aligned(PAGE_SIZE)));
	static bool g_contiguous_used;

	PVOID NTAPI MmAllocateContiguousMemoryEx(SIZE_T size, ULONG_PTR, ULONG_PTR, ULONG_PTR, ULONG)
	{
		if (g_contiguous_used || size > k_contiguous_size)
			stop_with("there is no room for so much memory in one piece", size);
		g_contiguous_used = true;
		return g_contiguous;
	}

	VOID NTAPI MmFreeContiguousMemory(PVOID memory)
	{
		if (memory != g_contiguous || !g_contiguous_used)
			stop_with("this is no memory in one piece that could be freed", (dword)memory);
		g_contiguous_used = false;
	}

	ULONG_PTR NTAPI MmGetPhysicalAddress(PVOID address) { return (ULONG_PTR)address; }
	VOID NTAPI MmLockUnlockBufferPages(PVOID, SIZE_T, BOOLEAN) {}    // memory never moves here
}
