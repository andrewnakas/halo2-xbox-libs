// Sets up the audio processor, its two signal processors and the output: begin with c_hardware::open. What comes afterward is in
// processor.cpp, the voices, and in processor_events.cpp, their interrupts.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"
#include "layout_checks.h"

// Register 0x3ff10. The names describe what init_effects writes. The functions of the bits are unknown.
union u_control { dword value; struct { dword set_on_init : 1; dword untouched_bits : 2; dword clear_on_init : 1; dword rest : 28; }; };
CHECK_SIZE(u_control, 0x4);

union u_switch { dword value; struct { dword on : 1; dword rest : 31; }; };   // a register with a switch in bit 0
CHECK_SIZE(u_switch, 0x4);

// Returns how many samples of each channel fit into the ring with plain samples: two channels, two bytes a sample. In
// processor.cpp the same number comes from g_ring_sizes.
static inline dword ring_samples() { return k_sample_ring_size / 4; }

// Returns the size of both output rings together, in bytes.
__forceinline dword rings_size()
{
	dword size = 0;
	for (dword i = 0; i < k_ring_count; i++)
		size += g_ring_sizes[i];
	return size;
}

// Shares the settings; open does the rest.
// @retail 0x384721
c_hardware::c_hardware(c_device_settings *in)
{
	settings = SHARE(c_device_settings, in);
}

// Frees the signal processors and those shared blocks that belong to this object. The others belong to the shared heap, which
// frees them when nothing holds it anymore.
// @retail 0x384744
c_hardware::~c_hardware()
{
	if (effects)
	{
		delete effects;
		effects = 0;
	}
	if (encoder)
	{
		c_encoder *old = encoder;
		old->close();
		sound_free(old);
		encoder = 0;
	}
	for (dword i = 0; i < k_shared_count; i++)
	{
		if (g_shared_memory[i].owned)
		{
			if (g_shared_memory[i].address)
			{
				sound_contiguous_free(g_shared_memory[i].address);
				g_shared_memory[i].address = 0;
			}
		}
		else
			g_shared_memory[i].address = 0;
		g_shared_memory[i].physical = 0;
		g_shared_memory[i].size = 0;
	}
	RELEASE(settings);
	RELEASE(heap);
}

// Sets up the whole audio processor and the output, and starts both. Fails if there is no memory or if the output cannot be
// opened (c_output::open); what was made so far then stays until the end of the object.
// @retail 0x384bab
HRESULT c_hardware::open()
{
	shut_down();
	HRESULT result = allocate_shared_memory();
	if (SUCCEEDED(result))
		result = init_registers();
	if (SUCCEEDED(result))
		result = init_voices();
	if (SUCCEEDED(result))
		result = init_output();
	if (SUCCEEDED(result))
		result = start_signal_processors();
	if (SUCCEEDED(result))
	{
		set_run_mode(_run_normal);
		output.channels[_output_digital]->start(k_start_where_it_is);
		output.channels[_output_analog]->start(k_start_where_it_is);
	}
	return result;
}

// Allocates the 16 blocks that the processor shares. If enough is left at the end of a block's last page, the shared heap takes
// the block over, to give away the rest; else the block stays with this object. Fails if there is no memory; the blocks that are
// there then stay until the end of the object.
// @retail 0x3848b6
HRESULT c_hardware::allocate_shared_memory()
{
	HRESULT result = 0;
	// how large each block is, and to a multiple of what its address goes
	struct { dword size, alignment; } blocks[k_shared_count];
	blocks[_shared_scratch].size = SCRATCH_SIZE;
	blocks[_shared_scratch].alignment = PAGE_SIZE;
	blocks[_shared_rings].size = rings_size();
	blocks[_shared_rings].alignment = PAGE_SIZE;
	blocks[_shared_mark].size = sizeof(dword);
	blocks[_shared_mark].alignment = PAGE_SIZE;
	blocks[_shared_voices].size = k_voice_count * sizeof(s_voice_registers);
	blocks[_shared_voices].alignment = 0x8000;
	blocks[_shared_notifications].size = (k_first_voice_notification + k_voice_count * k_notifications_per_voice) * sizeof(s_notification);
	blocks[_shared_notifications].alignment = 0x4000;
	blocks[_shared_pages].size = (k_voice_page_count + 1) * sizeof(s_page_entry);
	blocks[_shared_pages].alignment = 0x4000;
	blocks[_shared_pieces].size = k_voice_count * k_parts_per_voice * k_pieces_per_part * sizeof(s_piece);
	blocks[_shared_pieces].alignment = 0x4000;
	blocks[_shared_7].size = 0x2000;
	blocks[_shared_7].alignment = 0x4000;
	blocks[_shared_8].size = 0x2000;
	blocks[_shared_8].alignment = 0x4000;
	blocks[_shared_scratch_pages].size = (SCRATCH_SIZE >> PAGE_SHIFT) * sizeof(s_page_entry);
	blocks[_shared_scratch_pages].alignment = 0x4000;
	blocks[_shared_ring_pages].size = (blocks[_shared_rings].size >> PAGE_SHIFT) * sizeof(s_page_entry);
	blocks[_shared_ring_pages].alignment = 0x4000;
	blocks[_shared_returns].size = PAGE_SIZE;
	blocks[_shared_returns].alignment = 0x4000;
	blocks[_shared_effects].size = k_effects_memory_size;
	blocks[_shared_effects].alignment = 0x4000;
	blocks[_shared_effects_pages].size = ((k_effects_memory_size >> PAGE_SHIFT) + k_max_scratch_pages) * sizeof(s_page_entry);
	blocks[_shared_effects_pages].alignment = 0x4000;
	blocks[_shared_encoder].size = (encoder_image_size() / PAGE_SIZE + 1 + k_encoder_input_pages) * PAGE_SIZE;
	blocks[_shared_encoder].alignment = 0x4000;
	blocks[_shared_encoder_pages].size = (blocks[_shared_encoder].size >> PAGE_SHIFT) * sizeof(s_page_entry);
	blocks[_shared_encoder_pages].alignment = 0x4000;
	// the shared heap, which may be there already; then the blocks
	if (g_shared_heap)
		heap = SHARE(c_shared_heap, g_shared_heap);
	else
	{
		heap = new c_shared_heap;
		result = HRESULT_FROM_POINTER(heap);
	}
	for (dword i = 0; i < k_shared_count && SUCCEEDED(result); i++)
	{
		g_shared_memory[i].size = blocks[i].size;
		result = shared_memory_allocate(&g_shared_memory[i], blocks[i].alignment, PAGE_READWRITE);
		if (SUCCEEDED(result))
			g_shared_memory[i].owned = !heap->add_region(g_shared_memory[i].address,
				(g_shared_memory[i].size + k_page_mask) / PAGE_SIZE * PAGE_SIZE, g_shared_memory[i].size);
	}
	return result;
}

// Allocates a block that the processor shares, of the size that is set in it, and notes its physical address. Fails if there is no
// memory.
// @retail 0x38463c
HRESULT __stdcall shared_memory_allocate(s_shared_memory *memory, dword alignment, dword protection)
{
	memory->address = sound_contiguous_allocate(memory->size, alignment, protection, 1);
	HRESULT result = HRESULT_FROM_POINTER(memory->address);
	if (SUCCEEDED(result))
		memory->physical = MmGetPhysicalAddress(memory->address);
	return result;
}

// Brings the processor's registers to their first values. Nothing here shows what those registers do that have only an address. Never fails.
// @retail 0x3847e9
HRESULT c_hardware::init_registers()
{
	APU(INTERRUPTS_ENABLED) = 0x80 | k_interrupt_voices | k_interrupt_front_end | k_interrupt_encoder;   // enable_interrupts sets bit 0
	APU(FRONT_END) = k_front_end_stopped | 8;
	APU(RUN) = 0;
	APU_AT(0x1500) = 0;
	APU_AT(0x1504) = 0x8000;
	APU_AT(0x1508) = 0x800040;
	APU_AT(0x150c) = 0;
	init_ring_registers();
	APU_AT(0x1104) = 0xff;
	APU_AT(0x1108) = 0x3f;
	APU_AT(0x111c) = 0x7f;
	APU_AT(0x1124) = 0x1fff;
	APU_AT(0x1138) = 0x7ff;
	APU_AT(0x1158) = 0x20;
	APU_AT(0x112c) = 0;
	APU_AT(0x1130) = 0x8000000;
	APU_AT(0x1140) = 0;
	APU_AT(0x1144) = 0x8000000;
	APU_AT(0x1150) = 0;
	APU_AT(0x1154) = 0x8000000;
	hold_marks(0);
	set_front_end(_front_end_go);
	set_front_end(_front_end_switch_on);
	set_run_mode(_run_set_low_bits);
	return 0;
}

// Sets the registers of the part that plays the voices: its tables, and the mix bins of voices in space. Never fails.
// @retail 0x383fee
HRESULT c_hardware::init_voices()
{
	APU_WAIT(8 * 4);
	// every voice stands alone: its next one is itself
	for (dword i = 0; i < k_voice_count; i++)
		PROCESSOR_VOICES[i].next_and_pitch = i & k_voice_number_mask;
	APU(VOICES_ADDRESS) = g_shared_memory[_shared_voices].physical;
	APU_AT(0x2038) = g_shared_memory[_shared_7].physical;
	APU_AT(0x203c) = g_shared_memory[_shared_8].physical;
	APU(PAGES_ADDRESS) = g_shared_memory[_shared_pages].physical;
	APU(PIECES_ADDRESS) = g_shared_memory[_shared_pieces].physical;
	APU(NOTIFICATIONS_ADDRESS) = g_shared_memory[_shared_notifications].physical;
	APU_AT(0x202a4) = 0xfff;
	APU_AT(0x202b0) = 0xfff;
	APU_AT(0x202a0) = 0xfff;
	APU_AT(0x202a8) = 0xfff;
	APU_AT(0x202ac) = 0xfff;
	APU(PAGE) = k_returns_page;
	APU(PAGE_ADDRESS) = g_shared_memory[_shared_returns].physical;
	APU(SPACE_MIXBINS) = (((g_space_mixbins.entries[3].mixbin & k_mixbin_number_mask) << 8
		| g_space_mixbins.entries[2].mixbin & k_mixbin_number_mask) << 8
		| g_space_mixbins.entries[1].mixbin & k_mixbin_number_mask) << 8
		| g_space_mixbins.entries[0].mixbin & k_mixbin_number_mask;
	return 0;
}

// Opens the output and gives both channels the rings that they will play; c_hardware::open starts them. The digital channel gets
// the ring with the encoded stream if the console plays one, else both get the ring with the plain samples. Fails as
// c_output::open does, or if there is no memory.
// @retail 0x3843a4
HRESULT c_hardware::init_output()
{
	dword address = g_shared_memory[_shared_rings].physical;
	HRESULT result = output.open(k_output_at_once);
	if (SUCCEEDED(result))
		result = output.open_channel(_output_analog, 0);
	if (SUCCEEDED(result))
		result = output.channels[_output_analog]->open(0, 0, 0);
	if (SUCCEEDED(result))
	{
		output.channels[_output_analog]->add_block(address, k_sample_ring_size);
		result = output.open_channel(_output_digital, 0);
	}
	if (SUCCEEDED(result))
		result = output.channels[_output_digital]->open(0, 0, 0);
	if (SUCCEEDED(result))
	{
		if (g_speaker_configuration & k_speakers_encoded)
		{
			output.channels[_output_digital]->add_block(address + k_sample_ring_size, k_encoded_ring_size);
			output.channels[_output_digital]->set_digital_format(k_digital_48000 | k_digital_no_samples);
		}
		else
		{
			output.channels[_output_digital]->add_block(address, k_sample_ring_size);
			output.channels[_output_digital]->set_digital_format(k_digital_48000);
		}
	}
	return result;
}

// Starts both signal processors and gives them 10 milliseconds. Fails if there is no memory for their objects.
// @retail 0x3846f5
HRESULT c_hardware::start_signal_processors()
{
	HRESULT result = init_effects();
	if (SUCCEEDED(result))
	{
		result = init_encoder();
		if (SUCCEEDED(result))
			KeStallExecutionProcessor(k_signal_processors_start_time);
	}
	return result;
}

// Sets the position of one of the four rings of the effects to its start.
__forceinline void rewind_effects_ring(dword ring)
{
	dword start = APU_AT(APU_EFFECTS_RING_START + ring * APU_RING_STRIDE);
	APU_AT(APU_EFFECTS_RING_POSITION + ring * APU_RING_STRIDE) = start;
}

// Sets up and starts the signal processor of the effects; the first time it also loads its program. Fails if there is no memory
// for the object; the processor starts anyway.
// @retail 0x3840c1
HRESULT c_hardware::init_effects()
{
	// the memory that it works in: tells it each page, in a table and once more in registers
	APU(SCRATCH_PAGES_ADDRESS) = g_shared_memory[_shared_scratch_pages].physical;
	APU_AT(0x3ff00) = 0;
	APU_AT(0x3ff04) = 0;
	dword last = (g_shared_memory[_shared_scratch].size >> PAGE_SHIFT) - 1;
	APU(SCRATCH_LAST_PAGE) = last;
	APU(SCRATCH_LAST_PAGE_2) = last;
	APU(EFFECTS_RING_START) = 0;
	APU(EFFECTS_RING_END) = SCRATCH_SIZE;
	s_page_entry *table = (s_page_entry *)g_shared_memory[_shared_scratch_pages].address;
	for (dword i = 0, offset = 0; i < SCRATCH_SIZE >> PAGE_SHIFT; i++, table++)
	{
		dword address = g_shared_memory[_shared_scratch].physical + offset;
		APU_WAIT(2 * 4);
		APU(SCRATCH_PAGE) = i;
		APU(SCRATCH_PAGE_ADDRESS) = address;
		offset += PAGE_SIZE;
		table->address = address;
		table->control = 0;
	}
	APU_WAIT(2 * 4);
	APU(SCRATCH_START) = 0;
	APU(SCRATCH_SIZE) = SCRATCH_SIZE;
	// its program
	HRESULT result = 0;
	if (!effects)
	{
		effects = new c_effects;
		result = HRESULT_FROM_POINTER(effects);
		if (SUCCEEDED(result))
			effects->load_default_image();
	}
	u_control control;
	APU(EFFECTS_RESET) = k_signal_processor_halted;
	// Only bits 0 and 3 are initialized here.
	control.clear_on_init = 0;
	control.set_on_init = 1;
	APU_AT(0x3ff10) = control.value;
	APU_AT(0x3ff14) = 0xff;
	// every ring starts at its beginning
	rewind_effects_ring(0);
	rewind_effects_ring(1);
	rewind_effects_ring(2);
	rewind_effects_ring(3);
	APU(EFFECTS_RESET) = k_signal_processor_runs;
	return result;
}

// Sets up and starts the signal processor of the encoder; the first time it also loads its program. Also used to start it again
// after an error. Fails if there is no memory for the object; the processor starts anyway.
// @retail 0x384200
HRESULT c_hardware::init_encoder()
{
	HRESULT result = 0;
	APU(ENCODER_RESET) = k_signal_processor_halted;
	long first_time = encoder == 0;
	if (first_time)
	{
		encoder = new c_encoder;
		result = HRESULT_FROM_POINTER(encoder);
		if (SUCCEEDED(result))
			encoder->open(effects);
	}
	// the pages of the output rings, and where each ring begins and ends
	APU(RING_PAGES_ADDRESS) = g_shared_memory[_shared_ring_pages].physical;
	APU_AT(0x5ff00) = 0;
	APU_AT(0x5ff04) = 0;
	APU(RING_LAST_PAGE) = (g_shared_memory[_shared_rings].size >> PAGE_SHIFT) - 1;
	s_page_entry *table = (s_page_entry *)g_shared_memory[_shared_ring_pages].address;
	dword page = 0;
	for (dword i = 0; i < k_ring_count; i++)
	{
		dword n;
		for (n = 0; n < g_ring_sizes[i] >> PAGE_SHIFT; n++)
		{
			table[page + n].address = g_shared_memory[_shared_rings].physical + (page + n) * PAGE_SIZE;
			table[page + n].control = 0;
		}
		dword start = page << PAGE_SHIFT;
		APU_AT(APU_OUTPUT_RING_START + i * APU_RING_STRIDE) = start;
		APU_AT(APU_OUTPUT_RING_END + i * APU_RING_STRIDE) = g_ring_sizes[i] + start;
		page += n;
	}
	// which ring gets what
	if (SUCCEEDED(result) && first_time)
	{
		encoder->set_analog_output(_ring_samples, k_sample_ring_size);
		encoder->set_digital_output(_ring_encoded, k_encoded_ring_size);
		effects->map_returns((const s_block *)&g_shared_memory[_shared_returns], 1);
		if ((g_speaker_configuration & k_speakers_kind) != k_speakers_surround && !(g_speaker_configuration & k_speakers_encoded))
		{
			dword *settings = encoder->get_settings();
			settings[1] = 0;      // nothing here shows what these two are
			settings[2] = 0;
			settings[3] = (g_speaker_configuration & k_speakers_kind) != k_speakers_mono ? 2 : 1;   // the number of channels
		}
	}
	APU_AT(0x5ff5c) = 0;
	APU_AT(0x5ff10) = 1;
	APU_AT(0x5ff14) = 0xffffffff;
	APU(ENCODER_RESET) = k_signal_processor_runs;
	return result;
}

// Sets bit 0 of a register, or clears it if `on` is 0, and leaves the other bits alone.
__forceinline void switch_register(dword offset, long on)
{
	c_irql_lock lock;
	u_switch control;
	control.value = APU_AT(offset);
	control.on = on != 0;
	APU_AT(offset) = control.value;
}

// Lets the processor raise interrupts; with 0 it raises none.
// @retail 0x38445d
void c_hardware::enable_interrupts(long on)
{
	switch_register(APU_INTERRUPTS_ENABLED, on);
}

// Sets or clears bit 0 of APU_HOLD. It is set while the registers of a mark are written, and when the processor is shut down.
// @retail 0x384494
void c_hardware::hold_marks(long on)
{
	switch_register(APU_HOLD, on);
}

// Stops or starts the front end, the part of the processor that carries out the writes to the voice registers. `mode` is an
// e_front_end.
// @retail 0x3844cb
void c_hardware::set_front_end(dword mode)
{
	c_irql_lock lock;
	dword value = APU(FRONT_END);
	switch (mode)
	{
	case _front_end_stop:
		value = value & ~(k_front_end_state & ~k_front_end_stopped) | k_front_end_stopped;
		break;
	case _front_end_go:
		value &= ~k_front_end_state;
		break;
	case _front_end_switch_on:
		value |= k_front_end_on;
		break;
	case _front_end_switch_off:
		value &= ~k_front_end_on;
		break;
	}
	APU(FRONT_END) = value;
}

// Stops or starts the processing of voices and effects. `mode` is an e_run; the last two only set or clear three bits beside that
// (k_run_low_bits).
// @retail 0x384526
void c_hardware::set_run_mode(dword mode)
{
	c_irql_lock lock;
	dword value = APU(RUN);
	switch (mode)
	{
	case _run_stop:
		value &= ~(k_run_on | k_run_on_2);
		break;
	case _run_normal:
		value = value & ~k_run_on_2 | k_run_on;
		break;
	case _run_second_bit_only:
		value = value & ~k_run_on | k_run_on_2;
		break;
	case _run_both_bits:
		value |= k_run_on | k_run_on_2;
		break;
	case _run_set_low_bits:
		value |= k_run_low_bits;
		break;
	case _run_clear_low_bits:
		value &= ~k_run_low_bits;
		break;
	}
	APU(RUN) = value;
}

// Sets where in the output rings the processor starts. The nine registers before that are not explained by anything here; four of
// them get the size of the ring with plain samples, or a number made from it.
// @symbol ?size@?1??init_ring_registers@c_hardware@@QAEXXZ@4KA 0x385768
// @retail 0x38467b
void c_hardware::init_ring_registers()
{
	// The executable calculates this number at the first call and keeps it, so it is a static. Its address is also that of the statics
	// in restart_signal_processors and XAudioSetEffectData, but each of the three has a mark of its own that it was set: in a
	// later call here the number is what the last of them has stored, which can also be the size of the reverb's parameters.
	static dword size = ring_samples();
	APU_AT(0x2008) = size;
	APU_AT(0x200c) = 0;
	APU_AT(0x2010) = size;
	APU_AT(0x2014) = size >> 1;
	APU_AT(0x2018) = size - 1;
	APU_AT(0x201c) = 0;
	APU_AT(0x2020) = 0x600;
	APU_AT(0x2024) = 0x100;
	APU_AT(0x2028) = 0x100;
	APU(OUTPUT_RING_POSITION) = k_sample_ring_first;
	APU_AT(APU_OUTPUT_RING_POSITION + APU_RING_STRIDE) = k_sample_ring_size + k_encoded_ring_first;
}

// Stops the processing of the voices if `idle` is not 0, or lets it go on. Returns 1 if the processor was running and has been
// asked to stop; if it was not running nothing happens and the result is 0. After asking it waits until the processor reports
// that it has stopped, about 0.7 milliseconds at most, or all this time if there is no memory for reports yet; the result does
// not show whether the report came. When the voices go on, the result means nothing.
// @retail 0x384a36
long c_hardware::set_idle(long idle)
{
	long tries = 667;             // one microsecond each
	c_notifier notifier;
	c_irql_lock lock;
	long result;
	if (idle)
	{
		result = 0;
		if (!(APU(FRONT_END) & k_front_end_state) && 0 != (APU(RUN) & (k_run_on | k_run_on_2)))
		{
			result = 1;
			APU_WAIT(4);
			APU(VOICES_ON) = 0;
			if (g_shared_memory[_shared_notifications].address)
			{
				notifier.entries = (s_notification *)g_shared_memory[_shared_notifications].address;
				notifier.count = 1;
				notifier.reset();
				APU(ASK_NOTIFICATION) = 2;
				while (!notifier.is_done(0))
				{
					KeStallExecutionProcessor(1);
					if (!tries--)
						break;
				}
				notifier.reset();
			}
			else
				KeStallExecutionProcessor(tries);
		}
	}
	else
	{
		APU_WAIT(4);
		APU(VOICES_ON) = 1;
	}
	return result;
}

// Stops the processor and its two signal processors, and closes the output.
// @retail 0x384b2e
void c_hardware::shut_down()
{
	set_idle(1);
	enable_interrupts(0);
	hold_marks(1);
	set_front_end(_front_end_stop);
	set_run_mode(_run_stop);
	// all three lists of voices are empty
	APU(LIST_TOP) = k_voice_number_none;
	APU_AT(APU_LIST_TOP + APU_LIST_STRIDE) = k_voice_number_none;
	APU_AT(APU_LIST_TOP + 2 * APU_LIST_STRIDE) = k_voice_number_none;
	APU(LIST_CURRENT) = k_voice_number_none;
	APU_AT(APU_LIST_CURRENT + APU_LIST_STRIDE) = k_voice_number_none;
	APU_AT(APU_LIST_CURRENT + 2 * APU_LIST_STRIDE) = k_voice_number_none;
	APU(LIST_NEXT) = k_voice_number_none;
	APU_AT(APU_LIST_NEXT + APU_LIST_STRIDE) = k_voice_number_none;
	APU_AT(APU_LIST_NEXT + 2 * APU_LIST_STRIDE) = k_voice_number_none;
	APU(EFFECTS_RESET) = k_signal_processor_off;
	APU(ENCODER_RESET) = k_signal_processor_halted;
	output.close();
}
