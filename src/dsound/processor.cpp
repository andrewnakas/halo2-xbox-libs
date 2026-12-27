// The audio processor with its 256 voices: begin with c_processor::open and c_processor::take_voices. Its hardware is set up in
// hardware.cpp.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern dword g_free_voices, g_free_3d_voices;

static dword g_last_mark;         // number of the last mark that was sent to the processor

// Takes the next voice out of the list of those that came to their end. Returns false if there is none; `voice` then stays as it
// was.
__forceinline bool take_ended_voice(c_processor *processor, c_hardware_voice **voice)
{
	processor->busy++;
	s_list *entry = list_unlink(processor->ended.next);
	processor->busy--;
	if (&processor->ended == entry)
		return false;
	*voice = ended_voice(entry);
	return true;
}

extern dword g_encoder_restarts, g_signal_processor_restarts;

inline dword ring_samples() { return g_ring_sizes[RING_SAMPLES] / 4; }   // samples of two channels, two bytes each

extern KINTERRUPT g_processor_interrupt;

// these stand in processor_events.cpp
BOOLEAN __stdcall processor_interrupt(PKINTERRUPT, void *context);
void __stdcall processor_dpc(PKDPC, void *context, void *, void *);
void __stdcall processor_timer_dpc(PKDPC, void *context, void *, void *);
void __stdcall processor_shut_down(PHAL_SHUTDOWN_REGISTRATION registration);

// Prepares the lists; all processor voices are free. open does the rest.
// @retail 0x37e63c
c_processor::c_processor(c_device_settings *settings) : c_hardware(settings), free_voice_count(&g_free_voices), free_3d_voice_count(&g_free_3d_voices)
{
	for (dword i = 0; i < VOICE_LIST_COUNT; i++)
		LIST_INIT(active[i]);
	LIST_INIT(ended);
	LIST_INIT(timers);
	LIST_INIT(events);
	*free_voice_count = VOICE_COUNT - VOICE_3D_COUNT;
	*free_3d_voice_count = VOICE_3D_COUNT;
}

// Stops the processor, then its interrupt, its timer and its deferred procedure.
// @retail 0x37ef65
c_processor::~c_processor()
{
	stop();
	if (g_processor_interrupt.ServiceRoutine)
	{
		KeDisconnectInterrupt(&g_processor_interrupt);
		g_processor_interrupt.ServiceRoutine = 0;
	}
	KeCancelTimer(&timer);
	if (dpc.Type == DPC_OBJECT)
	{
		KeRemoveQueueDpc(&dpc);
		dpc.Type = ~dpc.Type;
	}
	if (timer_dpc.Type == DPC_OBJECT)
	{
		KeRemoveQueueDpc(&timer_dpc);
		timer_dpc.Type = ~dpc.Type;
	}
	if (shutdown.NotificationRoutine)
	{
		HalRegisterShutdownNotification(&shutdown, 0);
		shutdown.NotificationRoutine = 0;
	}
	*free_voice_count = 0;
	*free_3d_voice_count = 0;
}

// Sets up the processor with its pages, timers and interrupt. Fails if there is no memory, if the codec does not answer, or if
// the interrupt is taken.
// @retail 0x37f298
HRESULT c_processor::open()
{
	HRESULT result = c_hardware::open();
	if (SUCCEEDED(result))
	{
		result = pages.open(VOICE_PAGE_COUNT);
		if (SUCCEEDED(result))
		{
			KIRQL irql;
			KeInitializeDpc(&dpc, processor_dpc, this);
			KeInitializeTimerEx(&timer, NotificationTimer);
			KeInitializeDpc(&timer_dpc, processor_timer_dpc, this);
			dword vector = HalGetInterruptVector(PROCESSOR_INTERRUPT, &irql);
			KeInitializeInterrupt(&g_processor_interrupt, processor_interrupt, this, vector, irql, LevelSensitive, 1);
			if (!KeConnectInterrupt(&g_processor_interrupt))
				result = E_FAIL;
			if (SUCCEEDED(result))
			{
				APU(INTERRUPTS) = 0xffffffff;
				enable_interrupts(1);
				shutdown.NotificationRoutine = processor_shut_down;
				HalRegisterShutdownNotification(&shutdown, 1);
				result = set_headroom(0);
			}
		}
	}
	for (dword i = 0; i < MIXBIN_COUNT && SUCCEEDED(result); i++)
		result = update_headroom(i);
	return result;
}

// Stops all voices, then the processor.
// @retail 0x37e6d4
void c_processor::stop()
{
	c_irql_lock lock;
	busy++;
	for (dword i = 0; i < VOICE_LIST_COUNT; i++)
	{
		for (s_list *entry = active[i].next; entry != &active[i]; entry = entry->next)
			active_voice(entry)->stop_voice(0);
	}
	busy--;
	shut_down();
}

// Gives a voice as many processor voices as its channels need: from the first 64, which can be placed in space, if it asks for that
// (VOICE_FIRST_64), else from the others. Fails if too few of these are free.
// @retail 0x37e737
HRESULT c_processor::take_voices(c_hardware_voice *voice)
{
	HRESULT result;
	c_irql_lock lock;
	busy++;
	dword *free;
	dword first = 0;
	if (voice->settings->flags & VOICE_FIRST_64)
		free = free_3d_voice_count;
	else
	{
		free = free_voice_count;
		first = VOICE_3D_COUNT;
	}
	if (voice->voice_count <= *free)
	{
		*free -= voice->voice_count;
		byte found = 0;
		for (dword i = first; found < voice->voice_count; i++)
		{
			if (!voices[(word)i])
			{
				voice->voices[found] = (word)i;
				voices[(word)i] = voice;
				found++;
			}
		}
		result = 0;
	}
	else
		result = DSERR_INVALIDCALL;
	busy--;
	return result;
}

// Takes the processor voices back.
// @retail 0x37e7c8
void c_processor::return_voices(c_hardware_voice *voice)
{
	c_irql_lock lock;
	busy++;
	for (word i = 0; i < voice->voice_count; i++)
	{
		dword number = voice->voices[i];
		voice->voices[i] = VOICE_NUMBER_NONE;
		voices[number] = 0;
		if (number < VOICE_3D_COUNT)
			++*free_3d_voice_count;
		else
			++*free_voice_count;
	}
	busy--;
}

// Waits until the processor has carried out all that stands in its queue: sends a number, the mark, and waits until it arrives in
// memory. Goes on after 100 microseconds even if it does not arrive.
// @retail 0x37e835
void c_processor::wait_for_marks()
{
	dword tries = 100;
	volatile dword *mark = (volatile dword *)g_shared_memory[SHARED_MARK].address;
	*mark = ~++g_last_mark;
	hold_marks(1);
	APU(MARK_ADDRESS) = g_shared_memory[SHARED_MARK].physical;
	APU(MARK_VALUE) = g_last_mark;
	hold_marks(0);
	while (*mark != g_last_mark && tries--)
		KeStallExecutionProcessor(1);
}

// Lets every voice that runs, or that has come to its end, look at what it has played (c_hardware_voice::poll).
// @retail 0x37e898
void c_processor::poll_voices()
{
	wait_for_marks();
	for (dword i = 0; i < VOICE_LIST_COUNT; i++)
	{
		s_list *entry = active[i].next;
		while (entry != &active[i])
		{
			active_voice(entry)->poll();
			busy++;
			s_list *next = entry->next;
			entry = next != entry ? next : active[i].next;
			busy--;
		}
	}
	c_hardware_voice *voice;
	while (take_ended_voice(this, &voice))
		voice->poll();
}

// Starts the encoder and both output channels again, after the encoder's processor has stopped with an error.
// @retail 0x37e93d
void c_processor::restart_encoder()
{
	g_encoder_restarts++;
	set_run_mode(RUN_STOP);
	if (output.channels[OUTPUT_ANALOG])
		output.channels[OUTPUT_ANALOG]->reset();
	if (output.channels[OUTPUT_DIGITAL])
		output.channels[OUTPUT_DIGITAL]->reset();
	init_ring_registers();
	APU(ENCODER_RESET) = SIGNAL_PROCESSOR_HALTED;
	init_encoder();
	if (output.channels[OUTPUT_ANALOG])
		output.channels[OUTPUT_ANALOG]->start(START_WHERE_IT_IS);
	if (output.channels[OUTPUT_DIGITAL])
		output.channels[OUTPUT_DIGITAL]->start(START_WHERE_IT_IS);
	set_run_mode(RUN_NORMAL);
}

// Starts both signal processors and both output channels again. c_processor::run_events does that when the encoder's memory was
// overwritten.
// @symbol ?size@?1??restart_signal_processors@c_processor@@QAEXXZ@4KA 0x385768
// @retail 0x37e9ab
void c_processor::restart_signal_processors()
{
	g_signal_processor_restarts++;
	output.channels[OUTPUT_DIGITAL]->reset();
	output.channels[OUTPUT_ANALOG]->reset();
	set_run_mode(RUN_STOP);
	APU(EFFECTS_RESET) = SIGNAL_PROCESSOR_HALTED;
	APU_AT(0x3ff10) = 1;
	APU_AT(0x3ff14) = 0xff;
	APU(EFFECTS_RING_POSITION) = 0;
	APU(EFFECTS_RESET) = SIGNAL_PROCESSOR_RUNS;
	APU(ENCODER_RESET) = SIGNAL_PROCESSOR_HALTED;
	APU_AT(0x5ff10) = 1;
	APU_AT(0x5ff14) = 0xffffffff;
	APU(ENCODER_RESET) = SIGNAL_PROCESSOR_RUNS;
	static dword size = ring_samples();
	APU_AT(0x2008) = size;
	APU_AT(0x200c) = 0;
	APU_AT(0x2020) = 0x600;
	APU(OUTPUT_RING_POSITION) = SAMPLE_RING_FIRST;
	APU_AT(APU_OUTPUT_RING_POSITION + APU_RING_REGISTERS) = g_ring_sizes[RING_SAMPLES] + ENCODED_RING_FIRST;
	KeStallExecutionProcessor(SIGNAL_PROCESSORS_START_TIME);
	set_run_mode(RUN_NORMAL);
	output.channels[OUTPUT_DIGITAL]->start(START_WHERE_IT_IS);
	output.channels[OUTPUT_ANALOG]->start(START_WHERE_IT_IS);
}

// Handles the end of a processor voice. If it is the one with the last channels of its voice, the voice leaves the list of those
// that run and is reported. Ignores the end while the lists are being changed, and for voices that stay in their list
// (FORMAT_STAYS).
// @retail 0x37ea92
void c_processor::voice_ended(dword number)
{
	if (number < VOICE_COUNT && !busy && !(g_processor_voices[number].format & FORMAT_STAYS))
	{
		c_hardware_voice *voice = voices[number];
		if (number == voice->voices[voice->voice_count - 1] && voice->active_entry.next != &voice->active_entry)
			voice->unlink(1);
	}
}

// Sets the headroom register behind those of the 32 mix bins, 0 to 7. What it belongs to does not show here. Always returns 0.
// @retail 0x37ec93
HRESULT c_processor::set_headroom(dword headroom)
{
	c_irql_lock lock;
	APU_WAIT(4);
	APU(HEADROOM_32) = headroom & 7;
	return 0;
}

// Tells the processor the headroom of a mix bin from the settings. Always returns 0.
// @retail 0x37ecca
HRESULT c_processor::update_headroom(dword mixbin)
{
	c_irql_lock lock;
	APU_WAIT(4);
	(&APU(MIXBIN_HEADROOM))[mixbin] = settings->headroom[mixbin] & 7;
	return 0;
}

// Counts a voice among those that will start together. Fails if they would be more than 29 processor voices.
// @retail 0x37ed0f
HRESULT c_processor::join_group(c_hardware_voice *voice)
{
	HRESULT result;
	dword before, count;
	result = 0;
	count = voice->voice_count;
	before = group_count;
	if (count + before > GROUP_LIMIT)
		result = DSERR_INVALIDCALL;
	else
		group_count = before + count;
	return result;
}

// Counts a voice no longer among those that will start together.
// @retail 0x37ed36
void c_processor::leave_group(c_hardware_voice *voice)
{
	group_count -= voice->voice_count;
}

// Starts all voices that wait for each other, at the same sample. Those that have another reason for a pause go on waiting for
// that. Fails if there is no memory for the list of their numbers.
// @retail 0x37ed47
HRESULT c_processor::start_group()
{
	HRESULT result = 0;
	dword value = 0;
	if (group_count)
	{
		word *numbers = (word *)sound_allocate(data_tag, group_count * 2, 1);
		result = HRESULT_FROM_POINTER(numbers);
		if (SUCCEEDED(result))
		{
			c_irql_lock lock;
			busy++;
			dword i, count = 0;
			for (i = 0; i < VOICE_COUNT; i++)
			{
				c_hardware_voice *voice = voices[i];
				if (voice)
				{
					if ((voice->flags & (STATE_ANY_PAUSE | STATE_PLAYS)) == (STATE_PAUSED_FOR_GROUP | STATE_PLAYS))
					{
						for (dword j = 0; j < voice->voice_count; j++)
							numbers[count++] = voice->voices[j];
					}
					voice->flags &= ~STATE_PAUSED_FOR_GROUP;
				}
			}
			group_count = 0;
			wait_for_room(count + 3);
			APU(VOICE) = numbers[0];
			APU(VOICE_LOCK) = 1;
			for (i = 0; i < count; i++)
			{
				value = value & 0xffff0000 | numbers[i];
				APU(VOICE_PAUSE) = value;
			}
			APU(VOICE_LOCK) = 0;
			busy--;
		}
		if (!numbers)
			return result;
		sound_free(numbers);
	}
	return result;
}

// Loads the title's effects, and notes whether that has worked. On success `description` gets the table of the effects, see
// c_effects::load_image.
// @retail 0x379ebc
HRESULT c_processor::load_effects_image(void *image, dword size, void **description)
{
	HRESULT result = effects->load_image(image, size, description);
	if (SUCCEEDED(result))
		flags |= PROCESSOR_TITLE_EFFECTS;
	else
		flags &= ~PROCESSOR_TITLE_EFFECTS;
	return result;
}

// Hands the listener's reverb to the reverb effect, if it has changed and there is such an effect. If the effect's state cannot
// be read nothing happens.
// @retail 0x37ee86
void c_processor::update_reverb()
{
	c_fpu_state state;
	dword effect;
	if ((settings->reverb.dirty & CHANGED_REVERB) && (effect = settings->effect_map.reverb) != EFFECT_NONE)
	{
		s_reverb_program program;
		if (SUCCEEDED(effects->get_data(effect, 0, &program, REVERB_PARAMETERS)))
		{
			reverb_convert(&settings->reverb, &program);
			program.flags |= REVERB_CHANGED;
			effects->set_data(settings->effect_map.reverb, REVERB_FLAGS, &program.flags, sizeof(program.flags), EFFECT_DEFERRED);
			effects->set_data(settings->effect_map.reverb, REVERB_PARAMETERS, program.parameters, sizeof(program.parameters), EFFECT_DEFERRED);
			effects->commit(0, 0);
		}
	}
}
