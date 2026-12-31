// The audio processor with its 256 voices. Begin with c_processor::open and c_processor::take_voices. After them: starting it
// again after an error (restart_encoder, restart_signal_processors), the headroom of the mix bins, starting a group of voices
// together (start_group), and the title's effects and reverb. Its interrupt and its timers are in processor_events.cpp, and
// hardware.cpp sets up the hardware.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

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

extern dword g_encoder_restarts;      // how often the encoder was started again after an error; nothing reads it
extern "C" dword g_sound_processor_restart_count;      // how often both signal processors were; the game looks at it, because they lose their effects then

// Returns how many samples of each channel fit into the ring with plain samples: two channels, two bytes a sample.
static inline dword ring_samples() { return g_ring_sizes[_ring_samples] / 4; }

extern KINTERRUPT g_processor_interrupt;

// these are in processor_events.cpp
BOOLEAN __stdcall processor_interrupt(PKINTERRUPT, void *context);
void __stdcall processor_dpc(PKDPC, void *context, void *, void *);
void __stdcall processor_timer_dpc(PKDPC, void *context, void *, void *);
void __stdcall processor_shut_down(PHAL_SHUTDOWN_REGISTRATION registration);

// Prepares the lists; all processor voices are free. open does the rest.
// @retail 0x37e63c
c_processor::c_processor(c_device_settings *settings) : c_hardware(settings), free_voice_count(&g_free_voices), free_3d_voice_count(&g_free_3d_voices)
{
	for (dword i = 0; i < k_voice_list_count; i++)
		LIST_INIT(active[i]);
	LIST_INIT(ended);
	LIST_INIT(timers);
	LIST_INIT(events);
	*free_voice_count = k_voice_count - k_voice_3d_count;
	*free_3d_voice_count = k_voice_3d_count;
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
	if (dpc.Type == k_dpc_object)
	{
		KeRemoveQueueDpc(&dpc);
		dpc.Type = ~dpc.Type;
	}
	if (timer_dpc.Type == k_dpc_object)
	{
		KeRemoveQueueDpc(&timer_dpc);
		timer_dpc.Type = ~dpc.Type;    // as in the original not ~timer_dpc.Type: it is k_dpc_object again if the lines above have changed dpc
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
// the kernel does not connect the interrupt.
// @retail 0x37f298
HRESULT c_processor::open()
{
	HRESULT result = c_hardware::open();
	if (SUCCEEDED(result))
	{
		result = pages.open(k_voice_page_count);
		if (SUCCEEDED(result))
		{
			KIRQL irql;
			KeInitializeDpc(&dpc, processor_dpc, this);
			KeInitializeTimerEx(&timer, NotificationTimer);
			KeInitializeDpc(&timer_dpc, processor_timer_dpc, this);
			dword vector = HalGetInterruptVector(k_processor_interrupt, &irql);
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
	for (dword i = 0; i < k_mixbin_count && SUCCEEDED(result); i++)
		result = update_headroom(i);
	return result;
}

// Stops all voices, then the processor.
// @retail 0x37e6d4
void c_processor::stop()
{
	c_irql_lock lock;
	busy++;
	for (dword i = 0; i < k_voice_list_count; i++)
	{
		for (s_list *entry = active[i].next; entry != &active[i]; entry = entry->next)
			active_voice(entry)->stop_voice(0);
	}
	busy--;
	shut_down();
}

// Gives a voice as many processor voices as its channels need: from the first 64, which can be placed in space, if it asks for that
// (k_voice_first_64), else from the others. Fails if too few of these are free.
// @retail 0x37e737
HRESULT c_processor::take_voices(c_hardware_voice *voice)
{
	HRESULT result;
	c_irql_lock lock;
	busy++;
	dword *free;
	dword first = 0;
	if (voice->settings->flags & k_voice_first_64)
		free = free_3d_voice_count;
	else
	{
		free = free_voice_count;
		first = k_voice_3d_count;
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
		result = k_dserr_invalidcall;
	busy--;
	return result;
}

// Takes all processor voices of a voice back: they are free for others again.
// @retail 0x37e7c8
void c_processor::return_voices(c_hardware_voice *voice)
{
	c_irql_lock lock;
	busy++;
	for (word i = 0; i < voice->voice_count; i++)
	{
		dword number = voice->voices[i];
		voice->voices[i] = k_voice_number_none;
		voices[number] = 0;
		if (number < k_voice_3d_count)
			++*free_3d_voice_count;
		else
			++*free_voice_count;
	}
	busy--;
}

#define k_mark_wait_microseconds 100

// Waits until the processor has carried out all that is in its queue: sends a number, the mark, and waits until it arrives in
// memory. Goes on after k_mark_wait_microseconds even if it does not arrive.
// @retail 0x37e835
void c_processor::wait_for_marks()
{
	dword tries = k_mark_wait_microseconds;
	volatile dword *mark = (volatile dword *)g_shared_memory[_shared_mark].address;
	*mark = ~++g_last_mark;
	hold_marks(1);
	APU(MARK_ADDRESS) = g_shared_memory[_shared_mark].physical;
	APU(MARK_VALUE) = g_last_mark;
	hold_marks(0);
	while (*mark != g_last_mark && tries--)
		KeStallExecutionProcessor(1);
}

// Lets every voice that runs, or that has ended, look at what it has played (c_hardware_voice::poll).
// @retail 0x37e898
void c_processor::poll_voices()
{
	wait_for_marks();
	for (dword i = 0; i < k_voice_list_count; i++)
	{
		s_list *entry = active[i].next;
		while (entry != &active[i])
		{
			active_voice(entry)->poll();
			busy++;
			s_list *next = entry->next;   // the entry itself if the voice has left the list meanwhile: then from the start again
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
	set_run_mode(_run_stop);
	if (output.channels[_output_analog])
		output.channels[_output_analog]->reset();
	if (output.channels[_output_digital])
		output.channels[_output_digital]->reset();
	init_ring_registers();
	APU(ENCODER_RESET) = k_signal_processor_halted;
	init_encoder();
	if (output.channels[_output_analog])
		output.channels[_output_analog]->start(k_start_where_it_is);
	if (output.channels[_output_digital])
		output.channels[_output_digital]->start(k_start_where_it_is);
	set_run_mode(_run_normal);
}

// Starts both signal processors and both output channels again. c_processor::run_events does that when the encoder's memory was
// overwritten.
// @symbol ?size@?1??restart_signal_processors@c_processor@@QAEXXZ@4KA 0x385768
// @retail 0x37e9ab
void c_processor::restart_signal_processors()
{
	g_sound_processor_restart_count++;
	output.channels[_output_digital]->reset();
	output.channels[_output_analog]->reset();
	set_run_mode(_run_stop);
	// the processor of the effects, then that of the encoder, with the values that init_effects and init_encoder give the same registers
	APU(EFFECTS_RESET) = k_signal_processor_halted;
	APU_AT(0x3ff10) = 1;
	APU_AT(0x3ff14) = 0xff;
	APU(EFFECTS_RING_POSITION) = 0;
	APU(EFFECTS_RESET) = k_signal_processor_runs;
	APU(ENCODER_RESET) = k_signal_processor_halted;
	APU_AT(0x5ff10) = 1;
	APU_AT(0x5ff14) = 0xffffffff;
	APU(ENCODER_RESET) = k_signal_processor_runs;
	// the output rings: some of the registers that init_ring_registers sets
	static dword size = ring_samples();       // a static that shares its address with others, see c_hardware::init_ring_registers
	APU_AT(0x2008) = size;
	APU_AT(0x200c) = 0;
	APU_AT(0x2020) = 0x600;
	APU(OUTPUT_RING_POSITION) = k_sample_ring_first;
	APU_AT(APU_OUTPUT_RING_POSITION + APU_RING_STRIDE) = g_ring_sizes[_ring_samples] + k_encoded_ring_first;
	KeStallExecutionProcessor(k_signal_processors_start_time);
	set_run_mode(_run_normal);
	output.channels[_output_digital]->start(k_start_where_it_is);
	output.channels[_output_analog]->start(k_start_where_it_is);
}

// Handles the end of a processor voice. If it is the one with the last channels of its voice, the voice leaves the list of those
// that run. If it was stopped before, the stop is now complete; if not, its end is also reported to the deferred procedure.
// Ignores the end while the lists are being changed, and for voices that stay in their list (k_format_stays).
// @retail 0x37ea92
void c_processor::voice_ended(dword number)
{
	if (number < k_voice_count && !busy && !(PROCESSOR_VOICES[number].format & k_format_stays))
	{
		c_hardware_voice *voice = voices[number];
		if (number == voice->voices[voice->voice_count - 1] && voice->active_entry.next != &voice->active_entry)
			voice->unlink(1);
	}
}

// Sets the headroom register after those of the 32 mix bins, 0 to 7. What it belongs to does not show here. Always returns 0.
// @retail 0x37ec93
HRESULT c_processor::set_headroom(dword headroom)
{
	c_irql_lock lock;
	APU_WAIT(4);
	APU(HEADROOM_32) = headroom & k_headroom_mask;
	return 0;
}

// Tells the processor the headroom of a mix bin from the settings. Always returns 0.
// @retail 0x37ecca
HRESULT c_processor::update_headroom(dword mixbin)
{
	c_irql_lock lock;
	APU_WAIT(4);
	(&APU(MIXBIN_HEADROOM))[mixbin] = settings->headroom[mixbin] & k_headroom_mask;
	return 0;
}

// Counts a voice among those that will start together. Fails if they would be more than k_group_limit processor voices; the voice
// is then not counted.
// @retail 0x37ed0f
HRESULT c_processor::join_group(c_hardware_voice *voice)
{
	HRESULT result;
	dword before, count;
	result = 0;
	count = voice->voice_count;
	before = group_count;
	if (count + before > k_group_limit)
		result = k_dserr_invalidcall;
	else
		group_count = before + count;
	return result;
}

// Counts a voice no longer among those that will start together. Does not check whether join_group had taken it.
// @retail 0x37ed36
void c_processor::leave_group(c_hardware_voice *voice)
{
	group_count -= voice->voice_count;
}

// Starts all voices that wait for each other, at the same sample. Those that have another reason for a pause go on waiting for
// that. Fails if there is no memory for the list of their numbers; then all go on waiting. The list has places for the voices
// that join_group has counted. As in the original a voice that join_group has refused waits all the same
// (c_hardware_voice::set_pause). If no other voice was counted, nothing starts and it goes on waiting. Otherwise its numbers go into the
// list, too, and can go past the end of it; and if there are more than k_group_limit of them in all, the function waits forever for more
// room than the queue has.
// @retail 0x37ed47
HRESULT c_processor::start_group()
{
	HRESULT result = 0;
	dword resume = 0;             // for APU_VOICE_PAUSE: no k_voice_paused, and the number of the voice
	if (group_count)
	{
		word *numbers = (word *)sound_allocate(k_data_tag, group_count * sizeof(word), 1);
		result = HRESULT_FROM_POINTER(numbers);
		if (SUCCEEDED(result))
		{
			c_irql_lock lock;
			busy++;
			// the numbers of their processor voices
			dword i, count = 0;
			for (i = 0; i < k_voice_count; i++)
			{
				c_hardware_voice *voice = voices[i];
				if (voice)
				{
					if ((voice->flags & (k_state_any_pause | k_state_plays)) == (k_state_paused_for_group | k_state_plays))
					{
						for (dword j = 0; j < voice->voice_count; j++)
							numbers[count++] = voice->voices[j];
					}
					voice->flags &= ~k_state_paused_for_group;
				}
			}
			// starts them in one go
			group_count = 0;
			wait_for_room(count + k_group_extra_writes);
			APU(VOICE) = numbers[0];
			APU(VOICE_LOCK) = 1;
			for (i = 0; i < count; i++)
			{
				resume = resume & ~k_voice_number_mask | numbers[i];
				APU(VOICE_PAUSE) = resume;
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
		flags |= k_processor_title_effects;
	else
		flags &= ~k_processor_title_effects;
	return result;
}

// Hands the listener's reverb to the reverb effect, if it has changed and there is such an effect. That also has the processor take over
// all other changes that were made with k_effect_deferred, see c_effects::commit. If the effect's state cannot be read nothing happens. In this
// executable no function sets the listener's reverb, so this brings g_default_reverb at most, once; the title sets its rooms with XAudioSetEffectData.
// @retail 0x37ee86
void c_processor::update_reverb()
{
	c_fpu_state state;
	dword effect;
	if ((settings->reverb.dirty & k_changed_reverb) && (effect = settings->effect_map.reverb) != k_effect_none)
	{
		s_reverb_program program;
		if (SUCCEEDED(effects->get_data(effect, 0, &program, k_reverb_parameters)))
		{
			reverb_convert(&settings->reverb, &program);
			program.flags |= k_reverb_changed;
			effects->set_data(settings->effect_map.reverb, k_reverb_flags, &program.flags, sizeof(program.flags), k_effect_deferred);
			effects->set_data(settings->effect_map.reverb, k_reverb_parameters, program.parameters, sizeof(program.parameters), k_effect_deferred);
			effects->commit(0, 0);
		}
	}
}
