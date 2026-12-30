// The driver: starting and stopping the graphics chip, objects in its instance memory, tiles, and the alarms of its timer. Begin with
// s_miniport::start. It returns 0 if the kernel does not connect the interrupt. The other functions here that return an int always return 1.
// @flags /O1 /Oi /Ob1 /Gz
#include "d3d8_miniport.h"
#include <conio.h>
#pragma intrinsic(_outp)

// Fills a gamma table with values that change nothing: 0 to 255 for red, green and blue.
__forceinline void fill_gamma(byte *gamma)
{
	for (dword i = 0; i < k_gamma_entries; i++)
	{
		gamma[i] = (byte)i;
		gamma[i + k_gamma_entries] = (byte)i;
		gamma[i + 2 * k_gamma_entries] = (byte)i;
	}
}

// Fills in a kernel event by hand: the kind that stays signaled until it is reset, its size in dwords, signaled, and no thread waits. A macro,
// because an inline function gives other code.
#define SET_UP_EVENT(event) \
	{ \
		event.type = NotificationEvent; \
		event.size = sizeof(s_event) / 4; \
		event.signaled = 1; \
		event.waiting.next = event.waiting.previous = &event.waiting; \
	}

// Starts the driver: events, registers, interrupt, shutdown notice, the units of the chip, gamma tables. Returns 1, or 0 if the kernel does not
// connect the interrupt; then the chip is not started. The caller does not look at the result.
// @retail 0x3fe005
int s_miniport::start()
{
	KeInitializeDpc((PKDPC)deferred_call, (PKDEFERRED_ROUTINE)d3d_handle_deferred, this);
	SET_UP_EVENT(fence_event)
	SET_UP_EVENT(retrace_event)
	// the chip, its interrupt, and the notice when the console is restarted or switched off
	if (!map_registers())
		return 0;
	if (!read_identity())
		return 0;
	dword level;
	dword vector = HalGetInterruptVector(k_chip_interrupt, (PKIRQL)&level);
	KeInitializeInterrupt((PKINTERRUPT)interrupt, (PKSERVICE_ROUTINE)d3d_handle_interrupt, this, vector, (KIRQL)level, LevelSensitive, 1);
	if (!KeConnectInterrupt((PKINTERRUPT)interrupt))
		return 0;
	shutdown_priority = 0;
	shutdown_routine = (void *)d3d_shut_down;
	HalRegisterShutdownNotification((PHAL_SHUTDOWN_REGISTRATION)&shutdown_routine, 1);
	// the units with their first values, and gamma tables that change nothing
	if (!start_units())
		return 0;
	for (dword table = 0; table < 2; table++)
	{
		fill_gamma(gamma[table]);
	}
	_outp(k_field_port, 1);      // what writing to this port does is not known
	dword value;      // sets the five bits from 24 on; what they do is not known
	HalReadWritePCISpace(k_chip_bus, k_chip_slot, k_pci_own, &value, 4, 0);
	((byte *)&value)[3] |= 0x1f;
	HalReadWritePCISpace(k_chip_bus, k_chip_slot, k_pci_own, &value, 4, 1);
	interrupts_enabled = 1;
	if (!enable_units())
		return 0;
	return 1;
}

// Finds the chip's registers and keeps its display and timer from interrupting. Always returns 1.
// @retail 0x3fe165
int s_miniport::map_registers()
{
	registers = (s_registers *)k_chip_address;
	// bit 2 of the PCI command: the chip may read memory itself
	WRITE(k_chip_address, NV_PBUS_PCI_NV_1, REGISTER(k_chip_address, NV_PBUS_PCI_NV_1) | 4);
	WRITE(k_chip_address, NV_PCRTC_INTR_EN_0, 0);
	WRITE(k_chip_address, NV_PTIMER_INTR_EN_0, 0);
	return 1;
}

// Reads number, revision and memory size (bytes) of the chip. Always returns 1.
// @retail 0x3fe190
int s_miniport::read_identity()
{
	s_registers *registers = this->registers;
	dword value = REGISTER(registers, NV_PBUS_PCI_NV_0);
	chip_id = value >> 16 & 0xfffc;
	value = REGISTER(registers, NV_PBUS_PCI_NV_2);
	revision = value & 0xff;
	value = REGISTER(registers, NV_PFB_CSTATUS);
	memory_size = value;
	crystal_rate = k_crystal_rate;
	return 1;
}

// Gives the units of the chip their first values: clocks, timer, instance memory, display, video overlay, queue. Always returns
// 1.
// @retail 0x3fe1d3
int s_miniport::start_units()
{
	s_registers *registers = this->registers;
	WRITE(registers, k_pbus_pci_rom, 0);
	WRITE(registers, k_pbus_pci_latency, k_longest_pci_latency);
	switch_on_and_read_clocks();
	allowed_interrupts = 1;      // those of the hardware
	WRITE(registers, NV_PTIMER_NUMERATOR, 56966);      // with these two the timer counts nanoseconds
	WRITE(registers, NV_PTIMER_DENOMINATOR, 7629);
	WRITE(registers, NV_PTIMER_ALARM_0, 0xffffffff);
	claim_instance_memory();
	start_display();
	reset_gamma(0);
	reset_overlay();
	graphics_channel = k_no_channel;
	clear_context_table();
	reset_fifo();
	return 1;
}

// Starts the graphics engine and the queue and allows their interrupts. Always returns 1.
// @retail 0x3fe254
int s_miniport::enable_units()
{
	s_registers *registers = this->registers;
	dword value = REGISTER(registers, k_pbus_pci_own);      // switches two bits off and as they were again; what they do is not known
	WRITE(registers, k_pbus_pci_own, value & 0xfffffcff);
	WRITE(registers, k_pbus_pci_own, value);
	WRITE(registers, NV_PMC_ENABLE, 0xffffffff);
	WRITE(registers, NV_PMC_INTR_EN_0, allowed_interrupts);
	s_registers *display = this->registers;
	WRITE(display, NV_PCRTC_INTR_0, 1);
	WRITE(display, NV_PCRTC_INTR_EN_0, 1);
	WRITE(registers, NV_PTIMER_TIME_0, 0);
	WRITE(registers, NV_PTIMER_TIME_1, 0);
	WRITE(registers, NV_PGRAPH_FIFO, 0);
	start_graphics();
	WRITE(registers, NV_PGRAPH_INTR, 0xffffffff);
	WRITE(registers, NV_PGRAPH_INTR_EN, 0xffffffff);
	start_fifo();
	WRITE(registers, NV_PFIFO_INTR_0, 0xffffffff);
	WRITE(registers, NV_PFIFO_INTR_EN_0, fifo_interrupts);
	retrace_interval = 0;
	next_alarm = -1;
	user_alarm = -1;
	return 1;
}

// Fills a gamma table with values that change nothing.
// @retail 0x3fe2f3
void s_miniport::reset_gamma(dword index)
{
	fill_gamma(gamma[index]);
}

#define k_place_processor 1     // an address of the processor in physical memory, PCI for the chip
#define k_place_chip 2          // an address as the chip counts its memory
#define k_place_agp 3           // in the AGP window; no call of d3d_split_address asks for it
#define k_agp_window 0x40000000

// Turns an address into the one that the chip needs, and says in what kind of memory that is (k_place_). With `agp` it is an address of the AGP
// window, a second way to the memory that the console does not use.
// @retail 0x3fe32d
void __stdcall d3d_split_address(dword address, dword *base, dword *place, dword agp)
{
	if (agp)
	{
		*base = address & k_physical_bits | k_agp_window;
		*place = k_place_agp;
	}
	else if ((address & 0xf0000000) != k_cached_address)
	{
		*base = address;
		*place = k_place_chip;
	}
	else
	{
		*base = address & k_physical_bits;
		*place = k_place_processor;
	}
}

// Makes an object through which the chip may use a piece of memory; `limit` is its size - 1. It takes 16 bytes of instance memory, and `object` gets
// what register_object needs. Always returns 1.
// @retail 0x3fe374
int s_miniport::create_memory_object(dword handle, dword kind, dword address, dword limit, s_graphics_object *object)
{
	s_registers *registers = this->registers;
	dword base = 0;
	dword place = 0;
	d3d_split_address(address, &base, &place, 0);
	dword value = base | 3;      // the chip looks only at the whole pages; the low bits say that it may read and write
	dword instance = next_instance++;
	dword type;
	switch (kind)
	{
	case NV_DMA_FROM_MEMORY:
		type = NV_DMA_FROM_MEMORY;
		break;
	case NV_DMA_TO_MEMORY:
		type = NV_DMA_TO_MEMORY;
		break;
	default:
		type = NV_DMA_IN_MEMORY;
		break;
	}
	type |= base << 20 | NV_DMA_PAGE_TABLE | NV_DMA_PAGE_ENTRY;
	if (place == k_place_chip)
		;      // needs no bits
	else if (place == k_place_agp)
		type |= NV_DMA_TARGET_AGP;
	else if (place == k_place_processor)
		type |= NV_DMA_TARGET_PCI;
	WRITE(registers, NV_PRAMIN + 8 + instance * 16, value);
	WRITE(registers, NV_PRAMIN + 12 + instance * 16, value);
	WRITE(registers, NV_PRAMIN + instance * 16, type | NV_DMA_FLAGS_MAPPING_COHERENCY);
	WRITE(registers, NV_PRAMIN + 4 + instance * 16, limit);
	memset(object, 0, sizeof(*object));
	object->engine = k_engine_memory;
	object->handle = handle;
	object->kind = kind;
	object->instance = instance;
	return 1;
}

// Opens channel 0, whose commands come from the push buffer that `object` describes; `channel` becomes its registers. Always
// returns 1.
// @retail 0x3fe43d
int s_miniport::open_channel(s_graphics_object *object, s_channel **channel)
{
	channel_number = 0;
	dma_channels = 0;
	field_110 = 0;
	field_118 = 0;
	dword instance = next_instance;
	next_instance = instance + INSTANCE(k_channel_state_size);
	context_instance = instance;
	open_fifo_channel(8, 128, 128, object);      // eight requests at a time, of 128 bytes each, as soon as there is room for 128 bytes
	*channel = (s_channel *)((byte *)registers + ((channel_number + 0x80) << 16));      // from 0x800000 on, 64 KB for each channel
	return 1;
}

// Enters an object into the table in which the chip looks handles up. Always returns 1. As in the original the place in the table has 11 bits,
// though it has only 512 entries (claim_instance_memory); that does no harm, because all handles are below 32.
// @retail 0x3fe49b
int s_miniport::register_object(const s_graphics_object *object)
{
	dword handle = object->handle;
	dword hash = ((handle >> 11 ^ handle) >> 11 ^ handle) & 0x7ff;
	enter_handle(channel_number, object->instance, hash, handle, object->engine);
	return 1;
}

// Stops the queue and the graphics engine and blanks the screen, unless a picture is kept for the next title. The registers whose values were kept at
// the start get them back.
// @retail 0x3fe4cb
void s_miniport::stop()
{
	s_registers *registers = this->registers;
	if (timer_running != 0)
	{
		REGISTER(registers, NV_PTIMER_INTR_EN_0) = 0;
		timer_running = 0;
	}
	if (AvGetSavedDataAddress() == 0)
		AvSendTVEncoderOption(registers, k_encoder_blank, 1, 0);
	// the queue: waits until it is empty, then switches it off
	for (int i = 0; i < k_tile_count; i++)
		free_tile(i, 1);
	REGISTER(registers, NV_PFIFO_DMA_TIMESLICE) = 0;
	drain(this, registers);
	volatile dword *control = &REGISTER(registers, NV_PFIFO_CACHE1_DMA_PUSH);
	*control = 0;
	while (*(volatile byte *)control & NV_PFIFO_CACHE1_DMA_PUSH_STATE)
		;
	REGISTER(registers, NV_PFIFO_CACHES) = 0;
	REGISTER(registers, NV_PFIFO_CACHE0_PUSH0) = 0;
	REGISTER(registers, NV_PFIFO_CACHE0_PULL0) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_PUSH0) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_PULL0) = 0;
	switch_fifo_channel(k_queue_no_channel);
	REGISTER(registers, NV_PFIFO_CACHE1_PUT) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_GET) = 0;
	dword caches = REGISTER(registers, NV_PFIFO_CACHES);
	dword push = REGISTER(registers, NV_PFIFO_CACHE1_PUSH0);
	dword pull = REGISTER(registers, NV_PFIFO_CACHE1_PULL0);
	REGISTER(registers, NV_PFIFO_CACHES) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_PUSH0) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_PULL0) = 0;
	// in the state of each channel: nothing is left to be read
	for (dword offset = 0; offset < k_fifo_channels * k_fifo_context_size; offset += k_fifo_context_size)
	{
		if (used_channels != 0)
		{
			dword put = REGISTER((byte *)registers + offset, fifo_contexts + offsetof(s_fifo_context, put));
			REGISTER((byte *)registers + offset, fifo_contexts + offsetof(s_fifo_context, get)) = put;
			REGISTER((byte *)registers + offset, fifo_contexts + offsetof(s_fifo_context, state)) = 0;
		}
	}
	REGISTER(registers, NV_PFIFO_CACHE1_PULL0) = pull;
	REGISTER(registers, NV_PFIFO_CACHE1_PUSH0) = push;
	REGISTER(registers, NV_PFIFO_CACHES) = caches;
	REGISTER(registers, NV_PFIFO_DMA) = 0;
	REGISTER(registers, NV_PFIFO_INTR_EN_0) = 0;
	// the graphics engine, the registers as they were, the interrupt
	switch_graphics_channel(k_no_channel);
	REGISTER(registers, NV_PFB_CFG0) = saved_config_0;
	REGISTER(registers, NV_PFB_CFG1) = saved_config_1;
	REGISTER(registers, NV_PMC_ENABLE) = saved_enable;
	REGISTER(registers, NV_PMC_INTR_EN_0) = saved_interrupts;
	HalRegisterShutdownNotification((PHAL_SHUTDOWN_REGISTRATION)&shutdown_routine, 0);
	KeDisconnectInterrupt((PKINTERRUPT)interrupt);
}

// Sets a tile in the memory controller and the graphics engine: where it begins and ends and its pitch, all in bytes. With k_tile_compressed also how
// its depth values are compressed. Each part is written until both units show the same; of the end only the units of 16 KB are compared. Always
// returns 1.
// @retail 0x3fe67f
int s_miniport::set_tile(dword index, dword memory, dword size, dword pitch, dword flags, dword depth_start, dword depth_offset)
{
	s_registers *registers = this->registers;
	dword saved;
	stop_pusher(&saved);
	dword second_bank = flags & k_tile_second_bank;
	dword tile_place = RDI_TILE(index);
	dword limit_place = RDI_TILE_LIMIT(index);
	dword last = memory + size - 1;
	dword pitch_place = RDI_TILE_PITCH(index);
	volatile dword *memory_tile = &REGISTER(registers, NV_PFB_TILE + index * k_tile_registers);
	volatile dword *graphics_tile = &REGISTER(registers, NV_PGRAPH_TILE + index * k_tile_registers);
	byte *slot = (byte *)registers + index * k_tile_registers;
	// the tile: in the registers of both units and inside the graphics engine
	do
	{
		wait_for_graphics();
		WRITE(slot, NV_PFB_TILE_LIMIT, last);
		WRITE(slot, NV_PFB_TILE_PITCH, pitch);
		WRITE(slot, NV_PGRAPH_TILE_LIMIT, last);
		WRITE(slot, NV_PGRAPH_TILE_PITCH, pitch);
		if (second_bank)
		{
			*graphics_tile = memory | k_tile_bank | k_tile_valid;
			*memory_tile = memory | k_tile_bank | k_tile_valid;
			WRITE(registers, NV_PGRAPH_RDI_INDEX, tile_place);
			WRITE(registers, NV_PGRAPH_RDI_DATA, memory | k_tile_bank | k_tile_valid);
		}
		else
		{
			*graphics_tile = memory | k_tile_valid;
			*memory_tile = memory | k_tile_valid;
			WRITE(registers, NV_PGRAPH_RDI_INDEX, tile_place);
			WRITE(registers, NV_PGRAPH_RDI_DATA, memory | k_tile_valid);
		}
		WRITE(registers, NV_PGRAPH_RDI_INDEX, limit_place);
		WRITE(registers, NV_PGRAPH_RDI_DATA, last);
		WRITE(registers, NV_PGRAPH_RDI_INDEX, pitch_place);
		WRITE(registers, NV_PGRAPH_RDI_DATA, pitch);
	}
	while (READ(registers, NV_PFB_TILE + index * k_tile_registers) != READ(registers, NV_PGRAPH_TILE + index * k_tile_registers) ||
		READ(registers, NV_PFB_TILE_PITCH + index * k_tile_registers) != READ(registers, NV_PGRAPH_TILE_PITCH + index * k_tile_registers) ||
		((READ(registers, NV_PFB_TILE_LIMIT + index * k_tile_registers) ^ READ(registers, NV_PGRAPH_TILE_LIMIT + index * k_tile_registers))
			& 0xffffc000));      // units of 16 KB
	if (flags & k_tile_compressed)
	{
		// the compression of depth, in the same places
		dword value = depth_start >> 2 | k_zcomp_valid;
		if (flags & k_tile_32_bits)
			value |= k_tile_32_bits;
		dword address = RDI_ZCOMP(index);
		do
		{
			wait_for_graphics();
			WRITE(registers, NV_PFB_ZCOMP + index * 4, value);
			WRITE(registers, NV_PGRAPH_ZCOMP + index * 4, value);
			WRITE(registers, NV_PGRAPH_RDI_INDEX, address);
			WRITE(registers, NV_PGRAPH_RDI_DATA, value);
		}
		while (READ(registers, NV_PFB_ZCOMP + index * 4) != READ(registers, NV_PGRAPH_ZCOMP + index * 4));
		if (depth_offset != 0)
		{
			value = index | depth_offset | k_zcomp_valid;
			do
			{
				wait_for_graphics();
				WRITE(registers, k_pfb_zcomp_offset, value);
				WRITE(registers, k_pgraph_zcomp_offset, value);
			}
			while (READ(registers, k_pfb_zcomp_offset) != READ(registers, k_pgraph_zcomp_offset));
		}
	}
	WRITE(registers, NV_PFIFO_CACHE1_DMA_PUSH, saved);
	return 1;
}

// Switches a tile and its compression of depth off. The tile is written until the memory controller and the graphics engine show the same.
// `depth_offset` is the one that the tile was set with. There is one register for the offset of all tiles: if the number is not 0, whatever it is,
// that is cleared too (s_miniport::stop gives 1 for each tile). Always returns 1.
// @retail 0x3fe86a
int s_miniport::free_tile(dword index, dword depth_offset)
{
	s_registers *registers = this->registers;
	dword saved;
	stop_pusher(&saved);
	dword address = RDI_TILE(index);
	do
	{
		wait_for_graphics();
		WRITE(registers, NV_PFB_TILE + index * k_tile_registers, 0);
		WRITE(registers, NV_PGRAPH_TILE + index * k_tile_registers, 0);
		WRITE(registers, NV_PGRAPH_RDI_INDEX, address);
		WRITE(registers, NV_PGRAPH_RDI_DATA, 0);
	}
	while (READ(registers, NV_PFB_TILE + index * k_tile_registers) != READ(registers, NV_PGRAPH_TILE + index * k_tile_registers));
	dword depth_place = RDI_ZCOMP(index);
	WRITE(registers, NV_PFB_ZCOMP + index * 4, 0);
	WRITE(registers, NV_PGRAPH_ZCOMP + index * 4, 0);
	WRITE(registers, NV_PGRAPH_RDI_INDEX, depth_place);
	WRITE(registers, NV_PGRAPH_RDI_DATA, 0);
	if (depth_offset != 0)
	{
		WRITE(registers, k_pfb_zcomp_offset, 0);
		WRITE(registers, k_pgraph_zcomp_offset, 0);
	}
	WRITE(registers, NV_PFIFO_CACHE1_DMA_PUSH, saved);
	return 1;
}

// Waits until the queue is empty and stops reading from the push buffer; `saved` is what the register was before.
// @retail 0x3fe927
void s_miniport::stop_pusher(dword *saved)
{
	s_registers *registers = this->registers;
	drain(this, registers);
	volatile dword *access = &REGISTER(registers, NV_PFIFO_CACHE1_DMA_PUSH);
	*saved = *access;
	*access = 0;
	while (*(volatile byte *)access & NV_PFIFO_CACHE1_DMA_PUSH_STATE)
		;
}

// Sets one of the two alarms: the title's, `time` nanoseconds from now, or with `absolute` the driver's own, which stands for a retrace, when the
// chip's clock shows `time`. The title's alarm keeps its place in `alarms`, and the driver's takes the other one, or 0 if the title has none. The
// earlier alarm goes to the chip's timer. Nothing in this library sets the title's alarm: both calls are for a retrace. As in the original an
// alarm goes off too early if it is still more than 4.29 seconds away when the timer gets it: the timer only takes the low 32 bits of the time,
// and handle_timer does not check whether it has really come.
// @retail 0x3fe98d
void s_miniport::set_alarm(qword time, dword absolute)
{
	s_registers *registers = this->registers;
	dword slot = 0;
	qword value;
	if (absolute)
	{
		if (user_alarm == 0)
			slot = 1;
		value = time;
	}
	else
	{
		if (user_alarm != 0)
			slot = 1;
		user_alarm = slot;
		value = chip_time(registers) + time;
	}
	alarms[slot] = value;
	// the earlier one of the two; 0 is none
	if ((alarms[0] < alarms[1] || alarms[1] == 0) && alarms[0] != 0)
		next_alarm = 0;
	else
		next_alarm = 1;
	time = alarms[next_alarm];
	if (time != 0)
	{
		WRITE(registers, NV_PTIMER_ALARM_0, (dword)time);
		if (timer_running == 0)
		{
			WRITE(this->registers, NV_PTIMER_INTR_EN_0, 1);
			timer_running = 1;
		}
	}
}

// Three modes by their number, that is their hertz and lines, and the setting of the pixel clock for each: a value for a register that has no
// public name
#define k_mode_number_60_480 0xf
#define k_pixel_clock_60_480 0xdaebc
#define k_mode_number_50_480 0x10
#define k_pixel_clock_50_480 0xe2194
#define k_mode_number_50_576 0x12
#define k_pixel_clock_50_576 0x108e48

// Changes the pixel clock for three of the four modes that have k_mode_pixel_clock in the list, on consoles whose hardware flags do not have the bit
// 0x200. On the others, and for all other modes, the kernel's own clock stays.
// @retail 0x3fea5b
void s_miniport::set_pixel_clock()
{
	s_registers *registers = this->registers;
	if (((byte *)&XboxHardwareInfo)[1] & 2)
		return;
	dword clock;
	switch (((byte *)&display_mode)[2])      // the number of the mode
	{
	case k_mode_number_60_480:
		clock = k_pixel_clock_60_480;
		break;
	case k_mode_number_50_480:
		clock = k_pixel_clock_50_480;
		break;
	case k_mode_number_50_576:
		clock = k_pixel_clock_50_576;
		break;
	default:
		return;
	}
	// these two registers have no public names; the second is a switch that is turned over, probably so that the new clock counts
	WRITE(registers, 0x680680, clock);
	dword state = REGISTER(registers, 0x6806a0);
	WRITE(registers, 0x6806a0, ~state & 1);
}
