// A network chip in software, for the library's own driver (src/xnet/chip.cpp). It does as much of the real one as that driver uses: it reads the blocks
// of the packets that go out, fills those for packets that come in, and asks for attention with interrupts. xnet.h names its registers. A console
// has it in place of the driver of cable_driver.cpp if the test says so (s_console_setup::chip). Begin with network_chip_work.
//
// The library reaches the registers at a fixed address, 0xfef00000. Some change by themselves when they are written, so somebody has to notice each
// access: on Linux native/console/registers_on_linux.cpp, in the emulator original_console.py. The values are in g_chip_registers.
#include "console.h"
#include "registers.h"

extern "C" { dword g_chip_registers[k_chip_register_count]; }

enum                              // bits of k_chip_interrupts that xnet.h has no name for, because the library does the same for all of them
{
	k_interrupt_received = 2,
	k_interrupt_sent = 0x10,
};
enum { k_cable_changed = 8 };     // in k_chip_cable_change
enum { k_interrupt_line = 4 };    // on which it interrupts, k_chip_interrupt_line in src/xnet/chip.cpp

dword g_send_place, g_receive_place;    // not static, so that original_console.py finds them: numbers of the blocks that are next in both rings
static int64 g_line_free;         // when the last packet has left

static dword &chip_register(dword offset) { return g_chip_registers[offset / sizeof(dword)]; }

static s_chip_block *block_of(dword list, dword place)
{
	return FROM_SHORT_ADDRESS(s_chip_block, chip_register(list)) + place;
}

const dword k_chip_registers = 0xfef00000;        // their address

bool network_chip_start()
{
#ifndef k_around_the_original
	return map_registers(k_chip_registers, sizeof(g_chip_registers));
#else
	return true;
#endif
}

dword network_chip_read(dword address) { return chip_register(address - k_chip_registers); }

// Takes what the library writes into a register. Of the first four only those bits are cleared that are written as ones.
void network_chip_written(dword address, dword value)
{
	dword offset = address - k_chip_registers;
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
void network_chip_work()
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
			memcpy(frame + size, FROM_SHORT_ADDRESS(byte, block->address), part);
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

int64 network_chip_next_time() { return g_line_free != 0 ? g_line_free : k_no_time; }

// An interrupt stays until the library has cleared it, or switches it off.
dword network_chip_interrupt()
{
	return chip_register(k_chip_interrupts) & chip_register(k_chip_interrupt_mask) ? 1u << k_interrupt_line : 0;
}

// A packet comes in: takes it if it is for this console or for everybody.
void network_chip_receives(const void *data, dword size)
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
		memcpy(FROM_SHORT_ADDRESS(byte, block->address), data, size);
		block->control = size | k_block_last;
		g_receive_place = g_receive_place == chip_register(k_chip_block_counts) >> 16 ? 0 : g_receive_place + 1;
		chip_register(k_chip_interrupts) |= k_interrupt_received;
	}
	run_interrupts();
}

void network_chip_cable_changes()
{
	chip_register(k_chip_cable_change) |= k_cable_changed;
	chip_register(k_chip_interrupts) |= k_interrupt_cable;
	run_interrupts();
}

// The function of the kernel that only a driver for this chip asks for.
extern "C" NTSTATUS NTAPI PhyInitialize(BOOLEAN, PVOID) { return STATUS_SUCCESS; }
