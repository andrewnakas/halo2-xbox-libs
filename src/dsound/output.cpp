// The output: an AC'97 codec, whose bus master plays the output rings. Begin with c_output::open and c_output_channel::open. The
// interrupt itself goes on to the next block (k_output_at_once). The code can do four things that the library does not use: go on
// in a deferred procedure, play a queue of blocks, call a function after each one, and begin in the middle of a block (seek).
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern c_output *g_output;
extern KINTERRUPT g_output_interrupt;
extern const dword g_channel_interrupts[2];   // the bits of the two channels in the interrupt status, by _output_analog and _output_digital

#define k_codec_poll_limit        1000   // how often the library waits for the codec at most,
#define k_codec_poll_microseconds 20     // and how long each time: 20 milliseconds in all
#define k_queue_stop_count        2      // blocks: with no more of them a queue stops
#define k_queue_buffer_size       0x2000 // of c_output_channel::buffer, in bytes

#define FREE_CONTIGUOUS(p) if (p) { sound_contiguous_free(p); (p) = 0; }

BOOLEAN __stdcall output_take_interrupts(void *output);
BOOLEAN __stdcall output_interrupt(PKINTERRUPT, void *output);
void __stdcall output_dpc(PKDPC, void *output, void *, void *);
void __stdcall output_shut_down(HAL_SHUTDOWN_REGISTRATION *registration);

// Notes the address of the object, which is the only one of its kind, in g_output. Nothing here reads that.
// @retail 0x384c17
c_output::c_output()
{
	g_output = this;
}

// Closes the output and clears g_output.
// @retail 0x385372
c_output::~c_output()
{
	close();
	g_output = 0;
}

// Takes the codec into use. It resets and powers up the codec, connects the interrupt and sets full volume. With k_output_at_once
// the interrupt itself handles the blocks that were played. Fails with k_dserr_nodriver if the codec does not get ready,
// and with E_FAIL if it takes no command or if the kernel does not connect the interrupt.
// @retail 0x38537f
HRESULT c_output::open(dword in_flags)
{
	HRESULT result = 0;
	flags = in_flags;
	if (!codec_reset())
		result = k_dserr_nodriver;
	if (SUCCEEDED(result))
		result = power_up();
	if (SUCCEEDED(result))
	{
		for (dword i = 0; i < k_output_channel_count; i++)
			CODEC_BYTE(k_codec_channels + g_channel_registers[i] + k_channel_control) = k_channel_control_reset;
		if (!(flags & k_output_at_once))
			KeInitializeDpc(&dpc, output_dpc, this);
		KIRQL irql;
		dword vector = HalGetInterruptVector(k_codec_interrupt, &irql);
		KeInitializeInterrupt(&g_output_interrupt, output_interrupt, this, vector, irql, LevelSensitive, 1);
		if (!KeConnectInterrupt(&g_output_interrupt))
			result = E_FAIL;
		if (SUCCEEDED(result))
		{
			if (!codec_write(k_codec_master_volume, 0))
				result = E_FAIL;
		}
		if (SUCCEEDED(result))
		{
			if (!codec_write(k_codec_samples_volume, k_codec_samples_unchanged))
				result = E_FAIL;
		}
		if (SUCCEEDED(result))
		{
			shutdown.NotificationRoutine = output_shut_down;
			HalRegisterShutdownNotification(&shutdown, 1);
		}
	}
	return result;
}

// Gives back the interrupt, stops both channels and frees them.
// @retail 0x3852f4
void c_output::close()
{
	c_irql_lock lock;
	if (g_output_interrupt.ServiceRoutine)
	{
		KeDisconnectInterrupt(&g_output_interrupt);
		g_output_interrupt.ServiceRoutine = 0;
	}
	if (dpc.Type == k_dpc_object)
	{
		KeRemoveQueueDpc(&dpc);
		dpc.Type = ~dpc.Type;
	}
	if (shutdown.NotificationRoutine)
	{
		HalRegisterShutdownNotification(&shutdown, 0);
		shutdown.NotificationRoutine = 0;
	}
	for (dword i = 0; i < k_output_channel_count; i++)
		close_channel(i);
}

// Gives power to all parts of the codec. Fails if the codec takes no command.
// @retail 0x384ccd
HRESULT c_output::power_up()
{
	HRESULT result = 0;
	if (!codec_write(k_codec_power, 0))
		result = E_FAIL;
	return result;
}

// Waits while a condition of the codec holds, `tries` times k_codec_poll_microseconds; `result` becomes 0 if it still holds then.
#define WAIT_WHILE(condition) \
	while (condition) \
	{ \
		if (!tries--) \
		{ \
			result = 0; \
			break; \
		} \
		KeStallExecutionProcessor(k_codec_poll_microseconds); \
	}

// Waits until the codec can take a command. False if it still cannot after 20 milliseconds.
// @retail 0x384c1f
long __stdcall codec_wait()
{
	long tries = k_codec_poll_limit;
	long result = 1;
	WAIT_WHILE(CODEC(k_codec_access) & k_codec_access_busy)
	return result;
}

// Takes the codec out of its reset and waits until it is ready. False if it is not after 20 milliseconds.
// @retail 0x384c4c
long __stdcall codec_reset()
{
	dword control = CODEC(k_codec_global_control);
	long result = 1;
	long tries = k_codec_poll_limit;
	if (!(control & k_global_control_run))
	{
		control |= k_global_control_run;
		CODEC(k_codec_global_control) = control;
	}
	if (control & k_global_control_link_off)
	{
		control &= ~(k_global_control_link_off | k_global_control_warm_reset);
		CODEC(k_codec_global_control) = control;
	}
	WAIT_WHILE(!(CODEC(k_codec_global_status) & k_global_status_ready))
	return result;
}

// Writes a register of the codec; `number` is that of the register, a k_codec_ number. False if the codec takes no command, after
// 20 milliseconds.
// @retail 0x384cb0
long __stdcall codec_write(dword number, word value)
{
	long result = codec_wait();
	if (result)
		CODEC_WORD(number * 2) = value;
	return result;
}

// Makes the object of one of the two channels; `out` gets it, if it is not null. Fails if there is no memory.
// @retail 0x384e11
HRESULT c_output::open_channel(dword index, c_output_channel **out)
{
	c_irql_lock lock;
	channels[index] = new c_output_channel(index, this);
	HRESULT result = HRESULT_FROM_POINTER(channels[index]);
	if (SUCCEEDED(result) && out)
		*out = channels[index];
	return result;
}

// Closes and frees the channel, then clears its slot.
// @retail 0x3852b5
void c_output::close_channel(dword index)
{
	c_irql_lock lock;
	if (channels[index])
	{
		c_output_channel *channel = channels[index];
		channel->close();
		sound_free(channel);
		channels[index] = 0;
	}
}

// Checks which channels have played a block, and handles that at once or leaves it to the deferred procedure. The result is 0 if
// the interrupt was not the codec's; else it has k_output_ours and a bit for each channel that has played one.
// @retail 0x38516b
dword c_output::handle_interrupt()
{
	dword result;
	dword status = CODEC(k_codec_global_status) & k_global_status_interrupts;
	if (status)
	{
		result = k_output_ours;
		for (dword i = 0; i < k_output_channel_count; i++)
		{
			if ((g_channel_interrupts[i] & status) && channels[i])
			{
				word state = CODEC_WORD(k_codec_channels + g_channel_registers[channels[i]->index] + k_channel_status);
				if (state & k_channel_status_block_done)
				{
					result |= 1 << i;
					if (flags & k_output_at_once)
						channels[i]->next_block();
					else
						interrupts[i].seen++;
				}
				CODEC_WORD(k_codec_channels + g_channel_registers[channels[i]->index] + k_channel_status) = state;
			}
		}
		if (!(flags & k_output_at_once) && (result & k_output_channel_mask))
			KeInsertQueueDpc(&dpc, 0, 0);
		CODEC(k_codec_global_status) = status & ~k_global_status_bit_0;
	}
	else
		result = 0;
	return result;
}

// Handles the blocks that the interrupt has only counted, and looks again until no more have come. Those of a channel that has
// been closed in the meantime are forgotten.
// @retail 0x38523f
void c_output::finish_interrupts()
{
	long more;
	do
	{
		KeSynchronizeExecution(&g_output_interrupt, output_take_interrupts, this);
		more = 0;
		for (dword i = 0; i < k_output_channel_count; i++)
		{
			if (interrupts[i].pending)
			{
				more = 1;
				if (channels[i])
				{
					do
						channels[i]->next_block();
					while (--interrupts[i].pending);
				}
				else
					interrupts[i].pending = 0;
			}
		}
	} while (more);
}

// Moves the numbers of played blocks from where the interrupt counts them to where the deferred procedure looks. Runs with the
// interrupt held off.
// @retail 0x384c9c
void c_output::take_interrupts()
{
	for (dword i = 0; i < k_output_channel_count; i++)
	{
		interrupts[i].pending += interrupts[i].seen;
		interrupts[i].seen = 0;
	}
}

// Transfers channel completion counts while the kernel holds off codec interrupts and always returns true.
// @retail 0x384e03
BOOLEAN __stdcall output_take_interrupts(void *output)
{
	((c_output *)output)->take_interrupts();
	return 1;
}

// Handles an interrupt for the kernel. True if it was the codec's; the kernel asks because devices may share an interrupt.
// @retail 0x385298
BOOLEAN __stdcall output_interrupt(PKINTERRUPT, void *output)
{
	return ((c_output *)output)->handle_interrupt() != 0;
}

// Processes blocks counted by the codec interrupt and discards completions for channels that have closed.
// @retail 0x3852a9
void __stdcall output_dpc(PKDPC, void *output, void *, void *)
{
	((c_output *)output)->finish_interrupts();
}

// Closes the output when the console shuts down or restarts.
// @retail 0x385363
void __stdcall output_shut_down(HAL_SHUTDOWN_REGISTRATION *registration)
{
	CONTAINING_RECORD(registration, c_output, shutdown)->close();
}

// Allocates the list of blocks and resets the channel. `in_callback`, if it is not null, is called with `value` after each block.
// Fails if there is no memory.
// @retail 0x385024
HRESULT c_output_channel::open(dword in_flags, void (__stdcall *in_callback)(dword), dword value)
{
	c_irql_lock lock;
	flags = in_flags;
	callback = in_callback;
	callback_value = value;
	blocks = (s_sample_block *)sound_contiguous_allocate(k_blocks_per_channel * sizeof(s_sample_block), PAGE_SIZE, PAGE_READWRITE, 1);
	HRESULT result = HRESULT_FROM_POINTER(blocks);
	if (SUCCEEDED(result))
	{
		blocks_physical = MmGetPhysicalAddress(blocks);
		if (in_flags & k_channel_queue)
		{
			buffer = sound_contiguous_allocate(k_queue_buffer_size, PAGE_SIZE, PAGE_READWRITE, 1);
			result = HRESULT_FROM_POINTER(buffer);
		}
		if (SUCCEEDED(result))
			reset();
	}
	return result;
}

// Stops the channel and frees its memory.
// @retail 0x3850c6
void c_output_channel::close()
{
	c_irql_lock lock;
	clear(1);
	FREE_CONTIGUOUS(blocks);
	FREE_CONTIGUOUS(buffer);
	blocks_physical = 0;
}

// Plays the blocks, the first one from `bytes` on; with k_start_where_it_is it does not look for a place. A channel that was stopped
// is reset first in any case.
// @retail 0x384fca
void c_output_channel::start(dword bytes)
{
	c_irql_lock lock;
	if (CHANNEL_BYTE(k_channel_status) & k_channel_status_stopped)
		reset();
	if (bytes != k_start_where_it_is)
		seek(bytes);
	CHANNEL_BYTE(k_channel_control) = k_channel_control_interrupts | k_channel_control_run;
}

// Stops playback by clearing the channel control register.
// @retail 0x384ce5
void c_output_channel::stop()
{
	c_irql_lock lock;
	CHANNEL_BYTE(k_channel_control) = 0;
}

// Resets the channel and writes its registers again. It does not play until `start`.
// @retail 0x384f0a
void c_output_channel::reset()
{
	c_irql_lock lock;
	CHANNEL_BYTE(k_channel_control) = k_channel_control_reset;
	while (CHANNEL_BYTE(k_channel_control) & k_channel_control_reset) {}
	CHANNEL_DWORD(k_channel_blocks) = blocks_physical;
	if (index == _output_digital)
		CODEC(k_codec_digital_format) = digital_format;
	set_blocks(first, count, 1, 1);
}

// Stops the channel and forgets its blocks; if asked, also how much it has played.
// @retail 0x384f7c
void c_output_channel::clear(long forget_position)
{
	c_irql_lock lock;
	stop();
	reset();
	set_blocks(0, 0, 1, 1);
	flags &= ~k_channel_filled_up;
	if (forget_position)
	{
		position = 0;
		unused_2c = 0;
	}
}

// Adds a block of samples after the others; `address` is physical, `size` in bytes. A block that is only there to fill up
// (k_channel_filled_up) is replaced. It does not check whether there is room: a channel has 32 blocks.
// @retail 0x384e79
void c_output_channel::add_block(dword address, dword size)
{
	c_irql_lock lock;
	if (flags & k_channel_filled_up)
	{
		flags &= ~k_channel_filled_up;
		count--;
	}
	byte i = (first + count) & (k_blocks_per_channel - 1);
	blocks[i].address = address;
	blocks[i].count = size / sizeof(short);
	blocks[i].reserved = 0;
	blocks[i].underrun_policy = 1;
	blocks[i].interrupts = 1;
	set_blocks(first, count + 1, 0, 1);
}

// Notes which blocks are waiting, `count` from `first` on, and writes the first and the last one into the registers if asked to.
// @retail 0x384d14
void c_output_channel::set_blocks(byte in_first, byte in_count, long set_first, long set_last)
{
	c_irql_lock lock;
	byte last;
	if (in_count)
	{
		last = in_first + in_count - 1;
		if (flags & k_channel_queue)
		{
			in_first &= k_blocks_per_channel - 1;
			last &= k_blocks_per_channel - 1;
		}
		else
		{
			in_first %= in_count;
			last %= in_count;
		}
	}
	else
	{
		in_first = 0;
		last = 0;
	}
	if (set_first)
		CHANNEL_BYTE(k_channel_current) = in_first;
	if (set_last)
		CHANNEL_BYTE(k_channel_last) = last;
	first = in_first;
	count = in_count;
}

// Skips the first `bytes` of the current block, rounded down to whole samples of two bytes.
// @retail 0x384dd5
void c_output_channel::seek(dword bytes)
{
	CHANNEL_WORD(k_channel_samples_left) = (word)blocks[first].count - (word)(bytes / sizeof(short));
	unused_2c = 0;
}

// Sets the status bits that a digital receiver gets with the samples. Only the digital channel has them.
// @retail 0x384da4
void c_output_channel::set_digital_format(dword value)
{
	c_irql_lock lock;
	if (index == _output_digital)
	{
		digital_format = value;
		CODEC(k_codec_digital_format) = value;
	}
}

// Goes on to the next block when one has been played, and calls the callback if there is one. In a ring all blocks stay. In a
// queue the played one goes; with k_queue_stop_count or fewer, the played one among them, the channel stops and forgets all of them.
// @retail 0x385114
void c_output_channel::next_block()
{
	if (count)
	{
		position += blocks[first].count;
		if (flags & k_channel_queue)
		{
			if (count > k_queue_stop_count)
				set_blocks(first + 1, count - 1, 0, 0);
			else
				clear(0);
		}
		else
			set_blocks(first + 1, count, 0, 0);
		if (callback)
			callback(callback_value);
	}
}
