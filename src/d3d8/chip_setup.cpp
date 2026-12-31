// The driver: the first values of the chip's registers, its instance memory, and switching the graphics engine and the queue from one channel to
// another. s_miniport::start_units and enable_units (miniport.cpp) call most of it; begin with claim_instance_memory and open_fifo_channel. The
// library opens only channel 0; when the queue belongs to nobody it stands at the other one, k_queue_no_channel.
// @flags /O1 /Oi /Ob1 /Gz
#include "d3d8_miniport.h"

// Reads the settings of a clock from its register and calculates its rate: the divider is in bits 0 to 7, the multiplier in 8 to 15, the shift in 16
// to 18. With a divider of 0 the rate is 0.
__forceinline void read_clock(s_miniport *miniport, s_registers *registers, dword offset, s_clock *clock, dword *rate)
{
	dword divider = READ(registers, offset) & 0xff;
	dword multiplier = REGISTER(registers, offset) >> 8 & 0xff;
	dword shift = READ(registers, offset) >> 16 & 7;
	clock->divider = divider;
	clock->multiplier = multiplier;
	clock->one = 1;
	clock->shift = shift;
	*rate = divider != 0 ? miniport->crystal_rate * multiplier / (1 << shift) / divider : 0;
}

// Switches all units of the chip on and calculates the rates of its three clocks: memory, pixels, core. Which units were on before, and which
// interrupts were allowed, is kept for s_miniport::stop.
// @retail 0x401c33
void s_miniport::switch_on_and_read_clocks()
{
	s_registers *registers = this->registers;
	dword value = READ(registers, NV_PMC_ENABLE);
	saved_enable = value;
	if (value == 0)
		WRITE(registers, NV_PMC_ENABLE, value);      // writes back the 0 that was just read: without effect, as in the original
	saved_interrupts = READ(registers, NV_PMC_INTR_EN_0);
	WRITE(registers, NV_PMC_ENABLE, 0xffffffff);
	read_clock(this, registers, NV_PRAMDAC_MPLL_COEFF, &clocks[0], &clock_rates[0]);
	read_clock(this, registers, NV_PRAMDAC_VPLL_COEFF, &clocks[1], &clock_rates[1]);
	read_clock(this, registers, NV_PRAMDAC_NVPLL_COEFF, &clocks[2], &clock_rates[2]);
}

// Claims the chip's instance memory from the kernel, clears it and divides it up: first the table of handles, then the states of the channels in the
// queue, then the graphics engine's table of its channels. What is left goes to objects and to the states of the channels in the engine
// (`next_instance`). Also keeps two settings of the memory controller for s_miniport::stop.
// @retail 0x401d96
void s_miniport::claim_instance_memory()
{
	s_registers *registers = this->registers;
	saved_config_0 = READ(registers, NV_PFB_CFG0);
	saved_config_1 = READ(registers, NV_PFB_CFG1);
	field_b0 = ((READ(registers, 0x1218) & 0x100) != 0x100) + 2;      // a register of the bus without a public name
	SIZE_T offset;
	dword end = SHORT_ADDRESS(MmClaimGpuInstanceMemory(k_instance_memory_size, &offset));
	instance_memory = end - k_instance_memory_size;
	dword address = offset + NV_PRAMIN;
	handle_table = address;
	WRITE(registers, NV_PFIFO_RAMHT, offset >> 8 & 0x1f0 | NV_PFIFO_RAMHT_SEARCH_128);
	address += k_handle_table_size;
	fifo_contexts = address;
	address += k_fifo_channels * k_fifo_context_size;
	fifo_contexts_2 = address;
	// both tables in one register: from bit 2 on the first one's address / 1024, from bit 17 on that of the second one, and bit 16
	WRITE(registers, NV_PFIFO_RAMFC, (address & 0x1fc00 | 0x200) << 7 | fifo_contexts >> 8 & 0x1fc);
	next_instance = INSTANCE(address + k_fifo_contexts_2_size - NV_PRAMIN);
	// a register of the memory controller without a public name
	WRITE(registers, 0x100214, READ(registers, 0x100214) & ~1);
	for (dword i = NV_PRAMIN; i < NV_PRAMIN + k_instance_memory_size; i += 4)
		WRITE(registers, offset + i, 0);
	dword instance = next_instance;
	next_instance = instance + INSTANCE(k_context_table_size);
	context_table = instance;      // the engine's channels; only two of its dwords are used
}

// the lock of the display controller's registers with higher numbers: it is one of these registers itself
#define k_display_lock_index 0x1f
#define k_display_unlock 0x57
#define k_display_lock 0x99

// Writes a register of one byte, see set_register.
__forceinline void set_register8(volatile byte *place, byte value) { *place = value; }

// Sets registers of the display controller, and two of the video unit (0x8088, 0x808c). What most of them do is not known.
// @retail 0x401e96
void s_miniport::start_display()
{
	s_registers *registers = this->registers;
	REGISTER8(registers, NV_PRMCIO_CRX) = k_display_lock_index;
	byte was_unlocked = READ8(registers, NV_PRMCIO_CR);
	REGISTER8(registers, NV_PRMCIO_CRX) = k_display_lock_index;
	REGISTER8(registers, NV_PRMCIO_CR) = k_display_unlock;
	REGISTER8(registers, NV_PRMCIO_CRX) = 0x52;
	byte value = READ8(registers, NV_PRMCIO_CR);
	set_register8(&REGISTER8(registers, NV_PRMCIO_CRX), 0x52);
	value += 4;
	REGISTER8(registers, NV_PRMCIO_CR) = value;
	WRITE(registers, 0x8088, READ(registers, 0x8088) & 0xfffff43f | 0x400);
	WRITE(registers, 0x8088, READ(registers, 0x8088) & 0xf43fffff | 0x4000000);
	WRITE(registers, 0x808c, READ(registers, 0x808c) & 0xfffff40f | 0x400);
	WRITE(registers, 0x808c, READ(registers, 0x808c) & 0xf40fffff | 0x4000000);
	REGISTER8(registers, NV_PRMCIO_CRX) = 0x20;
	REGISTER8(registers, NV_PRMCIO_CR) = 0x29;
	REGISTER8(registers, NV_PRMCIO_CRX) = 0x1b;
	REGISTER8(registers, NV_PRMCIO_CR) = 5;
	WRITE(registers, NV_PCRTC_CONFIG, READ(registers, NV_PCRTC_CONFIG) & 0xfffffffa | 2);
	if (was_unlocked == 0)
	{
		REGISTER8(registers, NV_PRMCIO_CRX) = k_display_lock_index;
		REGISTER8(registers, NV_PRMCIO_CR) = k_display_lock;
	}
}

// Gives the video overlay, which the library does not use, neutral values.
// @retail 0x401f65
void s_miniport::reset_overlay()
{
	s_registers *registers = this->registers;
	for (dword i = 0; i < 2; i++)
	{
		WRITE(registers, NV_PVIDEO_LUMINANCE + i * 4, 0x1000);        // full contrast
		WRITE(registers, NV_PVIDEO_CHROMINANCE + i * 4, 0x1000);
		WRITE(registers, NV_PVIDEO_DS_DX + i * 4, 0x100000);          // not scaled
		WRITE(registers, NV_PVIDEO_DT_DY + i * 4, 0x100000);
		WRITE(registers, NV_PVIDEO_POINT_IN + i * 4, 0);
		WRITE(registers, NV_PVIDEO_SIZE_IN + i * 4, 0xffffffff);
	}
}

// Tells the graphics engine where the table of its channels is, and clears the entries of the two channels that there are.
// @retail 0x401f9b
void s_miniport::clear_context_table()
{
	s_registers *registers = this->registers;
	dword instance = context_table;
	WRITE(registers, NV_PGRAPH_CHANNEL_CTX_TABLE, instance & 0xffff);
	for (dword i = 0; i < k_fifo_channels; i++)
		WRITE(registers, (instance + INSTANCE(NV_PRAMIN)) * 16 + i * 4, 0);
}

// Empties the queue's registers, and chooses its delay and its interrupts: start_fifo and s_miniport::enable_units write these later.
// @retail 0x401fcb
void s_miniport::reset_fifo()
{
	s_registers *registers = this->registers;
	fifo_delay = 0xff;
	field_124 = 0x800000;
	fifo_interrupts = NV_PFIFO_INTR_0_CACHE_ERROR | NV_PFIFO_INTR_0_RUNOUT | NV_PFIFO_INTR_0_RUNOUT_OVERFLOW | NV_PFIFO_INTR_0_DMA_PUSHER |
		NV_PFIFO_INTR_0_DMA_PT | NV_PFIFO_INTR_0_SEMAPHORE | NV_PFIFO_INTR_0_ACQUIRE_TIMEOUT;      // all of them
	WRITE(registers, NV_PFIFO_CACHE1_PUT, 0);
	WRITE(registers, NV_PFIFO_CACHE1_GET, 0);
	WRITE(registers, NV_PFIFO_CACHE1_DMA_PUT, 0);
	WRITE(registers, NV_PFIFO_CACHE1_DMA_GET, 0);
	WRITE(registers, NV_PFIFO_CACHE0_HASH, 0);
	WRITE(registers, NV_PFIFO_CACHE1_HASH, 0);
	WRITE(registers, NV_PFIFO_MODE, dma_channels);
	WRITE(registers, NV_PFIFO_DMA, 0);
	WRITE(registers, NV_PFIFO_SIZE, 0);
	WRITE(registers, NV_PFIFO_CACHE1_DMA_STATE, 0);
	WRITE(registers, NV_PFIFO_RUNOUT_PUT, 0);
	WRITE(registers, NV_PFIFO_RUNOUT_GET, 0);
}

// For start_graphics: copies the register `from` of the memory controller to both places where the graphics engine keeps the same setting, its
// register `to` and the place `inside` that NV_PGRAPH_RDI_INDEX reaches. Uses the function's `registers` and `value`.
#define COPY_TO_ENGINE(from, to, inside) \
	{ \
		value = REGISTER(registers, from); \
		WRITE(registers, to, value); \
		WRITE(registers, NV_PGRAPH_RDI_INDEX, inside); \
		WRITE(registers, NV_PGRAPH_RDI_DATA, value); \
	}

// Resets the graphics engine, sets its debug registers and gives it copies of the tiles and the memory configuration. The values for the debug
// registers are data; the two that render states change are explained at k_debug_depth.
// @retail 0x40203c
void s_miniport::start_graphics()
{
	s_registers *registers = this->registers;
	dword *settings = this->debug_registers;
	WRITE(registers, NV_PMC_ENABLE, REGISTER(registers, NV_PMC_ENABLE) & ~NV_PMC_ENABLE_PGRAPH);      // off and on again is a reset
	WRITE(registers, NV_PMC_ENABLE, REGISTER(registers, NV_PMC_ENABLE) | NV_PMC_ENABLE_PGRAPH);
	// the debug registers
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
	WRITE(registers, NV_PGRAPH_DEBUG_0, settings[0]);
	WRITE(registers, NV_PGRAPH_DEBUG_1, settings[1]);
	WRITE(registers, 0x400880, settings[2]);
	WRITE(registers, NV_PGRAPH_DEBUG_3, settings[3]);
	WRITE(registers, NV_PGRAPH_DEBUG_4, settings[4]);
	WRITE(registers, k_register_debug_depth, settings[k_debug_depth]);
	WRITE(registers, k_register_debug_depth_2, settings[k_debug_depth_2]);
	WRITE(registers, 0x400b84, settings[7]);
	WRITE(registers, 0x400098, settings[8]);
	WRITE(registers, 0x40009c, settings[9]);
	WRITE(registers, 0x400b88, settings[10]);
	WRITE(registers, NV_PGRAPH_CHANNEL_CTX_TABLE, context_table & 0xffff);
	wait_for_graphics();
	// The tiles and the memory configuration: the engine has each value in a register and, through NV_PGRAPH_RDI_INDEX, inside
	dword value;
	for (int i = 0; i < k_tile_count; i++)
	{
		COPY_TO_ENGINE(NV_PFB_TILE_LIMIT + i * k_tile_registers, NV_PGRAPH_TILE_LIMIT + i * k_tile_registers, RDI_TILE_LIMIT(i))
		COPY_TO_ENGINE(NV_PFB_TILE_PITCH + i * k_tile_registers, NV_PGRAPH_TILE_PITCH + i * k_tile_registers, RDI_TILE_PITCH(i))
		COPY_TO_ENGINE(NV_PFB_TILE + i * k_tile_registers, NV_PGRAPH_TILE + i * k_tile_registers, RDI_TILE(i))
	}
	for (int i = 0; i < k_tile_count; i++)
		COPY_TO_ENGINE(NV_PFB_ZCOMP + i * 4, NV_PGRAPH_ZCOMP + i * 4, RDI_ZCOMP(i))
	COPY_TO_ENGINE(k_pfb_zcomp_offset, k_pgraph_zcomp_offset, k_rdi_zcomp_offset)
	COPY_TO_ENGINE(NV_PFB_CFG0, NV_PGRAPH_CFG0, k_rdi_cfg0)
	COPY_TO_ENGINE(NV_PFB_CFG1, NV_PGRAPH_CFG1, k_rdi_cfg1)
	// no objects and no channel yet; then the current one is loaded, if there is one
	WRITE(registers, NV_PGRAPH_CTX_SWITCH1, 0);
	WRITE(registers, NV_PGRAPH_CTX_SWITCH2, 0);
	WRITE(registers, NV_PGRAPH_CTX_SWITCH3, 0);
	WRITE(registers, NV_PGRAPH_CTX_SWITCH4, 0);
	WRITE(registers, NV_PGRAPH_CTX_CONTROL, NV_PGRAPH_CTX_CONTROL_DEVICE);
	WRITE(registers, k_pgraph_channel_state, k_channel_state_none);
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

// Makes another channel the current one of the graphics engine, k_no_channel for none. If that is a change, the engine first writes the state of the
// old one to instance memory. Meanwhile the queue is kept away from the engine (NV_PGRAPH_FIFO). For k_no_channel it is let in again at the end; for
// a channel this function does not do that, but its caller handle_graphics.
// @retail 0x4022f7
void s_miniport::switch_graphics_channel(dword channel)
{
	s_registers *registers = this->registers;
	dword pending = REGISTER(registers, NV_PGRAPH_INTR);
	if (pending != 0)
		handle_graphics();
	dword access = REGISTER(registers, NV_PGRAPH_FIFO);
	WRITE(registers, NV_PGRAPH_FIFO, 0);
	wait_for_graphics();
	if (graphics_channel != channel)
		save_graphics_channel(graphics_channel);
	graphics_channel = channel;
	if (channel == k_no_channel)
	{
		WRITE(registers, NV_PGRAPH_CTX_CONTROL, NV_PGRAPH_CTX_CONTROL_DEVICE | NV_PGRAPH_CTX_CONTROL_TIME);
		WRITE(registers, k_pgraph_channel_state, k_channel_state_none);
		WRITE(registers, NV_PGRAPH_FIFO, access | 1);
		return;
	}
	if (contexts[channel] != 0)
	{
		// resets a part of the engine and clears 15 dwords in it; the reason is not known
		WRITE(registers, NV_PGRAPH_DEBUG_0, 0x70000);
		REGISTER(registers, NV_PGRAPH_DEBUG_0);
		WRITE(registers, NV_PGRAPH_DEBUG_0, 0);
		REGISTER(registers, NV_PGRAPH_DEBUG_0);
		WRITE(registers, NV_PGRAPH_RDI_INDEX, 0x3d0000);
		for (dword i = 0; i < 15; i++)
			WRITE(registers, NV_PGRAPH_RDI_DATA, 0);
	}
	// the engine reads the state of the new channel
	WRITE(registers, NV_PGRAPH_DEBUG_1, REGISTER(registers, NV_PGRAPH_DEBUG_1) | 0x1000000);
	dword bits = (channel & 0x1f) << 24;
	WRITE(registers, NV_PGRAPH_CTX_USER, bits);
	WRITE(registers, NV_PGRAPH_CHANNEL_CTX_POINTER, graphics_contexts[channel] & 0xffff);
	WRITE(registers, NV_PGRAPH_CHANNEL_CTX_TRIGGER, NV_PGRAPH_CHANNEL_CTX_TRIGGER_READ_IN);
	wait_for_graphics();
	WRITE(registers, NV_PGRAPH_CTX_USER, REGISTER(registers, NV_PGRAPH_CTX_USER) & 0xe0ffffff | bits);
	WRITE(registers, NV_PGRAPH_CTX_CONTROL, NV_PGRAPH_CTX_CONTROL_DEVICE | NV_PGRAPH_CTX_CONTROL_CHID | NV_PGRAPH_CTX_CONTROL_TIME);
	WRITE(registers, k_pgraph_channel_state, REGISTER(registers, k_pgraph_channel_state) & ~0x30000000);
}

// Lets the engine write the state of its current channel, which must be `channel`, to instance memory. Does nothing for k_no_channel.
// @retail 0x402418
void s_miniport::save_graphics_channel(dword channel)
{
	s_registers *registers = this->registers;
	if (channel != k_no_channel)
	{
		WRITE(registers, NV_PGRAPH_CHANNEL_CTX_POINTER, graphics_contexts[channel] & 0xffff);
		WRITE(registers, NV_PGRAPH_CHANNEL_CTX_TRIGGER, NV_PGRAPH_CHANNEL_CTX_TRIGGER_WRITE_OUT);
		wait_for_graphics();
		WRITE(registers, NV_PGRAPH_CTX_CONTROL, NV_PGRAPH_CTX_CONTROL_DEVICE);
	}
}

// Sets up the queue without a channel in it.
// @retail 0x402451
void s_miniport::start_fifo()
{
	s_registers *registers = this->registers;
	WRITE(registers, NV_PFIFO_CACHE1_DMA_FETCH, 0xf0078);      // 15 requests of 32 bytes, trigger 128 bytes: see open_fifo_channel
	WRITE(registers, NV_PFIFO_DMA_TIMESLICE, 0x101ffff);
	WRITE(registers, NV_PFIFO_DELAY_0, fifo_delay & 0x3ff);
	WRITE(registers, NV_PFIFO_CACHES, 0);
	WRITE(registers, NV_PFIFO_CACHE0_PUSH0, 0);
	WRITE(registers, NV_PFIFO_CACHE0_PULL0, 0);
	WRITE(registers, NV_PFIFO_CACHE1_PUSH0, 0);
	volatile dword *pull = &REGISTER(registers, NV_PFIFO_CACHE1_PULL0);
	*pull = 0;
	WRITE(registers, NV_PFIFO_CACHE1_DMA_PUSH, 0);
	switch_fifo_channel(k_queue_no_channel);
	WRITE(registers, NV_PFIFO_CACHE1_PUT, 0);
	WRITE(registers, NV_PFIFO_CACHE1_GET, 0);
	*pull = 1;
	WRITE(registers, NV_PFIFO_CACHE1_PUSH0, 1);
	WRITE(registers, NV_PFIFO_CACHES, 1);
	WRITE(registers, NV_PFIFO_CACHES, 0);
}

// Makes another channel the current one of the queue: writes the state of the old one to instance memory and loads that of the new one. Here it
// is only called with k_queue_no_channel, for which the two conditions on `channel` do nothing.
// @retail 0x4024d6
void s_miniport::switch_fifo_channel(dword channel)
{
	s_registers *registers = this->registers;
	dword caches = READ(registers, NV_PFIFO_CACHES);
	dword push = READ(registers, NV_PFIFO_CACHE1_PUSH0);
	dword pull = READ(registers, NV_PFIFO_CACHE1_PULL0);
	dword contexts = fifo_contexts;
	WRITE(registers, NV_PFIFO_CACHES, 0);
	WRITE(registers, NV_PFIFO_CACHE1_PUSH0, 0);
	WRITE(registers, NV_PFIFO_CACHE1_PULL0, 0);
	// the state of the old one
	dword old = READ(registers, NV_PFIFO_CACHE1_PUSH1) & NV_PFIFO_CACHE1_PUSH1_CHID;
	s_fifo_context *context = (s_fifo_context *)&REGISTER(registers, old * k_fifo_context_size + contexts);
	context->put = READ(registers, NV_PFIFO_CACHE1_DMA_PUT);
	context->get = READ(registers, NV_PFIFO_CACHE1_DMA_GET);
	context->reference = READ(registers, NV_PFIFO_CACHE1_REF);
	context->instance = READ(registers, NV_PFIFO_CACHE1_DMA_INSTANCE);
	context->state = READ(registers, NV_PFIFO_CACHE1_DMA_STATE);
	context->fetch = READ(registers, NV_PFIFO_CACHE1_DMA_FETCH);
	context->engine = READ(registers, NV_PFIFO_CACHE1_ENGINE);
	context->pull = READ(registers, NV_PFIFO_CACHE1_PULL1);
	context->acquire_value = READ(registers, NV_PFIFO_CACHE1_ACQUIRE_VALUE);
	context->acquire_time = READ(registers, NV_PFIFO_CACHE1_ACQUIRE_TIMESTAMP);
	context->acquire_timeout = READ(registers, NV_PFIFO_CACHE1_ACQUIRE_TIMEOUT);
	context->semaphore = READ(registers, NV_PFIFO_CACHE1_SEMAPHORE);
	context->subroutine = READ(registers, NV_PFIFO_CACHE1_DMA_SUBROUTINE);
	if (READ(registers, NV_PFIFO_CACHE1_PUSH1) & NV_PFIFO_CACHE1_PUSH1_MODE_DMA)
	{
		dword pending = READ(registers, NV_PFIFO_DMA);      // a bit for each channel that has still something to read
		dword changed = pending & ~(1 << old);
		if (READ(registers, NV_PFIFO_CACHE1_DMA_PUT) != READ(registers, NV_PFIFO_CACHE1_DMA_GET))
			changed |= 1 << old;
		WRITE(registers, NV_PFIFO_DMA, changed);
	}
	// the new one: does it read by DMA? Then its state
	WRITE(registers, NV_PFIFO_CACHE1_PUSH1, channel & NV_PFIFO_CACHE1_PUSH1_CHID);
	dword bit = 1 << channel;
	if ((dma_channels & bit) && channel != k_queue_no_channel)
		WRITE(registers, NV_PFIFO_CACHE1_PUSH1, READ(registers, NV_PFIFO_CACHE1_PUSH1) | NV_PFIFO_CACHE1_PUSH1_MODE_DMA);
	context = (s_fifo_context *)&REGISTER(registers, channel * k_fifo_context_size + contexts);
	WRITE(registers, NV_PFIFO_CACHE1_DMA_PUT, READ(&context->put, 0));
	WRITE(registers, NV_PFIFO_CACHE1_DMA_GET, READ(&context->get, 0));
	WRITE(registers, NV_PFIFO_CACHE1_REF, READ(&context->reference, 0));
	WRITE(registers, NV_PFIFO_CACHE1_DMA_INSTANCE, READ(&context->instance, 0));
	WRITE(registers, NV_PFIFO_CACHE1_DMA_STATE, READ(&context->state, 0));
	WRITE(registers, NV_PFIFO_CACHE1_DMA_FETCH, READ(&context->fetch, 0));
	WRITE(registers, NV_PFIFO_CACHE1_ENGINE, READ(&context->engine, 0));
	WRITE(registers, NV_PFIFO_CACHE1_PULL1, READ(&context->pull, 0));
	WRITE(registers, NV_PFIFO_CACHE1_ACQUIRE_VALUE, READ(&context->acquire_value, 0));
	WRITE(registers, NV_PFIFO_CACHE1_ACQUIRE_TIMESTAMP, READ(&context->acquire_time, 0));
	WRITE(registers, NV_PFIFO_CACHE1_ACQUIRE_TIMEOUT, READ(&context->acquire_timeout, 0));
	WRITE(registers, NV_PFIFO_CACHE1_SEMAPHORE, READ(&context->semaphore, 0));
	WRITE(registers, NV_PFIFO_CACHE1_DMA_SUBROUTINE, READ(&context->subroutine, 0));
	if ((dma_channels & (1 << channel)) && channel != k_queue_no_channel)
		WRITE(registers, NV_PFIFO_CACHE1_DMA_PUSH, 1);
	// the queue goes on as before
	WRITE(registers, NV_PFIFO_TIMESLICE, 0x1fffff);
	WRITE(registers, NV_PFIFO_CACHE1_PULL0, pull);
	WRITE(registers, NV_PFIFO_CACHE1_PUSH0, push);
	WRITE(registers, NV_PFIFO_CACHES, caches);
}

// Opens the channel `channel_number`. Clears its state in the graphics engine and enters that into the engine's table; then lets the queue read the
// push buffer that `object` describes. The first three parameters say how it fetches from memory: at most `requests` at a time, of `size` bytes each,
// as soon as `trigger` bytes are free in the queue.
// @retail 0x4026ce
void s_miniport::open_fifo_channel(dword requests, dword trigger, dword size, s_graphics_object *object)
{
	dword channel = channel_number;
	s_registers *registers = this->registers;
	REGISTER(registers, NV_PFIFO_CACHES);      // the function reads it and does not use what it says
	WRITE(registers, NV_PFIFO_CACHES, 0);
	// its state in the graphics engine
	dword i;
	for (i = 0; i < k_channel_state_size / 4; i++)
		((volatile dword *)registers)[context_instance * 4 + NV_PRAMIN / 4 + i] = 0;
	WRITE(registers, NV_PRAMIN + context_table * 16 + channel * 4, context_instance);
	graphics_contexts[channel] = context_instance;
	// its state in the queue
	dword place = channel * k_fifo_context_size + fifo_contexts;
	for (i = 0; i < k_fifo_context_size / 4; i++)
		WRITE(registers, place + i * 4, 0);
	s_fifo_context *context = (s_fifo_context *)&REGISTER(registers, place);
	context->instance = object->instance;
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
	// from bit 3 on the trigger, from bit 13 on the size, from bit 16 on the number of requests
	dword control = (((requests & 0x1f) << 3 | size & 7) << 10 | trigger & 0x1f) << 3;
	context->fetch = control;
	// it becomes the current one of the queue, with nothing to read yet; then the queue begins to work
	dword bit = 1 << channel;
	dma_channels |= bit;
	WRITE(registers, NV_PFIFO_MODE, dma_channels);
	WRITE(registers, NV_PFIFO_CACHE1_PUSH0, 0);
	WRITE(registers, NV_PFIFO_CACHE1_PULL0, 0);
	WRITE(registers, NV_PFIFO_CACHE1_PUSH1, channel & NV_PFIFO_CACHE1_PUSH1_CHID);
	if (dma_channels & bit)
		WRITE(registers, NV_PFIFO_CACHE1_PUSH1, REGISTER(registers, NV_PFIFO_CACHE1_PUSH1) | NV_PFIFO_CACHE1_PUSH1_MODE_DMA);
	WRITE(registers, NV_PFIFO_CACHE1_DMA_PUT, 0);
	WRITE(registers, NV_PFIFO_CACHE1_DMA_GET, 0);
	WRITE(registers, NV_PFIFO_CACHE1_DMA_INSTANCE, object->instance);
	WRITE(registers, NV_PFIFO_CACHE1_DMA_CTL, 0);
	WRITE(registers, NV_PFIFO_CACHE1_DMA_STATE, 0);
	WRITE(registers, NV_PFIFO_CACHE1_ENGINE, 0);
	WRITE(registers, NV_PFIFO_CACHE1_DMA_FETCH, control);
	if (dma_channels & bit)
		WRITE(registers, NV_PFIFO_CACHE1_DMA_PUSH, 1);
	WRITE(registers, NV_PFIFO_CACHE1_PULL0, 1);
	WRITE(registers, NV_PFIFO_CACHE1_PUSH0, 1);
	WRITE(registers, NV_PFIFO_CACHES, 1);
	used_channels |= 1 << channel;
}

// Writes one entry of the table in which the chip looks handles up. `hash` is the place, `engine` k_engine_graphics or 0.
// @retail 0x402868
void s_miniport::enter_handle(dword channel, dword instance, dword hash, dword handle, dword engine)
{
	s_registers *registers = this->registers;
	dword offset = handle_table + hash * k_handle_entry_size;
	WRITE(registers, offset, handle);
	WRITE(registers, offset + 4, ((channel | 0xffffff80) << 8 | engine) << 16 | instance & 0xffff);      // 0x80 becomes k_handle_valid
}

// For fill_graphics_context: WORD stands for a dword of the channel's state in the chip's instance memory, SET_WORD writes it, and NEXT writes the
// one at `next` and moves on. NEXT_TIMES writes the same value into several.
#define WORD(n) (((volatile dword *)registers)[(instance + INSTANCE(NV_PRAMIN)) * 4 + (n)])
#define SET_WORD(n, value) set_register(&WORD(n), value)
#define NEXT(value) WORD(next++) = value
#define NEXT_TIMES(count, value) for (i = 0; i < (count); i++) NEXT(value)

// Writes the state in which the graphics engine starts a channel into instance memory. The numbers are data; what most of them stand for is not
// known. `next` counts dwords from the start of the state, the remarks at the ends of the lines count bytes. The parts are
//   0x33c   single values
//   0x62c   blocks of zeros
//   0x1a9c  the vertex programs: 136 instructions of four dwords, all the same. The shape tells what it is, as in the next part
//   0x231c  the 192 vertex constants of four floats each
//   0x2f1c  the rest; the last dword is at 0x369c
// At first the last two parts are filled with zeros; then the function goes back and gives some of their words other values.
// @retail 0x402898
void s_miniport::fill_graphics_context()
{
	s_registers *registers = this->registers;
	dword instance = graphics_contexts[channel_number];
	dword i;
	dword next;
	SET_WORD(0, WORD(0) | 1);
	next = 0x33c / 4;
	NEXT(0xffff0000);      // 0x33c
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x340
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x350
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x360
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x370
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x380
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x390
	NEXT(0xfff0000); NEXT(0xfff0000); NEXT(0); NEXT(0);      // 0x3a0
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x3b0
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x3c0
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x3d0
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x3e0
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x3f0
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x400
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x410
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x420
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x430
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x440
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x450
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x460
	NEXT(0); NEXT(0); NEXT(0); NEXT(0x101);  // 0x470
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x480
	NEXT(0x111); NEXT(0); NEXT(0); NEXT(0);  // 0x490
	NEXT(0); NEXT(0); NEXT(0x44400000); NEXT(0);      // 0x4a0
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x4b0
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x4c0
	NEXT(0); NEXT(0x30303); NEXT(0x30303); NEXT(0x30303);      // 0x4d0
	NEXT(0x30303); NEXT(0); NEXT(0); NEXT(0);      // 0x4e0
	NEXT(0); NEXT(0x80000); NEXT(0x80000); NEXT(0x80000);      // 0x4f0
	NEXT(0x80000); NEXT(0); NEXT(0); NEXT(0x1012000);      // 0x500
	NEXT(0x1012000); NEXT(0x1012000); NEXT(0x1012000); NEXT(0x105b8);      // 0x510
	NEXT(0x105b8); NEXT(0x105b8); NEXT(0x105b8); NEXT(0x80008);      // 0x520
	NEXT(0x80008); NEXT(0x80008); NEXT(0x80008); NEXT(0);      // 0x530
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x540
	NEXT(0); NEXT(0); NEXT(0);      // 0x550
	NEXT_TIMES(8, 0x7ff0000);      // 0x55c
	NEXT_TIMES(8, 0x7ff0000);      // 0x57c
	NEXT(0);      // 0x59c
	NEXT(0); NEXT(0x4b7fffff); NEXT(0); NEXT(0);      // 0x5a0
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x5b0
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x5c0
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x5d0
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);      // 0x5e0
	NEXT(0); NEXT(0); NEXT(0); NEXT(1);      // 0x5f0
	NEXT(0); NEXT(0x4000); NEXT(0); NEXT(0);      // 0x600
	NEXT(1); NEXT(0); NEXT(0x40000); NEXT(0x10000);      // 0x610
	NEXT(0); NEXT(0); NEXT(0);      // 0x620
	NEXT_TIMES(35, 0);      // 0x62c
	NEXT_TIMES(29, 0);      // 0x6b8
	NEXT_TIMES(29, 0);      // 0x72c
	NEXT_TIMES(29, 0);      // 0x7a0
	NEXT_TIMES(2, 0);      // 0x814
	NEXT_TIMES(128, 0);      // 0x81c
	NEXT_TIMES(128, 0);      // 0xa1c
	NEXT_TIMES(128, 0);      // 0xc1c
	NEXT_TIMES(128, 0);      // 0xe1c
	NEXT_TIMES(192, 0);      // 0x101c
	NEXT_TIMES(480, 0);      // 0x131c
	for (i = 0; i < k_vertex_instruction_count; i++)      // 0x1a9c: vertex programs
	{
		NEXT(0x10700ff9); NEXT(0x436086c); NEXT(0xc001b); NEXT(0);
	}
	dword vertex_constants = next;
	NEXT_TIMES(k_vertex_constant_count * 4, 0);      // 0x231c: vertex constants
	dword block_2f1c = next;
	NEXT_TIMES(104, 0);      // 0x2f1c
	NEXT_TIMES(208, 0);      // 0x30bc
	dword block_33fc = next;
	NEXT_TIMES(4, 0);       // 0x33fc
	dword block_340c = next;
	NEXT_TIMES(20, 0);      // 0x340c
	NEXT_TIMES(15, 0);      // 0x345c
	NEXT_TIMES(14, 0);      // 0x3498
	NEXT_TIMES(68, 0);      // 0x34d0
	NEXT_TIMES(32, 0);      // 0x35e0
	NEXT_TIMES(15, 0);      // 0x3660
	SET_WORD(next, 0);      // 0x369c, the last one

	// back to the vertex constants
	next = vertex_constants + 56 * 4;      // constant 56 = 1, 0, 0, 0 as floats
	NEXT(0x3f800000); NEXT(0); NEXT(0); NEXT(0);
	next = vertex_constants + 60 * 4;      // 60 = 2, 1, 0.5, 0
	NEXT(0x40000000); NEXT(0x3f800000); NEXT(0x3f000000); NEXT(0);
	next = vertex_constants + 61 * 4;      // 61 = 2, 1, 0, -1
	NEXT(0x40000000); NEXT(0x3f800000); NEXT(0); NEXT(0xbf800000);
	next = vertex_constants + 62 * 4;      // 62 = 0, -1, 0, 0
	NEXT(0); NEXT(0xbf800000); NEXT(0); NEXT(0);
	next = vertex_constants + 57 * 4;      // 57 = 0, 1, 0, 0
	NEXT(0); NEXT(0x3f800000); NEXT(0); NEXT(0);
	next = vertex_constants + 63 * 4;      // 63 = 0, 0, 0, 0
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);

	// and to single words after them
	next = block_2f1c + 0x58;      // 0x307c
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);
	next = block_2f1c + 0x40;      // 0x301c
	NEXT(0); NEXT(0); NEXT(0xfe000); NEXT(0);
	next = block_2f1c + 0x44;      // 0x302c
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);
	next = block_2f1c + 0x4c;      // 0x304c
	NEXT(0); NEXT(0); NEXT(0); NEXT(0);
	next = block_2f1c + 0x60;      // 0x309c
	NEXT(0); NEXT(0x3f8); NEXT(0); NEXT(0);
	SET_WORD(block_33fc + 1, 0x2fe000);      // 0x3400
	SET_WORD(block_340c + 4, 0x1c527c);      // 0x341c
	SET_WORD(block_340c + 5, 0x1c527c);      // 0x3420
	SET_WORD(block_340c + 6, 0x1c527c);      // 0x3424
	SET_WORD(block_340c + 7, 0x1c527c);      // 0x3428
	SET_WORD(block_340c + 8, 0x1c527c);      // 0x342c
	SET_WORD(block_340c + 9, 0x1c527c);      // 0x3430
	SET_WORD(block_340c + 10, 0x1c527c);     // 0x3434
	SET_WORD(block_340c + 11, 0x1c527c);     // 0x3438
}

