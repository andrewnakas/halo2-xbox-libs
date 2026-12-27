// Sets up the audio processor, its two signal processors and the output: begin with c_hardware::open. What comes afterwards, the
// voices and their interrupts, stands in processor.cpp.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern const s_mixbin_volume *g_space_mixbins;

// the register 0x3ff10; nothing here shows what its bits do
union u_control { dword value; struct { dword field_0_0 : 1; dword field_0_1 : 2; dword field_0_3 : 1; dword rest : 28; }; };

union u_switch { dword value; struct { dword on : 1; dword rest : 31; }; };   // a register with a switch in bit 0

inline dword ring_samples() { return SAMPLE_RING_SIZE / 4; }   // samples of two channels, two bytes each

// Returns the size of both output rings together, in bytes.
__forceinline dword rings_size()
{
	dword size = 0;
	for (dword i = 0; i < RING_COUNT; i++)
		size += g_ring_sizes[i];
	return size;
}

// Shares the settings; open does the rest.
// @retail 0x384721
c_hardware::c_hardware(c_device_settings *in)
{
	settings = SHARE(c_device_settings, in);
}

// Frees the signal processors and all shared memory.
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
	for (dword i = 0; i < SHARED_COUNT; i++)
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

// Sets up the whole audio processor and the output, and starts both. Fails if there is no memory or if the codec does not answer;
// what was made so far then stays until the end of the object.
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
		set_run_mode(RUN_NORMAL);
		output.channels[OUTPUT_DIGITAL]->start(START_WHERE_IT_IS);
		output.channels[OUTPUT_ANALOG]->start(START_WHERE_IT_IS);
	}
	return result;
}

// Allocates the 16 blocks that the processor shares. If enough is left at the end of a block's last page, the shared heap takes the
// block over, to give away the rest; else the block stays with this object. Fails if there is no memory.
// @retail 0x3848b6
HRESULT c_hardware::allocate_shared_memory()
{
	HRESULT result = 0;
	struct { dword size, alignment; } blocks[SHARED_COUNT];
	blocks[SHARED_SCRATCH].size = SCRATCH_SIZE;
	blocks[SHARED_SCRATCH].alignment = PAGE_SIZE;
	blocks[SHARED_RINGS].size = rings_size();
	blocks[SHARED_RINGS].alignment = PAGE_SIZE;
	blocks[SHARED_MARK].size = 4;
	blocks[SHARED_MARK].alignment = PAGE_SIZE;
	blocks[SHARED_VOICES].size = VOICE_COUNT * sizeof(s_voice_registers);
	blocks[SHARED_VOICES].alignment = 0x8000;
	blocks[SHARED_NOTIFICATIONS].size = (FIRST_VOICE_NOTIFICATION + VOICE_COUNT * NOTIFICATIONS_PER_VOICE) * sizeof(s_notification);
	blocks[SHARED_NOTIFICATIONS].alignment = 0x4000;
	blocks[SHARED_PAGES].size = (VOICE_PAGE_COUNT + 1) * sizeof(s_page_entry);
	blocks[SHARED_PAGES].alignment = 0x4000;
	blocks[SHARED_PIECES].size = VOICE_COUNT * PARTS_PER_VOICE * PIECES_PER_PART * sizeof(s_piece);
	blocks[SHARED_PIECES].alignment = 0x4000;
	blocks[SHARED_7].size = 0x2000;
	blocks[SHARED_7].alignment = 0x4000;
	blocks[SHARED_8].size = 0x2000;
	blocks[SHARED_8].alignment = 0x4000;
	blocks[SHARED_SCRATCH_PAGES].size = (SCRATCH_SIZE >> PAGE_SHIFT) * sizeof(s_page_entry);
	blocks[SHARED_SCRATCH_PAGES].alignment = 0x4000;
	blocks[SHARED_RING_PAGES].size = (blocks[SHARED_RINGS].size >> PAGE_SHIFT) * sizeof(s_page_entry);
	blocks[SHARED_RING_PAGES].alignment = 0x4000;
	blocks[SHARED_RETURNS].size = PAGE_SIZE;
	blocks[SHARED_RETURNS].alignment = 0x4000;
	blocks[SHARED_EFFECTS].size = EFFECTS_MEMORY_SIZE;
	blocks[SHARED_EFFECTS].alignment = 0x4000;
	blocks[SHARED_EFFECTS_PAGES].size = ((EFFECTS_MEMORY_SIZE >> PAGE_SHIFT) + MAX_SCRATCH_PAGES) * sizeof(s_page_entry);
	blocks[SHARED_EFFECTS_PAGES].alignment = 0x4000;
	blocks[SHARED_ENCODER].size = (encoder_image_size() / PAGE_SIZE + 1 + ENCODER_INPUT_PAGES) * PAGE_SIZE;
	blocks[SHARED_ENCODER].alignment = 0x4000;
	blocks[SHARED_ENCODER_PAGES].size = (blocks[SHARED_ENCODER].size >> PAGE_SHIFT) * sizeof(s_page_entry);
	blocks[SHARED_ENCODER_PAGES].alignment = 0x4000;
	if (g_shared_heap)
		heap = SHARE(c_shared_heap, g_shared_heap);
	else
	{
		heap = new c_shared_heap;
		result = HRESULT_FROM_POINTER(heap);
	}
	for (dword i = 0; i < SHARED_COUNT && SUCCEEDED(result); i++)
	{
		g_shared_memory[i].size = blocks[i].size;
		result = shared_memory_allocate(&g_shared_memory[i], blocks[i].alignment, PAGE_READWRITE);
		if (SUCCEEDED(result))
			g_shared_memory[i].owned = !heap->add_region(g_shared_memory[i].address, (g_shared_memory[i].size + PAGE_MASK) / PAGE_SIZE * PAGE_SIZE, g_shared_memory[i].size);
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

// Brings the processor's registers to their first values. Never fails.
// @retail 0x3847e9
HRESULT c_hardware::init_registers()
{
	APU(INTERRUPTS_ENABLED) = 0x80 | INTERRUPT_VOICES | INTERRUPT_FRONT_END | INTERRUPT_ENCODER;   // enable_interrupts sets bit 0
	APU(FRONT_END) = FRONT_END_STOPPED | 8;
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
	set_front_end(FRONT_END_GO);
	set_front_end(FRONT_END_SWITCH_ON);
	set_run_mode(RUN_SET_LOW_BITS);
	return 0;
}

// Sets the registers of the part that plays the voices: its tables, and the mix bins of voices in space. Never fails.
// @retail 0x383fee
HRESULT c_hardware::init_voices()
{
	APU_WAIT(8 * 4);
	// every voice stands alone: its next one is itself
	for (dword i = 0; i < VOICE_COUNT; i++)
		g_processor_voices[i].next_and_pitch = i & 0xffff;
	APU(VOICES_ADDRESS) = g_shared_memory[SHARED_VOICES].physical;
	APU_AT(0x2038) = g_shared_memory[SHARED_7].physical;
	APU_AT(0x203c) = g_shared_memory[SHARED_8].physical;
	APU(PAGES_ADDRESS) = g_shared_memory[SHARED_PAGES].physical;
	APU(PIECES_ADDRESS) = g_shared_memory[SHARED_PIECES].physical;
	APU(NOTIFICATIONS_ADDRESS) = g_shared_memory[SHARED_NOTIFICATIONS].physical;
	APU_AT(0x202a4) = 0xfff;
	APU_AT(0x202b0) = 0xfff;
	APU_AT(0x202a0) = 0xfff;
	APU_AT(0x202a8) = 0xfff;
	APU_AT(0x202ac) = 0xfff;
	APU(PAGE) = RETURNS_PAGE;
	APU(PAGE_ADDRESS) = g_shared_memory[SHARED_RETURNS].physical;
	APU(SPACE_MIXBINS) = (((g_space_mixbins[3].mixbin & 0x1f) << 8 | g_space_mixbins[2].mixbin & 0x1f) << 8 | g_space_mixbins[1].mixbin & 0x1f) << 8 | g_space_mixbins[0].mixbin & 0x1f;
	return 0;
}

// Opens the output and gives both channels the rings that they will play; c_hardware::open starts them. The digital channel gets
// the ring with the encoded stream if the console plays one, else both get the ring with the plain samples. Fails if the codec
// does not answer or there is no memory.
// @retail 0x3843a4
HRESULT c_hardware::init_output()
{
	dword address = g_shared_memory[SHARED_RINGS].physical;
	HRESULT result = output.open(OUTPUT_AT_ONCE);
	if (SUCCEEDED(result))
		result = output.open_channel(OUTPUT_ANALOG, 0);
	if (SUCCEEDED(result))
		result = output.channels[OUTPUT_ANALOG]->open(0, 0, 0);
	if (SUCCEEDED(result))
	{
		output.channels[OUTPUT_ANALOG]->add_block(address, SAMPLE_RING_SIZE);
		result = output.open_channel(OUTPUT_DIGITAL, 0);
	}
	if (SUCCEEDED(result))
		result = output.channels[OUTPUT_DIGITAL]->open(0, 0, 0);
	if (SUCCEEDED(result))
	{
		if (g_speaker_configuration & SPEAKERS_ENCODED)
		{
			output.channels[OUTPUT_DIGITAL]->add_block(address + SAMPLE_RING_SIZE, ENCODED_RING_SIZE);
			output.channels[OUTPUT_DIGITAL]->set_digital_format(DIGITAL_48000 | DIGITAL_NO_SAMPLES);
		}
		else
		{
			output.channels[OUTPUT_DIGITAL]->add_block(address, SAMPLE_RING_SIZE);
			output.channels[OUTPUT_DIGITAL]->set_digital_format(DIGITAL_48000);
		}
	}
	return result;
}

// Starts both signal processors and gives them 10 milliseconds.
// @retail 0x3846f5
HRESULT c_hardware::start_signal_processors()
{
	HRESULT result = init_effects();
	if (SUCCEEDED(result))
	{
		result = init_encoder();
		if (SUCCEEDED(result))
			KeStallExecutionProcessor(SIGNAL_PROCESSORS_START_TIME);
	}
	return result;
}

// Sets up and starts the signal processor of the effects; the first time it also loads its program. Fails if there is no memory
// for the object; the processor starts all the same.
// @retail 0x3840c1
HRESULT c_hardware::init_effects()
{
	APU(SCRATCH_PAGES_ADDRESS) = g_shared_memory[SHARED_SCRATCH_PAGES].physical;
	APU_AT(0x3ff00) = 0;
	APU_AT(0x3ff04) = 0;
	dword last = (g_shared_memory[SHARED_SCRATCH].size >> PAGE_SHIFT) - 1;
	APU(SCRATCH_LAST_PAGE) = last;
	APU(SCRATCH_LAST_PAGE_2) = last;
	APU(EFFECTS_RING_START) = 0;
	APU(EFFECTS_RING_END) = SCRATCH_SIZE;
	s_page_entry *table = (s_page_entry *)g_shared_memory[SHARED_SCRATCH_PAGES].address;
	for (dword i = 0, offset = 0; i < SCRATCH_SIZE >> PAGE_SHIFT; i++, table++)
	{
		dword address = g_shared_memory[SHARED_SCRATCH].physical + offset;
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
	HRESULT result = 0;
	if (!effects)
	{
		effects = new c_effects;
		result = HRESULT_FROM_POINTER(effects);
		if (SUCCEEDED(result))
			effects->load_default_image();
	}
	dword value;
	u_control control;
	APU(EFFECTS_RESET) = SIGNAL_PROCESSOR_HALTED;
	// only these two bits are set, the others are whatever lies on the stack, in the executable as well
	control.field_0_3 = 0;
	control.field_0_0 = 1;
	APU_AT(0x3ff10) = control.value;
	APU_AT(0x3ff14) = 0xff;
	// every ring starts at its beginning
	value = APU(EFFECTS_RING_START);
	APU(EFFECTS_RING_POSITION) = value;
	value = APU_AT(APU_EFFECTS_RING_START + APU_RING_REGISTERS);
	APU_AT(APU_EFFECTS_RING_POSITION + APU_RING_REGISTERS) = value;
	value = APU_AT(APU_EFFECTS_RING_START + 2 * APU_RING_REGISTERS);
	APU_AT(APU_EFFECTS_RING_POSITION + 2 * APU_RING_REGISTERS) = value;
	value = APU_AT(APU_EFFECTS_RING_START + 3 * APU_RING_REGISTERS);
	APU_AT(APU_EFFECTS_RING_POSITION + 3 * APU_RING_REGISTERS) = value;
	APU(EFFECTS_RESET) = SIGNAL_PROCESSOR_RUNS;
	return result;
}

// Sets up and starts the signal processor of the encoder; the first time it also loads its program. Also used to start it again
// after an error. Fails if there is no memory for the object; the processor starts all the same.
// @retail 0x384200
HRESULT c_hardware::init_encoder()
{
	HRESULT result = 0;
	APU(ENCODER_RESET) = SIGNAL_PROCESSOR_HALTED;
	long created = encoder == 0;
	if (created)
	{
		encoder = new c_encoder;
		result = HRESULT_FROM_POINTER(encoder);
		if (SUCCEEDED(result))
			encoder->open(effects);
	}
	APU(RING_PAGES_ADDRESS) = g_shared_memory[SHARED_RING_PAGES].physical;
	APU_AT(0x5ff00) = 0;
	APU_AT(0x5ff04) = 0;
	APU(RING_LAST_PAGE) = (g_shared_memory[SHARED_RINGS].size >> PAGE_SHIFT) - 1;
	s_page_entry *table = (s_page_entry *)g_shared_memory[SHARED_RING_PAGES].address;
	dword page = 0;
	for (dword i = 0; i < RING_COUNT; i++)
	{
		dword n;
		for (n = 0; n < g_ring_sizes[i] >> PAGE_SHIFT; n++)
		{
			table[page + n].address = g_shared_memory[SHARED_RINGS].physical + (page + n) * PAGE_SIZE;
			table[page + n].control = 0;
		}
		dword start = page << PAGE_SHIFT;
		APU_AT(APU_OUTPUT_RING_START + i * APU_RING_REGISTERS) = start;
		APU_AT(APU_OUTPUT_RING_END + i * APU_RING_REGISTERS) = g_ring_sizes[i] + start;
		page += n;
	}
	if (SUCCEEDED(result) && created)
	{
		encoder->set_analog_output(RING_SAMPLES, SAMPLE_RING_SIZE);
		encoder->set_digital_output(RING_ENCODED, ENCODED_RING_SIZE);
		effects->map_returns((const s_block *)&g_shared_memory[SHARED_RETURNS], 1);
		if ((g_speaker_configuration & SPEAKERS_KIND) != SPEAKERS_SURROUND && !(g_speaker_configuration & SPEAKERS_ENCODED))
		{
			dword *settings = encoder->get_settings();
			settings[1] = 0;
			settings[2] = 0;
			settings[3] = (g_speaker_configuration & SPEAKERS_KIND) != SPEAKERS_MONO ? 2 : 1;   // the number of channels
		}
	}
	APU_AT(0x5ff5c) = 0;
	APU_AT(0x5ff10) = 1;
	APU_AT(0x5ff14) = 0xffffffff;
	APU(ENCODER_RESET) = SIGNAL_PROCESSOR_RUNS;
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

// Stops or starts the front end, the part of the processor that carries out the writes to the voice registers. `mode` is a
// FRONT_END_ number.
// @retail 0x3844cb
void c_hardware::set_front_end(dword mode)
{
	c_irql_lock lock;
	dword value = APU(FRONT_END);
	switch (mode)
	{
	case FRONT_END_STOP:
		value = value & ~(FRONT_END_STATE & ~FRONT_END_STOPPED) | FRONT_END_STOPPED;
		break;
	case FRONT_END_GO:
		value &= ~FRONT_END_STATE;
		break;
	case FRONT_END_SWITCH_ON:
		value |= FRONT_END_ON;
		break;
	case FRONT_END_SWITCH_OFF:
		value &= ~FRONT_END_ON;
		break;
	}
	APU(FRONT_END) = value;
}

// Stops or starts the processing of voices and effects. `mode` is a RUN_ number.
// @retail 0x384526
void c_hardware::set_run_mode(dword mode)
{
	c_irql_lock lock;
	dword value = APU(RUN);
	switch (mode)
	{
	case RUN_STOP:
		value &= ~(RUN_ON | RUN_ON_2);
		break;
	case RUN_NORMAL:
		value = value & ~RUN_ON_2 | RUN_ON;
		break;
	case RUN_SECOND_BIT_ONLY:
		value = value & ~RUN_ON | RUN_ON_2;
		break;
	case RUN_BOTH_BITS:
		value |= RUN_ON | RUN_ON_2;
		break;
	case RUN_SET_LOW_BITS:
		value |= RUN_LOW_BITS;
		break;
	case RUN_CLEAR_LOW_BITS:
		value &= ~RUN_LOW_BITS;
		break;
	}
	APU(RUN) = value;
}

// Sets where in the output rings the processor starts.
// @symbol ?size@?1??init_ring_registers@c_hardware@@QAEXXZ@4KA 0x385768
// @retail 0x38467b
void c_hardware::init_ring_registers()
{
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
	APU(OUTPUT_RING_POSITION) = SAMPLE_RING_FIRST;
	APU_AT(APU_OUTPUT_RING_POSITION + APU_RING_REGISTERS) = SAMPLE_RING_SIZE + ENCODED_RING_FIRST;
}

// Lets the processor pass over the voices. Returns 1 if it was running; if not, it does nothing and returns 0. It waits until the
// processor reports that it has done so, about 0.7 milliseconds at most, or all this time if there is no memory for reports yet;
// the result does not show whether the report came. If `idle` is 0 the processor goes on with the voices, and the result means
// nothing.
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
		if (!(APU(FRONT_END) & FRONT_END_STATE) && 0 != (APU(RUN) & (RUN_ON | RUN_ON_2)))
		{
			result = 1;
			APU_WAIT(4);
			APU(VOICES_ON) = 0;
			if (g_shared_memory[SHARED_NOTIFICATIONS].address)
			{
				notifier.entries = (s_notification *)g_shared_memory[SHARED_NOTIFICATIONS].address;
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
	set_front_end(FRONT_END_STOP);
	set_run_mode(RUN_STOP);
	// all three lists of voices are empty
	APU(LIST_TOP) = VOICE_NUMBER_NONE;
	APU_AT(APU_LIST_TOP + APU_LIST_SIZE) = VOICE_NUMBER_NONE;
	APU_AT(APU_LIST_TOP + 2 * APU_LIST_SIZE) = VOICE_NUMBER_NONE;
	APU(LIST_CURRENT) = VOICE_NUMBER_NONE;
	APU_AT(APU_LIST_CURRENT + APU_LIST_SIZE) = VOICE_NUMBER_NONE;
	APU_AT(APU_LIST_CURRENT + 2 * APU_LIST_SIZE) = VOICE_NUMBER_NONE;
	APU(LIST_NEXT) = VOICE_NUMBER_NONE;
	APU_AT(APU_LIST_NEXT + APU_LIST_SIZE) = VOICE_NUMBER_NONE;
	APU_AT(APU_LIST_NEXT + 2 * APU_LIST_SIZE) = VOICE_NUMBER_NONE;
	APU(EFFECTS_RESET) = SIGNAL_PROCESSOR_OFF;
	APU(ENCODER_RESET) = SIGNAL_PROCESSOR_HALTED;
	output.close();
}
