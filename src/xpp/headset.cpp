// The headset: attaching, opening and closing, streams of voice.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

extern word g_earphones_left;            // how many may still be opened
extern word g_microphones_left;
extern s_voice_stream *g_free_voice_streams;
extern byte g_headset_rates[4];          // the rate of each headset
extern byte g_headset_open_counts[4];    // how many directions of it are open
extern byte g_microphone_type[], g_earphone_type[], g_wide_microphone_type[];   // public types
extern s_need g_communicator_need;
extern long g_communicators_started;
struct s_voice_rate { word hertz; signed char frame_size; signed char period; };
extern const s_voice_rate g_voice_rates[8];

typedef void (__stdcall *packet_function)(void *context, void *packet_context, dword status);
void __stdcall sound_packet_begin(const s_media_packet *packet);
void __stdcall sound_packet_finish(const s_media_packet *packet, dword done, void *callback, void *context, dword status);

inline long increment(long *number)
{
	__asm
	{
		mov eax, 1
		mov ecx, number
		xadd [ecx], eax
		inc eax
	}
}

struct s_short_request            // 0x1c bytes: for the isochronous endpoints
{
	byte size;                    // 0x0
	byte function;                // 0x1
	word unknown_02;
	long status;                  // 0x4
	request_callback done;        // 0x8
	void *context;                // 0xc
	void *endpoint;               // 0x10
	union
	{
		struct { byte address; byte number; word packet_size; word repeat; } open;    // 0x14
		struct { dword frame; dword at_once; } start;
		struct { byte delay; s_isochronous_buffer *buffer; } attach;
	};
};

#define SET_SHORT(r, function_) \
	((r)->size = 0x1c, (r)->function = (function_), (r)->done = 0, (r)->context = 0)

__forceinline s_voice_transfer *idle_transfer(c_communicator *communicator)
{
	if (communicator->stream->idle & 1)
	{
		communicator->stream->idle &= ~1;
		return &communicator->stream->transfers[0];
	}
	if (communicator->stream->idle & 2)
	{
		communicator->stream->idle &= ~2;
		return &communicator->stream->transfers[1];
	}
	return 0;
}

void __stdcall headset_voice_transfer_done(void *result, void *context);

// volatile only for the compiler (docs/STEERED.md)
struct s_isochronous_result { dword condition; dword count; volatile word status[8]; };

struct s_wave_format { word format; word channels; dword samples_per_second; };

inline long decrement(long *number)
{
	__asm
	{
		mov eax, 0xffffffff
		mov ecx, number
		xadd [ecx], eax
		dec eax
	}
}

// @symbol _$E1 0x41130f
// @symbol _$E3 0x41133f
c_communicator g_microphones[4];
c_communicator g_earphones[4];

// Makes the list of free voice streams, one for each communicator that may be open.
// @retail 0x4096f6
void __stdcall headset_allocate_voice_streams(dword inputs, dword outputs)
{
	s_voice_stream *communicator;
	dword count = inputs + outputs;
	if (count)
		communicator = (s_voice_stream *)ExAllocatePoolWithTag(count * sizeof(s_voice_stream), 'kwah');
	g_free_voice_streams = 0;
	for (dword i = 0; i < count; i++)
	{
		communicator[i].next = g_free_voice_streams;
		g_free_voice_streams = &communicator[i];
	}
	g_microphones_left = (word)inputs;
	memset(&g_headset_open_counts, 0, sizeof(g_headset_open_counts));
	g_earphones_left = (word)outputs;
}

// Driver start of the headsets: at most four microphones and four earphones.
// @retail 0x40975d
void __stdcall headset_start(c_needs *needs)
{
	if (g_communicators_started)
		return;
	g_communicators_started = 1;
	dword inputs, outputs;
	if (needs->no_preallocation())
		inputs = outputs = 4;
	else
	{
		dword both = needs->preallocated_count(g_wide_microphone_type);
		inputs = needs->preallocated_count(g_microphone_type);
		outputs = needs->preallocated_count(g_earphone_type);
		inputs += both;
		if (inputs > 4)
			inputs = 4;
		if (outputs > 4)
			outputs = 4;
	}
	g_communicator_need.count = (byte)inputs;
	needs->add_need(&g_communicator_need);
	g_communicator_need.count = (byte)outputs;
	needs->add_need(&g_communicator_need);
	headset_allocate_voice_streams(inputs, outputs);
}

// Driver attach: an interface of a headset, either the microphone or the earphone.
// @retail 0x4104a8
void __stdcall headset_attach(c_node *node)
{
	dword port = node->get_slot();
	if (port < 16)
	{
		dword wide;
		s_interface_descriptor *descriptor = (s_interface_descriptor *)node->get_interface_descriptor();
		if (descriptor->subclass == 0)
			wide = 0;
		else if (descriptor->subclass == 1)
			wide = 1;
		else
		{
			node->attach_done(USB_NOT_SUPPORTED);
			return;
		}
		c_communicator *communicator;
		s_endpoint_descriptor *endpoint = (s_endpoint_descriptor *)node->find_endpoint(1, 1, 0);
		if (endpoint != 0)
		{
			communicator = &g_microphones[port];
			communicator->wide = (byte)wide;
			communicator->input = 1;
		}
		else
		{
			endpoint = (s_endpoint_descriptor *)node->find_endpoint(1, 0, 0);
			if (endpoint == 0 || wide)
			{
				node->attach_done(USB_NOT_SUPPORTED);
				return;
			}
			communicator = &g_earphones[port];
			communicator->input = 0;
		}
		communicator->connected = 1;
		node->set_extension(communicator);
		communicator->node = node;
		communicator->number = endpoint->address;
		communicator->packet_size = endpoint->packet_size;
		node->set_type_index(communicator->input ? wide ? 2 : 0 : 1);
		node->attach_done(0);
	}
	else
		node->attach_done(USB_NOT_SUPPORTED);
}

// @retail 0x41058f
dword __stdcall c_communicator::add_reference()
{
	return increment(&references);
}

// Whether the stream goes in or out, and the smallest packet: 10 ms.
// @retail 0x4105ab
long __stdcall c_communicator::get_info(dword *info)
{
	if (input)
	{
		info[0] = 9;
		info[2] = stream->frame_size * 10;
		info[1] = 0;
	}
	else
	{
		info[0] = 5;
		info[1] = stream->frame_size * 10;
		info[2] = 0;
	}
	info[3] = 0;
	return 0;
}

// @retail 0x4105f6
long __stdcall c_communicator::not_supported()
{
	return 0x80004001;
}

// @retail 0x4105fe
long __stdcall c_communicator::do_nothing()
{
	return 0;
}

// Which direction can take a packet: 2 in, 1 out, 0 none.
// @retail 0x410603
long __stdcall c_communicator::get_status(dword *status)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (open && stream->free.first != 0)
		*status = input ? 2 : 1;
	else
		*status = 0;
	KfLowerIrql(irql);
	return 0;
}

// Tells the headset its sample rate.
// @retail 0x410646
long c_communicator::set_rate(byte rate, KIRQL irql)
{
	if (!connected)
		return 0x8007048f;
	s_request request;
	SET_OPEN_CONTROL(&request);
	long status = node->send_request(&request);
	if (status >= 0)
	{
		busy = 1;
		KfLowerIrql(irql);
		SET_CONTROL(&request, 0, 0, 0, 0, 0, 0, 0x41, 3, 0x100 | rate, 0, 0);
		status = node->send_request(&request);
		SET_CLOSE_CONTROL(&request, 0, 0);
		node->send_request(&request);
		KeRaiseIrqlToDpcLevel();
		flags &= ~6;
		if (removed)
		{
			node->set_extension(0);
			node->detach_done();
			removed = 0;
			node = 0;
			return 0x8007048f;
		}
		if (rate == 2)
			status = 0;
	}
	return HRESULT_FROM_WIN32(usb_win32_error(status));
}

// Changes setting 1 of the headset; what the setting means does not show here. Opening a headset sets it to 0.
// @retail 0x410755
long c_communicator::set_option(byte rate, KIRQL irql)
{
	if (!connected)
		return 0x8007048f;
	s_request request;
	SET_OPEN_CONTROL(&request);
	long status = node->send_request(&request);
	if (status >= 0)
	{
		busy = 1;
		KfLowerIrql(irql);
		SET_CONTROL(&request, 0, 0, 0, 0, 0, 0, 0x41, 3, rate, 1, 0);
		status = node->send_request(&request);
		SET_CLOSE_CONTROL(&request, 0, 0);
		node->send_request(&request);
		KeRaiseIrqlToDpcLevel();
		flags &= ~6;
		if (removed)
		{
			node->set_extension(0);
			node->detach_done();
			removed = 0;
			node = 0;
			return 0x8007048f;
		}
	}
	return HRESULT_FROM_WIN32(usb_win32_error(status));
}

// @retail 0x41085a
void s_packet_list::append(s_packet_entry *entry)
{
	entry->next = 0;
	if (last != 0)
		last->next = entry;
	else
		first = entry;
	last = entry;
}

// @retail 0x410876
s_packet_entry *s_packet_list::take_first()
{
	s_packet_entry *entry = first;
	if (entry != 0)
	{
		first = entry->next;
		if (first == 0)
			last = 0;
		return entry;
	}
	return 0;
}

// Takes a voice stream, opens the isochronous endpoint and starts it.
// @retail 0x41088c
long c_communicator::open_stream(dword count, dword rate)
{
	dword size = count * sizeof(s_packet_entry);
	s_packet_entry *entries = (s_packet_entry *)ExAllocatePoolWithTag(size, 'kwah');
	if (entries == 0)
		return 0x8007000e;
	memset(entries, 0, size);
	s_voice_stream *opened = g_free_voice_streams;
	g_free_voice_streams = opened->next;
	memset(opened, 0, sizeof(*opened));
	opened->entries = entries;
	for (dword i = 0; i < count; i++)
		opened->free.append(&entries[i]);
	opened->frame_size = g_voice_rates[rate].frame_size;
	opened->period = g_voice_rates[rate].period;
	opened->idle = 3;
	opened->transfers[0].owner = opened->transfers[1].owner = this;
	opened->transfers[0].bit = 1;
	opened->transfers[1].bit = 2;
	s_short_request request;
	SET_SHORT(&request, 9);
	request.open.number = number;
	request.open.packet_size = packet_size;
	request.open.repeat = 0;
	long status = node->send_request((s_request *)&request);
	if (status < 0)
	{
		ExFreePool(entries);
		opened->next = g_free_voice_streams;
		g_free_voice_streams = opened;
		return HRESULT_FROM_WIN32(usb_win32_error(status));
	}
	opened->endpoint = request.endpoint;
	s_short_request start;
	SET_SHORT(&start, 12);
	start.endpoint = opened->endpoint;
	start.start.frame = 0;
	start.start.at_once = 1;
	node->send_request((s_request *)&start);
	stream = opened;
	return 0;
}

// Hands the waiting packets to the controller, up to 8 ms in each transfer. A frame that crosses two packets goes through the
// block.
// @retail 0x4109de
void c_communicator::fill_transfers()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_isochronous_buffer buffer;
	s_voice_transfer *transfer = 0;
	if (stream->idle & 1)
	{
		stream->idle &= ~1;
		transfer = &stream->transfers[0];
	}
	else if (stream->idle & 2)
	{
		stream->idle &= ~2;
		transfer = &stream->transfers[1];
	}
	buffer.done = headset_voice_transfer_done;
	while (transfer != 0)
	{
		s_packet_entry *packet = stream->waiting.first;
		if (packet == 0)
		{
			stream->idle |= transfer->bit;
			break;
		}
		transfer->packet = packet;
		transfer->data = packet->data;
		transfer->length = 0;
		long i = 0;
		transfer->phase = stream->phase;
		transfer->split = 0;
		transfer->last = 0;
		do
		{
			buffer.lengths[i] = stream->frame_size;
			if (stream->period)
			{
				stream->phase++;
				if (stream->phase == stream->period)
				{
					buffer.lengths[i] += 2;
					stream->phase = 0;
				}
			}
			transfer->length += buffer.lengths[i];
			if (transfer->length > packet->size)
			{
				stream->rest = transfer->length - packet->size;
				transfer->length = packet->size;
				transfer->split = 1;
				if (!input)
					memcpy(stream->block, packet->data, transfer->length);
			}
			i++;
			if (transfer->length == packet->size)
			{
				transfer->last = 1;
				break;
			}
		}
		while (i < 8);
		packet->size -= transfer->length;
		buffer.context = transfer;
		buffer.count = i;
		buffer.data = packet->data;
		packet->data += transfer->length;
		if (transfer->last)
			stream->waiting.take_first();
		if (transfer->split)
		{
			s_voice_stream *voice = stream;
			buffer.data = voice->block;
			s_packet_entry *next = voice->waiting.first;
			if (next != 0)
			{
				voice->next_packet = next;
				voice->next_data = next->data;
				if (!input)
					memcpy(voice->block + transfer->length, voice->next_data, voice->rest);
				next->data = voice->next_data + voice->rest;
				next->size -= voice->rest;
			}
			else
			{
				voice->next_packet = 0;
				voice->next_data = 0;
				if (!input)
					memset(voice->block + transfer->length, 0, voice->rest);
			}
		}
		s_short_request request;
		SET_SHORT(&request, 11);
		request.endpoint = stream->endpoint;
		request.attach.delay = 0;
		request.attach.buffer = &buffer;
		node->send_request((s_request *)&request);
		transfer = idle_transfer(this);
	}
	KfLowerIrql(irql);
}

// A transfer is through. A frame of the microphone that came short is filled up with its last sample, a lost one with silence.
// @retail 0x410c10
void __stdcall headset_voice_transfer_done(void *result_, void *context)
{
	s_isochronous_result *result = (s_isochronous_result *)result_;
	s_voice_transfer *transfer = (s_voice_transfer *)context;
	s_packet_entry *packet = transfer->packet;
	c_communicator *communicator = transfer->owner;
	s_voice_stream *stream = communicator->stream;
	signed char period = stream->period;
	if (period)
		period--;
	if (communicator->input)
	{
		byte *data = transfer->split ? stream->block : transfer->data;
		for (dword i = 0; i < result->count; i++)
		{
			long size = stream->frame_size;
			if (period && transfer->phase + i == period)
				size += 2;
			word status = result->status[i];
			if ((status & 0xf000) == 0x9000)
			{
				if (status & 0xfff)
				{
					dword got = result->status[i]; got &= 0xfff;
					size -= got;
					size = (dword)size >> 1;
					data += got - 2;
					word sample = *(word *)data;
					data += 2;
					for (dword j = 0; j != size; j++)
					{
						*(word *)data = (word)sample;
						data += 2;
					}
				}
				else
				{
					memset(data, 0, size);
					data += size;
				}
			}
			else
				data += size;
			if (period && (result->status[i] & 0xf000) == 0x8000)
				stream->phase += (signed char)(period - transfer->phase - i);
		}
		if (transfer->split)
		{
			memcpy(transfer->data, stream->block, transfer->length);
			if (stream->next_packet != 0)
				memcpy(stream->next_data, stream->block + transfer->length, stream->rest);
		}
	}
	if (packet->done != 0)
		*packet->done += transfer->length;
	if (transfer->split && stream->next_packet != 0 && stream->next_packet->done != 0)
		*stream->next_packet->done += stream->rest;
	dword last = transfer->last;
	stream->idle |= transfer->bit;
	if (last != 0)
	{
		dword done = 0;
		s_media_packet copy = *packet;
		if (copy.done != 0)
			done = *copy.done;
		stream->free.append(packet);
		sound_packet_finish(&copy, done, communicator->callback, communicator->context, 0);
	}
	if (communicator->flags & 0x20)
		communicator->fill_transfers();
}

// Gives all waiting packets back to the caller as aborted.
// @retail 0x410df6
void c_communicator::return_packets()
{
	s_packet_entry *packet;
	if (!((!(stream->idle & 1) && stream->transfers[0].last && (packet = stream->transfers[0].packet) != 0)
		|| (!(stream->idle & 2) && stream->transfers[1].last && (packet = stream->transfers[1].packet) != 0)))
		packet = stream->waiting.take_first();
	while (packet != 0)
	{
		s_media_packet copy = *packet;
		stream->free.append(packet);
		sound_packet_finish(&copy, 0, callback, context, 0x80004004);
		packet = stream->waiting.take_first();
	}
}

// Queues a packet of voice.
// @retail 0x410e77
long __stdcall c_communicator::queue_packet(const s_media_packet *in, const s_media_packet *out)
{
	long result = 0;
	const s_media_packet *packet = input ? out : in;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (open)
	{
		s_packet_entry *entry = stream->free.take_first();
		if (entry != 0)
		{
			sound_packet_begin(packet);
			*(s_media_packet *)entry = *packet;
			stream->waiting.append(entry);
			fill_transfers();
			goto done;
		}
		result = 0x800700aa;
	}
	else
		result = 0x8007048f;
	sound_packet_finish(packet, 0, callback, context, 0x80004005);
done:
	KfLowerIrql(irql);
	return result;
}

// Opens a headset direction with one of the eight sample rates. Both directions of a headset must have the same one.
// @retail 0x410f0c
long __stdcall headset_create(void *type, dword port, dword count, const s_wave_format *format, c_communicator **out)
{
	c_communicator *communicator = 0;
	long result;
	byte rate = 2;
	byte allowed = 0x1f;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (type == g_microphone_type || type == g_wide_microphone_type)
	{
		if (g_microphones_left == 0)
		{
			KfLowerIrql(irql);
			return 0x8007000e;
		}
		communicator = &g_microphones[port];
		if (type == g_wide_microphone_type)
		{
			if (!communicator->wide)
			{
				KfLowerIrql(irql);
				return 0x8007048f;
			}
			allowed = 0xb5;
		}
		else if (communicator->wide)
		{
			KfLowerIrql(irql);
			return 0x8007048f;
		}
	}
	else if (type == g_earphone_type)
	{
		if (g_earphones_left == 0)
		{
			KfLowerIrql(irql);
			return 0x8007000e;
		}
		communicator = &g_earphones[port];
	}
	if (format != 0)
	{
		for (rate = 0; rate < 8; rate++)
		{
			if (format->samples_per_second == g_voice_rates[rate].hertz)
			{
				if (!(allowed & 1 << rate))
					rate = 8;
				break;
			}
		}
	}
	if (communicator->used)
	{
		communicator = 0;
		result = 0x80070020;
	}
	else
	{
		if (communicator->connected)
		{
			if (communicator->wide)
				result = communicator->set_rate(rate, irql);
			else if (g_headset_open_counts[port])
			{
				g_headset_open_counts[port]++;
				if (g_headset_rates[port] != rate)
				{
					KfLowerIrql(irql);
					return 0x80070057;
				}
				result = 0;
			}
			else
			{
				g_headset_open_counts[port] = 1;
				g_headset_rates[port] = rate;
				result = communicator->set_rate(rate, irql);
				if (result >= 0)
					result = communicator->set_option(0, irql);
			}
			if (result >= 0)
				result = communicator->open_stream(count, rate);
			if (result >= 0)
			{
				communicator->flags |= 0x22;
				communicator->references = 1;
			}
			else
			{
				communicator = 0;
				g_headset_open_counts[port]--;
			}
		}
		else
		{
			communicator = 0;
			result = 0x8007048f;
		}
		if (communicator != 0)
		{
			if (communicator->input)
				g_microphones_left--;
			else
				g_earphones_left--;
		}
	}
	KfLowerIrql(irql);
	*out = communicator;
	return result;
}

// The isochronous endpoint is closed.
// @retail 0x4110c7
void __stdcall headset_communicator_closed(s_request *, void *context)
{
	c_communicator *communicator = (c_communicator *)context;
	communicator->stream->endpoint = 0;
	long port;
	if (communicator->input)
		port = communicator - g_microphones;
	else
		port = communicator - g_earphones;
	g_headset_open_counts[port]--;
	communicator->return_packets();
	if (communicator->removed)
	{
		communicator->node->set_extension(0);
		communicator->node->detach_done();
		communicator->removed = 0;
		communicator->node = 0;
	}
	if (communicator->busy)
	{
		communicator->flags &= ~6;
		KeSetEvent(&communicator->stream->closed, 0, 0);
	}
	communicator->closing = 0;
}

// Public entry: opens a headset direction and sets its callback.
// @retail 0x411143
long __stdcall headset_open(void *type, dword port, dword count, const s_wave_format *format, void *callback, void *context, c_communicator **out)
{
	long result = headset_create(type, port, count, format, out);
	if (result >= 0)
	{
		c_communicator *communicator = *out;
		communicator->context = context;
		communicator->callback = callback;
	}
	return result;
}

// @retail 0x411173
void c_communicator::begin_close()
{
	open = 0;
	if (!closing)
	{
		closing = 1;
		stream->close_request.size = 0x1c;
		stream->close_request.function = USB_CLOSE_ISOCHRONOUS;
		stream->close_request.done = headset_communicator_closed;
		stream->close_request.context = this;
		stream->close_request.endpoint = stream->endpoint;
		node->send_request((s_request *)&stream->close_request);
	}
}

// Closes the stream, waits for that and frees it.
// @retail 0x4111ce
void c_communicator::close()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (stream->endpoint != 0)
	{
		busy = 1;
		INIT_EVENT(&stream->closed, 1, 0);
		if (!removed)
			begin_close();
		KfLowerIrql(irql);
		KeWaitForSingleObject(&stream->closed, (KWAIT_REASON)0, 0, 0, 0);
	}
	else
	{
		used = 0;
		KfLowerIrql(irql);
	}
	if (input)
		g_microphones_left++;
	else
		g_earphones_left++;
	ExFreePool(stream->entries);
	stream->next = g_free_voice_streams;
	g_free_voice_streams = stream;
	stream = 0;
}

// Driver detach: the headset was taken out.
// @retail 0x411295
void __stdcall headset_detach(c_node *node)
{
	c_communicator *communicator = (c_communicator *)node->get_extension();
	communicator->connected = 0;
	communicator->removed = 1;
	if (communicator->open)
		communicator->begin_close();
	else if (!communicator->busy)
	{
		communicator->node = 0;
		node->set_extension(0);
		node->detach_done();
		communicator->removed = 0;
	}
}

// @retail 0x4112dc
dword __stdcall c_communicator::release()
{
	long left = decrement(&references);
	if (left < 0)
		return 0;
	if (left == 0)
		close();
	return left;
}
