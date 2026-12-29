// The driver: the first values of the chip's registers, its instance memory, and switching the graphics engine and the queue from one channel to
// another. s_miniport::start_units and enable_units (miniport.cpp) call most of it; begin with claim_instance_memory and open_fifo_channel. The
// library has only channel 0.
//
// Where a store goes through set_register and not directly, that is only for the compiler: it decides in which order address and value are made.
// @flags /O1 /Oi /Ob1 /Gz
#include "d3d8_miniport.h"

// Switches all units of the chip on, after keeping what was on for s_miniport::stop, and calculates the rates of its three clocks (memory, pixels,
// core) from their dividers.
// @retail 0x401c33
void s_miniport::read_clocks()
{
	s_registers *registers = this->registers;
	dword value = READ(registers, NV_PMC_ENABLE);
	saved_enable = value;
	if (value == 0)
		REGISTER(registers, NV_PMC_ENABLE) = value;      // without effect, as in the original
	saved_interrupts = READ(registers, NV_PMC_INTR_EN_0);
	REGISTER(registers, NV_PMC_ENABLE) = 0xffffffff;
	s_clock *clocks = (s_clock *)clock_rates + 0;      // two pointers instead of the members, and this first value, only for the registers
	clocks = (s_clock *)((byte *)this + offsetof(s_miniport, clocks));
	dword *rates = (dword *)((byte *)this + offsetof(s_miniport, clock_rates));
	// each of the three registers has the divider in bits 0 to 7, the multiplier in 8 to 15 and the shift in 16 to 18
	dword one = 1;
	dword divider = READ(registers, NV_PRAMDAC_MPLL_COEFF) & 0xff;
	dword multiplier = REGISTER(registers, NV_PRAMDAC_MPLL_COEFF) >> 8 & 0xff;
	dword shift = READ(registers, NV_PRAMDAC_MPLL_COEFF) >> 16 & 7;
	clocks[0].divider = divider;
	clocks[0].multiplier = multiplier;
	clocks[0].one = one;
	clocks[0].shift = shift;
	rates[0] = divider != 0 ? crystal_rate * multiplier / (one << shift) / divider : 0;
	divider = READ(registers, NV_PRAMDAC_VPLL_COEFF) & 0xff;
	multiplier = REGISTER(registers, NV_PRAMDAC_VPLL_COEFF) >> 8 & 0xff;
	shift = READ(registers, NV_PRAMDAC_VPLL_COEFF) >> 16 & 7;
	clocks[1].divider = divider;
	clocks[1].multiplier = multiplier;
	clocks[1].one = one;
	clocks[1].shift = shift;
	rates[1] = divider != 0 ? crystal_rate * multiplier / (one << shift) / divider : 0;
	divider = READ(registers, NV_PRAMDAC_NVPLL_COEFF) & 0xff;
	multiplier = REGISTER(registers, NV_PRAMDAC_NVPLL_COEFF) >> 8 & 0xff;
	shift = READ(registers, NV_PRAMDAC_NVPLL_COEFF) >> 16 & 7;
	clocks[2].divider = divider;
	clocks[2].multiplier = multiplier;
	clocks[2].one = one;
	clocks[2].shift = shift;
	rates[2] = divider != 0 ? crystal_rate * multiplier / (one << shift) / divider : 0;
}

// Claims the chip's instance memory from the kernel, clears it and divides it up: table of handles, state of the channels,
// objects.
// @retail 0x401d96
void s_miniport::claim_instance_memory()
{
	s_registers *registers = this->registers;
	saved_config_0 = READ(registers, NV_PFB_CFG0);
	saved_config_1 = READ(registers, NV_PFB_CFG1);
	field_b0 = ((READ(registers, 0x1218) & 0x100) != 0x100) + 2;      // a register of the bus without a public name
	dword offset;
	dword end = (dword)MmClaimGpuInstanceMemory(k_instance_memory_size, (SIZE_T *)&offset);
	instance_memory = end - k_instance_memory_size;
	dword address = offset + NV_PRAMIN;
	handle_table = address;
	REGISTER(registers, NV_PFIFO_RAMHT) = offset >> 8 & 0x1f0 | NV_PFIFO_RAMHT_SEARCH_128;
	address += k_handle_table_size;
	fifo_contexts = address;
	address += k_fifo_channels * k_fifo_context_size;
	fifo_contexts_2 = address;
	REGISTER(registers, NV_PFIFO_RAMFC) = (address & 0x1fc00 | 0x200) << 7 | fifo_contexts >> 8 & 0x1fc;
	next_instance = INSTANCE(address + 0x20 - NV_PRAMIN);      // the second part of the contexts has 32 bytes
	// a register of the memory controller without a public name
	set_register(&REGISTER(registers, 0x100214), READ(registers, 0x100214) & ~1);
	for (dword i = NV_PRAMIN; i < NV_PRAMIN + k_instance_memory_size; i += 4)
		REGISTER(registers, offset + i) = 0;
	dword instance = next_instance;      // 128 bytes for the table of the engine's channels, of which two dwords are used
	next_instance = instance + 8;
	context_table = instance;
}

// Writes a register of one byte, see set_register.
__forceinline void set_register8(volatile byte *place, byte value) { *place = value; }

// Sets registers of the display controller, and two of the video unit (0x8088, 0x808c). What most of them do is not known.
// @retail 0x401e96
void s_miniport::start_display()
{
	s_registers *registers = this->registers;
	REGISTER8(registers, NV_PRMCIO_CRX) = 0x1f;      // the lock of the registers behind the index
	byte locked = READ8(registers, NV_PRMCIO_CR);
	REGISTER8(registers, NV_PRMCIO_CRX) = 0x1f;
	REGISTER8(registers, NV_PRMCIO_CR) = 0x57;      // unlocks them; 0x99 locks them again
	REGISTER8(registers, NV_PRMCIO_CRX) = 0x52;
	byte value = READ8(registers, NV_PRMCIO_CR);
	set_register8(&REGISTER8(registers, NV_PRMCIO_CRX), 0x52);
	value += 4;
	REGISTER8(registers, NV_PRMCIO_CR) = value;
	REGISTER(registers, 0x8088) = READ(registers, 0x8088) & 0xfffff43f | 0x400;
	REGISTER(registers, 0x8088) = READ(registers, 0x8088) & 0xf43fffff | 0x4000000;
	REGISTER(registers, 0x808c) = READ(registers, 0x808c) & 0xfffff40f | 0x400;
	REGISTER(registers, 0x808c) = READ(registers, 0x808c) & 0xf40fffff | 0x4000000;
	REGISTER8(registers, NV_PRMCIO_CRX) = 0x20;
	REGISTER8(registers, NV_PRMCIO_CR) = 0x29;
	REGISTER8(registers, NV_PRMCIO_CRX) = 0x1b;
	REGISTER8(registers, NV_PRMCIO_CR) = 5;
	REGISTER(registers, NV_PCRTC_CONFIG) = READ(registers, NV_PCRTC_CONFIG) & 0xfffffffa | 2;
	if (locked == 0)
	{
		REGISTER8(registers, NV_PRMCIO_CRX) = 0x1f;
		REGISTER8(registers, NV_PRMCIO_CR) = 0x99;
	}
}

// Gives the video overlay, which the library does not use, neutral values.
// @retail 0x401f65
void s_miniport::reset_overlay()
{
	s_registers *registers = this->registers;
	for (dword i = 0; i < 2; i++)
	{
		REGISTER(registers, NV_PVIDEO_LUMINANCE + i * 4) = 0x1000;        // full contrast
		REGISTER(registers, NV_PVIDEO_CHROMINANCE + i * 4) = 0x1000;
		REGISTER(registers, NV_PVIDEO_DS_DX + i * 4) = 0x100000;          // not scaled
		REGISTER(registers, NV_PVIDEO_DT_DY + i * 4) = 0x100000;
		REGISTER(registers, NV_PVIDEO_POINT_IN + i * 4) = 0;
		REGISTER(registers, NV_PVIDEO_SIZE_IN + i * 4) = 0xffffffff;
	}
}

// Tells the graphics engine where the table of its channels is, and clears it.
// @retail 0x401f9b
void s_miniport::clear_context_table()
{
	s_registers *registers = this->registers;
	dword instance = context_table;
	REGISTER(registers, NV_PGRAPH_CHANNEL_CTX_TABLE) = instance & 0xffff;
	for (dword i = 0; i < 2; i++)
		REGISTER(registers, (instance + INSTANCE(NV_PRAMIN)) * 16 + i * 4) = 0;
}

// Empties the queue's registers.
// @retail 0x401fcb
void s_miniport::reset_fifo()
{
	s_registers *registers = this->registers;
	fifo_delay = 0xff;
	field_124 = 0x800000;
	fifo_interrupts = 0x1111111;
	REGISTER(registers, NV_PFIFO_CACHE1_PUT) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_GET) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_DMA_PUT) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_DMA_GET) = 0;
	REGISTER(registers, NV_PFIFO_CACHE0_HASH) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_HASH) = 0;
	REGISTER(registers, NV_PFIFO_MODE) = dma_channels;
	REGISTER(registers, NV_PFIFO_DMA) = 0;
	REGISTER(registers, NV_PFIFO_SIZE) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_DMA_STATE) = 0;
	REGISTER(registers, NV_PFIFO_RUNOUT_PUT) = 0;
	REGISTER(registers, NV_PFIFO_RUNOUT_GET) = 0;
}

// Resets the graphics engine, sets its debug registers and gives it copies of the tiles and the memory configuration. The values for the debug
// registers are data; the two that render states change are explained at k_debug_depth.
// @retail 0x40203c
void s_miniport::start_graphics()
{
	s_registers *registers = this->registers;
	dword *settings = (dword *)((byte *)this + offsetof(s_miniport, debug_registers));
	set_register(&REGISTER(registers, NV_PMC_ENABLE), REGISTER(registers, NV_PMC_ENABLE) & ~NV_PMC_ENABLE_PGRAPH);      // off and on again is a reset
	set_register(&REGISTER(registers, NV_PMC_ENABLE), REGISTER(registers, NV_PMC_ENABLE) | NV_PMC_ENABLE_PGRAPH);
	settings[0] = 0;
	settings[4] = 0;
	settings[7] = 0;
	settings[10] = 0;
	settings[1] = 0x118700;
	settings[2] = 0x28c3ff;
	settings[3] = 0xf3de0479;
	settings[k_debug_depth] = 4;
	settings[k_debug_depth_2] = 0x45ead10e;
	settings[8] = 0x78;
	settings[9] = 0x40;
	REGISTER(registers, NV_PGRAPH_DEBUG_0) = settings[0];
	REGISTER(registers, NV_PGRAPH_DEBUG_1) = settings[1];
	REGISTER(registers, 0x400880) = settings[2];
	REGISTER(registers, NV_PGRAPH_DEBUG_3) = settings[3];
	REGISTER(registers, NV_PGRAPH_DEBUG_4) = settings[4];
	REGISTER(registers, k_register_debug_depth) = settings[k_debug_depth];
	REGISTER(registers, k_register_debug_depth_2) = settings[k_debug_depth_2];
	REGISTER(registers, 0x400b84) = settings[7];
	REGISTER(registers, 0x400098) = settings[8];
	REGISTER(registers, 0x40009c) = settings[9];
	REGISTER(registers, 0x400b88) = settings[10];
	REGISTER(registers, NV_PGRAPH_CHANNEL_CTX_TABLE) = context_table & 0xffff;
	wait_for_graphics();
	dword value;
	for (int i = 0; i < 8; i++)
	{
		value = REGISTER(registers, NV_PFB_TILE_LIMIT + i * 16);
		REGISTER(registers, NV_PGRAPH_TILE_LIMIT + i * 16) = value;
		REGISTER(registers, NV_PGRAPH_RDI_INDEX) = RDI_TILE_LIMIT(i);
		REGISTER(registers, NV_PGRAPH_RDI_DATA) = value;
		value = REGISTER(registers, NV_PFB_TILE_PITCH + i * 16);
		REGISTER(registers, NV_PGRAPH_TILE_PITCH + i * 16) = value;
		REGISTER(registers, NV_PGRAPH_RDI_INDEX) = RDI_TILE_PITCH(i);
		REGISTER(registers, NV_PGRAPH_RDI_DATA) = value;
		value = REGISTER(registers, NV_PFB_TILE + i * 16);
		REGISTER(registers, NV_PGRAPH_TILE + i * 16) = value;
		REGISTER(registers, NV_PGRAPH_RDI_INDEX) = RDI_TILE(i);
		REGISTER(registers, NV_PGRAPH_RDI_DATA) = value;
	}
	for (int i = 0; i < 8; i++)
	{
		value = REGISTER(registers, NV_PFB_ZCOMP + i * 4);
		REGISTER(registers, NV_PGRAPH_ZCOMP + i * 4) = value;
		REGISTER(registers, NV_PGRAPH_RDI_INDEX) = RDI_ZCOMP(i);
		REGISTER(registers, NV_PGRAPH_RDI_DATA) = value;
	}
	value = REGISTER(registers, k_pfb_zcomp_offset);
	REGISTER(registers, k_pgraph_zcomp_offset) = value;
	REGISTER(registers, NV_PGRAPH_RDI_INDEX) = k_rdi_zcomp_offset;
	REGISTER(registers, NV_PGRAPH_RDI_DATA) = value;
	value = REGISTER(registers, NV_PFB_CFG0);
	REGISTER(registers, NV_PGRAPH_CFG0) = value;
	REGISTER(registers, NV_PGRAPH_RDI_INDEX) = k_rdi_cfg0;
	REGISTER(registers, NV_PGRAPH_RDI_DATA) = value;
	value = REGISTER(registers, NV_PFB_CFG1);
	REGISTER(registers, NV_PGRAPH_CFG1) = value;
	REGISTER(registers, NV_PGRAPH_RDI_INDEX) = k_rdi_cfg1;
	REGISTER(registers, NV_PGRAPH_RDI_DATA) = value;
	REGISTER(registers, NV_PGRAPH_CTX_SWITCH1) = 0;
	REGISTER(registers, NV_PGRAPH_CTX_SWITCH2) = 0;
	REGISTER(registers, NV_PGRAPH_CTX_SWITCH3) = 0;
	REGISTER(registers, NV_PGRAPH_CTX_SWITCH4) = 0;
	REGISTER(registers, NV_PGRAPH_CTX_CONTROL) = NV_PGRAPH_CTX_CONTROL_DEVICE;
	REGISTER(registers, k_pgraph_channel_state) = k_channel_state_none;
	switch_graphics_channel(graphics_channel);
}

// Waits until the graphics engine is idle. Handles its interrupts and the retraces itself meanwhile, because the engine may wait for them.
// @retail 0x4022b8
void s_miniport::wait_for_graphics()
{
	s_registers *registers = this->registers;
	dword busy = REGISTER(registers, NV_PGRAPH_STATUS);
	if (busy == 0)
		return;
	do
	{
		dword status = REGISTER(registers, NV_PMC_INTR_0);
		if (status & NV_PMC_INTR_0_PGRAPH)
			handle_graphics();
		if (status & NV_PMC_INTR_0_PCRTC)
			handle_retrace();
	}
	while (REGISTER(registers, NV_PGRAPH_STATUS) != 0);
}

// Makes another channel the current one of the graphics engine, k_no_channel for none.
// @retail 0x4022f7
void s_miniport::switch_graphics_channel(dword channel)
{
	s_registers *registers = this->registers;
	dword pending = REGISTER(registers, NV_PGRAPH_INTR);
	if (pending != 0)
		handle_graphics();
	dword access = REGISTER(registers, NV_PGRAPH_FIFO);
	REGISTER(registers, NV_PGRAPH_FIFO) = 0;
	wait_for_graphics();
	if (graphics_channel != channel)
		save_graphics_channel(graphics_channel);
	graphics_channel = channel;
	if (channel == k_no_channel)
	{
		REGISTER(registers, NV_PGRAPH_CTX_CONTROL) = NV_PGRAPH_CTX_CONTROL_DEVICE | NV_PGRAPH_CTX_CONTROL_TIME;
		REGISTER(registers, k_pgraph_channel_state) = k_channel_state_none;
		REGISTER(registers, NV_PGRAPH_FIFO) = access | 1;
		return;
	}
	if (contexts[channel] != 0)
	{
		// resets a part of the engine and clears 15 dwords in it, as in the original; the reason is not known
		REGISTER(registers, NV_PGRAPH_DEBUG_0) = 0x70000;
		dword value = REGISTER(registers, NV_PGRAPH_DEBUG_0);
		REGISTER(registers, NV_PGRAPH_DEBUG_0) = 0;
		value = REGISTER(registers, NV_PGRAPH_DEBUG_0);
		REGISTER(registers, NV_PGRAPH_RDI_INDEX) = 0x3d0000;
		for (dword i = 0; i < 15; i++)
			REGISTER(registers, NV_PGRAPH_RDI_DATA) = 0;
	}
	set_register(&REGISTER(registers, NV_PGRAPH_DEBUG_1), REGISTER(registers, NV_PGRAPH_DEBUG_1) | 0x1000000);
	dword bits = (channel & 0x1f) << 24;
	REGISTER(registers, NV_PGRAPH_CTX_USER) = bits;
	REGISTER(registers, NV_PGRAPH_CHANNEL_CTX_POINTER) = graphics_contexts[channel] & 0xffff;
	REGISTER(registers, NV_PGRAPH_CHANNEL_CTX_TRIGGER) = NV_PGRAPH_CHANNEL_CTX_TRIGGER_READ_IN;
	wait_for_graphics();
	REGISTER(registers, NV_PGRAPH_CTX_USER) = REGISTER(registers, NV_PGRAPH_CTX_USER) & 0xe0ffffff | bits;
	REGISTER(registers, NV_PGRAPH_CTX_CONTROL) = NV_PGRAPH_CTX_CONTROL_DEVICE | NV_PGRAPH_CTX_CONTROL_CHID | NV_PGRAPH_CTX_CONTROL_TIME;
	set_register(&REGISTER(registers, k_pgraph_channel_state), REGISTER(registers, k_pgraph_channel_state) & ~0x30000000);
}

// Lets the engine write the state of its channel to instance memory.
// @retail 0x402418
void s_miniport::save_graphics_channel(dword channel)
{
	s_registers *registers = this->registers;
	if (channel != k_no_channel)
	{
		REGISTER(registers, NV_PGRAPH_CHANNEL_CTX_POINTER) = graphics_contexts[channel] & 0xffff;
		REGISTER(registers, NV_PGRAPH_CHANNEL_CTX_TRIGGER) = NV_PGRAPH_CHANNEL_CTX_TRIGGER_WRITE_OUT;
		wait_for_graphics();
		REGISTER(registers, NV_PGRAPH_CTX_CONTROL) = NV_PGRAPH_CTX_CONTROL_DEVICE;
	}
}

// Sets up the queue without a channel in it.
// @retail 0x402451
void s_miniport::start_fifo()
{
	s_registers *registers = this->registers;
	REGISTER(registers, NV_PFIFO_CACHE1_DMA_FETCH) = 0xf0078;      // 15 requests of 32 bytes, trigger 128 bytes: see open_fifo_channel
	REGISTER(registers, NV_PFIFO_DMA_TIMESLICE) = 0x101ffff;
	REGISTER(registers, NV_PFIFO_DELAY_0) = fifo_delay & 0x3ff;
	REGISTER(registers, NV_PFIFO_CACHES) = 0;
	REGISTER(registers, NV_PFIFO_CACHE0_PUSH0) = 0;
	REGISTER(registers, NV_PFIFO_CACHE0_PULL0) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_PUSH0) = 0;
	volatile dword *pull = &REGISTER(registers, NV_PFIFO_CACHE1_PULL0);
	*pull = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_DMA_PUSH) = 0;
	switch_fifo_channel(k_queue_no_channel);
	REGISTER(registers, NV_PFIFO_CACHE1_PUT) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_GET) = 0;
	*pull = 1;
	REGISTER(registers, NV_PFIFO_CACHE1_PUSH0) = 1;
	REGISTER(registers, NV_PFIFO_CACHES) = 1;
	REGISTER(registers, NV_PFIFO_CACHES) = 0;
}

// Makes another channel the current one of the queue: writes the state of the old one to instance memory and loads that of the
// new one.
// @retail 0x4024d6
void s_miniport::switch_fifo_channel(dword channel)
{
	s_registers *registers = this->registers;
	dword caches = READ(registers, NV_PFIFO_CACHES);
	dword push = READ(registers, NV_PFIFO_CACHE1_PUSH0);
	dword pull = READ(registers, NV_PFIFO_CACHE1_PULL0);
	dword contexts = fifo_contexts;
	REGISTER(registers, NV_PFIFO_CACHES) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_PUSH0) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_PULL0) = 0;
	dword old = READ(registers, NV_PFIFO_CACHE1_PUSH1) & NV_PFIFO_CACHE1_PUSH1_CHID;
	volatile dword *context = &REGISTER(registers, old * k_fifo_context_size + contexts);
	context[0] = READ(registers, NV_PFIFO_CACHE1_DMA_PUT);
	context[1] = READ(registers, NV_PFIFO_CACHE1_DMA_GET);
	context[2] = READ(registers, NV_PFIFO_CACHE1_REF);
	context[3] = READ(registers, NV_PFIFO_CACHE1_DMA_INSTANCE);
	context[4] = READ(registers, NV_PFIFO_CACHE1_DMA_STATE);
	context[5] = READ(registers, NV_PFIFO_CACHE1_DMA_FETCH);
	context[6] = READ(registers, NV_PFIFO_CACHE1_ENGINE);
	context[7] = READ(registers, NV_PFIFO_CACHE1_PULL1);
	context[8] = READ(registers, NV_PFIFO_CACHE1_ACQUIRE_VALUE);
	context[9] = READ(registers, NV_PFIFO_CACHE1_ACQUIRE_TIMESTAMP);
	context[10] = READ(registers, NV_PFIFO_CACHE1_ACQUIRE_TIMEOUT);
	context[11] = READ(registers, NV_PFIFO_CACHE1_SEMAPHORE);
	context[12] = READ(registers, NV_PFIFO_CACHE1_DMA_SUBROUTINE);
	if (READ(registers, NV_PFIFO_CACHE1_PUSH1) & NV_PFIFO_CACHE1_PUSH1_MODE_DMA)
	{
		dword pending = READ(registers, NV_PFIFO_DMA);      // a bit for each channel that has still something to read
		dword changed = pending & ~(1 << old);
		if (READ(registers, NV_PFIFO_CACHE1_DMA_PUT) != READ(registers, NV_PFIFO_CACHE1_DMA_GET))
			changed |= 1 << old;
		REGISTER(registers, NV_PFIFO_DMA) = changed;
	}
	REGISTER(registers, NV_PFIFO_CACHE1_PUSH1) = channel & NV_PFIFO_CACHE1_PUSH1_CHID;
	dword bit = 1 << channel;
	if ((dma_channels & bit) && channel != k_queue_no_channel)
		set_register(&REGISTER(registers, NV_PFIFO_CACHE1_PUSH1), READ(registers, NV_PFIFO_CACHE1_PUSH1) | NV_PFIFO_CACHE1_PUSH1_MODE_DMA);
	context = &REGISTER(registers, channel * k_fifo_context_size + contexts);
	REGISTER(registers, NV_PFIFO_CACHE1_DMA_PUT) = READ(context, 0);
	REGISTER(registers, NV_PFIFO_CACHE1_DMA_GET) = READ(context, 0x4);
	REGISTER(registers, NV_PFIFO_CACHE1_REF) = READ(context, 0x8);
	REGISTER(registers, NV_PFIFO_CACHE1_DMA_INSTANCE) = READ(context, 0xc);
	REGISTER(registers, NV_PFIFO_CACHE1_DMA_STATE) = READ(context, 0x10);
	REGISTER(registers, NV_PFIFO_CACHE1_DMA_FETCH) = READ(context, 0x14);
	REGISTER(registers, NV_PFIFO_CACHE1_ENGINE) = READ(context, 0x18);
	REGISTER(registers, NV_PFIFO_CACHE1_PULL1) = READ(context, 0x1c);
	REGISTER(registers, NV_PFIFO_CACHE1_ACQUIRE_VALUE) = READ(context, 0x20);
	REGISTER(registers, NV_PFIFO_CACHE1_ACQUIRE_TIMESTAMP) = READ(context, 0x24);
	REGISTER(registers, NV_PFIFO_CACHE1_ACQUIRE_TIMEOUT) = READ(context, 0x28);
	REGISTER(registers, NV_PFIFO_CACHE1_SEMAPHORE) = READ(context, 0x2c);
	REGISTER(registers, NV_PFIFO_CACHE1_DMA_SUBROUTINE) = READ(context, 0x30);
	if ((dma_channels & (1 << channel)) && channel != k_queue_no_channel)
		REGISTER(registers, NV_PFIFO_CACHE1_DMA_PUSH) = 1;
	REGISTER(registers, NV_PFIFO_TIMESLICE) = 0x1fffff;
	REGISTER(registers, NV_PFIFO_CACHE1_PULL0) = pull;
	REGISTER(registers, NV_PFIFO_CACHE1_PUSH0) = push;
	REGISTER(registers, NV_PFIFO_CACHES) = caches;
}

// Sets the queue up for the channel `channel_number`, which reads the push buffer that `object` describes. The first three say how it fetches from
// memory: at most `requests` at a time, of `size` bytes each, as soon as `trigger` bytes are free in the queue.
// @retail 0x4026ce
void s_miniport::open_fifo_channel(dword requests, dword trigger, dword size, s_graphics_object *object)
{
	dword channel = channel_number;
	s_registers *registers = this->registers;
	dword i = REGISTER(registers, NV_PFIFO_CACHES);
	REGISTER(registers, NV_PFIFO_CACHES) = 0;
	for (i = 0; i < k_channel_state_size / 4; i++)
		((volatile dword *)registers)[context_instance * 4 + NV_PRAMIN / 4 + i] = 0;
	set_register(&((volatile dword *)registers)[context_table * 4 + NV_PRAMIN / 4 + channel], context_instance);
	graphics_contexts[channel] = context_instance;
	dword place = channel * k_fifo_context_size + fifo_contexts;
	for (i = 0; i < k_fifo_context_size / 4; i++)
		REGISTER(registers, place + i * 4) = 0;
	volatile dword *context = &REGISTER(registers, place);
	context[3] = object->instance;      // NV_PFIFO_CACHE1_DMA_INSTANCE, see switch_fifo_channel
	// the chip wants the trigger in units of 8 bytes and the size in units of 32, both - 1
	if (trigger < 8)
		trigger = 8;
	if (trigger > 256)
		trigger = 256;
	trigger = (trigger >> 3) - 1;
	if (size < 32)
		size = 32;
	if (size > 256)
		size = 256;
	size = (size >> 5) - 1;
	if (requests > 15)
		requests = 15;
	dword control = (((requests & 0x1f) << 3 | size & 7) << 10 | trigger & 0x1f) << 3;
	context[5] = control;      // NV_PFIFO_CACHE1_DMA_FETCH
	dword bit = 1 << channel;
	dma_channels |= bit;
	REGISTER(registers, NV_PFIFO_MODE) = dma_channels;
	REGISTER(registers, NV_PFIFO_CACHE1_PUSH0) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_PULL0) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_PUSH1) = channel & NV_PFIFO_CACHE1_PUSH1_CHID;
	if (dma_channels & bit)
		set_register(&REGISTER(registers, NV_PFIFO_CACHE1_PUSH1), REGISTER(registers, NV_PFIFO_CACHE1_PUSH1) | NV_PFIFO_CACHE1_PUSH1_MODE_DMA);
	REGISTER(registers, NV_PFIFO_CACHE1_DMA_PUT) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_DMA_GET) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_DMA_INSTANCE) = object->instance;
	REGISTER(registers, NV_PFIFO_CACHE1_DMA_CTL) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_DMA_STATE) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_ENGINE) = 0;
	REGISTER(registers, NV_PFIFO_CACHE1_DMA_FETCH) = control;
	if (dma_channels & bit)
		REGISTER(registers, NV_PFIFO_CACHE1_DMA_PUSH) = 1;
	REGISTER(registers, NV_PFIFO_CACHE1_PULL0) = 1;
	REGISTER(registers, NV_PFIFO_CACHE1_PUSH0) = 1;
	REGISTER(registers, NV_PFIFO_CACHES) = 1;
	used_channels |= 1 << channel;
}

// Writes one entry of the table in which the chip looks handles up. `hash` is the place, `engine` k_engine_graphics or 0.
// @retail 0x402868
void s_miniport::enter_handle(dword channel, dword instance, dword hash, dword handle, dword engine)
{
	s_registers *registers = this->registers;
	dword offset = handle_table + hash * 8;
	REGISTER(registers, offset) = handle;
	REGISTER(registers, offset + 4) = ((channel | 0xffffff80) << 8 | engine) << 16 | instance & 0xffff;      // 0x80 becomes k_handle_valid
}

// a word of the channel's state in the chip's instance memory
#define WORD(n) (((volatile dword *)registers)[(instance + INSTANCE(NV_PRAMIN)) * 4 + (n)])

// Writes the state in which the graphics engine starts a channel into instance memory. The numbers are data, and for most words it is not known
// what they stand for. The byte offsets of the parts, by which one can find a word:
//   0x33c   single values, then from 0x62c on blocks of zeros
//   0x1a9c  the vertex programs, 136 instructions of four dwords: known by their shape, as the next part
//   0x231c  the 192 vertex constants, of which some get values at the end
//   0x2f1c  the rest, up to 0x369c; some words get values at the end
// @retail 0x402898
void s_miniport::fill_graphics_context()
{
	s_registers *registers = this->registers;
	dword instance = graphics_contexts[channel_number];
	dword i;
	dword next;
	set_register(&WORD(0), WORD(0) | 1);
	next = 0x33c / 4;
	WORD(next++) = 0xffff0000;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0xfff0000;
	WORD(next++) = 0xfff0000;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0x101;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0x111;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0x44400000;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0x30303;
	WORD(next++) = 0x30303;
	WORD(next++) = 0x30303;
	WORD(next++) = 0x30303;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0x80000;
	WORD(next++) = 0x80000;
	WORD(next++) = 0x80000;
	WORD(next++) = 0x80000;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0x1012000;
	WORD(next++) = 0x1012000;
	WORD(next++) = 0x1012000;
	WORD(next++) = 0x1012000;
	WORD(next++) = 0x105b8;
	WORD(next++) = 0x105b8;
	WORD(next++) = 0x105b8;
	WORD(next++) = 0x105b8;
	WORD(next++) = 0x80008;
	WORD(next++) = 0x80008;
	WORD(next++) = 0x80008;
	WORD(next++) = 0x80008;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	for (i = 0; i < 8; i++)
		WORD(next++) = 0x7ff0000;
	for (i = 0; i < 8; i++)
		WORD(next++) = 0x7ff0000;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0x4b7fffff;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 1;
	WORD(next++) = 0;
	WORD(next++) = 0x4000;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 1;
	WORD(next++) = 0;
	WORD(next++) = 0x40000;
	WORD(next++) = 0x10000;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	for (i = 0; i < 35; i++)
		WORD(next++) = 0;
	for (i = 0; i < 29; i++)
		WORD(next++) = 0;
	for (i = 0; i < 29; i++)
		WORD(next++) = 0;
	for (i = 0; i < 29; i++)
		WORD(next++) = 0;
	for (i = 0; i < 2; i++)
		WORD(next++) = 0;
	for (i = 0; i < 128; i++)
		WORD(next++) = 0;
	for (i = 0; i < 128; i++)
		WORD(next++) = 0;
	for (i = 0; i < 128; i++)
		WORD(next++) = 0;
	for (i = 0; i < 128; i++)
		WORD(next++) = 0;
	for (i = 0; i < 192; i++)
		WORD(next++) = 0;
	for (i = 0; i < 480; i++)
		WORD(next++) = 0;
	for (i = 0; i < 136; i++)
	{
		WORD(next++) = 0x10700ff9;
		WORD(next++) = 0x436086c;
		WORD(next++) = 0xc001b;
		WORD(next++) = 0;
	}
	dword vertex_constants = next;
	for (i = 0; i < 768; i++)
		WORD(next++) = 0;
	dword part_b = next;
	for (i = 0; i < 104; i++)
		WORD(next++) = 0;
	for (i = 0; i < 208; i++)
		WORD(next++) = 0;
	dword part_d = next;
	for (i = 0; i < 4; i++)
		WORD(next++) = 0;
	dword part_e = next;
	for (i = 0; i < 20; i++)
		WORD(next++) = 0;
	for (i = 0; i < 15; i++)
		WORD(next++) = 0;
	for (i = 0; i < 14; i++)
		WORD(next++) = 0;
	for (i = 0; i < 68; i++)
		WORD(next++) = 0;
	for (i = 0; i < 32; i++)
		WORD(next++) = 0;
	for (i = 0; i < 15; i++)
		WORD(next++) = 0;
	WORD(next) = 0;
	next = vertex_constants + 56 * 4;      // constant 56 = 1, 0, 0, 0 as floats
	WORD(next++) = 0x3f800000;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	next = vertex_constants + 60 * 4;      // 60 = 2, 1, 0.5, 0
	WORD(next++) = 0x40000000;
	WORD(next++) = 0x3f800000;
	WORD(next++) = 0x3f000000;
	WORD(next++) = 0;
	next = vertex_constants + 61 * 4;      // 61 = 2, 1, 0, -1
	WORD(next++) = 0x40000000;
	WORD(next++) = 0x3f800000;
	WORD(next++) = 0;
	WORD(next++) = 0xbf800000;
	next = vertex_constants + 62 * 4;      // 62 = 0, -1, 0, 0
	WORD(next++) = 0;
	WORD(next++) = 0xbf800000;
	WORD(next++) = 0;
	WORD(next++) = 0;
	next = vertex_constants + 57 * 4;      // 57 = 0, 1, 0, 0
	WORD(next++) = 0;
	WORD(next++) = 0x3f800000;
	WORD(next++) = 0;
	WORD(next++) = 0;
	next = vertex_constants + 63 * 4;      // 63 = 0, 0, 0, 0
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	next = part_b + 0x58;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	next = part_b + 0x40;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0xfe000;
	WORD(next++) = 0;
	next = part_b + 0x44;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	next = part_b + 0x4c;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	next = part_b + 0x60;
	WORD(next++) = 0;
	WORD(next++) = 0x3f8;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(part_d + 1) = 0x2fe000;
	set_register(&WORD(part_e + 4), 0x1c527c);
	set_register(&WORD(part_e + 5), 0x1c527c);
	set_register(&WORD(part_e + 6), 0x1c527c);
	set_register(&WORD(part_e + 7), 0x1c527c);
	set_register(&WORD(part_e + 8), 0x1c527c);
	set_register(&WORD(part_e + 9), 0x1c527c);
	set_register(&WORD(part_e + 10), 0x1c527c);
	set_register(&WORD(part_e + 11), 0x1c527c);
}

