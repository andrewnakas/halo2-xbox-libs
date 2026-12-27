// The headset: attaching, opening and closing, streams of voice.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

extern word earphones_left_408884;            // how many may still be opened
extern word microphones_left_408888;
extern s_voice_stream *free_voice_streams_40888c;
extern byte headset_rates_4842a8[4];          // the rate of each headset
extern byte headset_open_counts_4842ac[4];    // how many directions of it are open
extern byte microphone_type_4088b0[], earphone_type_4088bc[], wide_microphone_type_4088c8[];   // public types
extern s_need communicator_need_408910;
extern long communicators_started_40891c;
struct s_voice_rate { word hertz; signed char frame_size; signed char period; };
extern const s_voice_rate voice_rates_408890[8];

typedef void (__stdcall *packet_function)(void *context, void *packet_context, dword status);
void __stdcall function_37f38a(const s_media_packet *packet);
void __stdcall function_37f3a8(const s_media_packet *packet, dword done, void *callback, void *context, dword status);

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

void __stdcall voice_transfer_done_410c10(void *result, void *context);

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
c_communicator microphones_4842b0[4];
c_communicator earphones_484320[4];

// Makes the list of free voice streams, one for each communicator that may be open.
void __stdcall allocate_voice_streams_4096f6(dword inputs, dword outputs)
{
	s_voice_stream *communicator;
	dword count = inputs + outputs;
	if (count)
		communicator = (s_voice_stream *)ExAllocatePoolWithTag(count * sizeof(s_voice_stream), 'kwah');
	free_voice_streams_40888c = 0;
	for (dword i = 0; i < count; i++)
	{
		communicator[i].next = free_voice_streams_40888c;
		free_voice_streams_40888c = &communicator[i];
	}
	microphones_left_408888 = (word)inputs;
	memset(&headset_open_counts_4842ac, 0, sizeof(headset_open_counts_4842ac));
	earphones_left_408884 = (word)outputs;
}

// Driver start of the headsets: at most four microphones and four earphones.
void __stdcall start_communicators_40975d(c_needs *needs)
{
	if (communicators_started_40891c)
		return;
	communicators_started_40891c = 1;
	dword inputs, outputs;
	if (needs->no_preallocation_408d84())
		inputs = outputs = 4;
	else
	{
		dword both = needs->preallocated_count_408d4d(wide_microphone_type_4088c8);
		inputs = needs->preallocated_count_408d4d(microphone_type_4088b0);
		outputs = needs->preallocated_count_408d4d(earphone_type_4088bc);
		inputs += both;
		if (inputs > 4)
			inputs = 4;
		if (outputs > 4)
			outputs = 4;
	}
	communicator_need_408910.count = (byte)inputs;
	needs->add_need_408d90(&communicator_need_408910);
	communicator_need_408910.count = (byte)outputs;
	needs->add_need_408d90(&communicator_need_408910);
	allocate_voice_streams_4096f6(inputs, outputs);
}

// Driver attach: an interface of a headset, either the microphone or the earphone.
void __stdcall attach_communicator_4104a8(c_node *node)
{
	dword port = node->get_slot_40b29f();
	if (port < 16)
	{
		dword wide;
		s_interface_descriptor *descriptor = (s_interface_descriptor *)node->get_interface_descriptor_40b223();
		if (descriptor->subclass == 0)
			wide = 0;
		else if (descriptor->subclass == 1)
			wide = 1;
		else
		{
			node->attach_done_40c8b2(USB_NOT_SUPPORTED);
			return;
		}
		c_communicator *communicator;
		s_endpoint_descriptor *endpoint = (s_endpoint_descriptor *)node->find_endpoint_40b229(1, 1, 0);
		if (endpoint != 0)
		{
			communicator = &microphones_4842b0[port];
			communicator->wide = (byte)wide;
			communicator->input = 1;
		}
		else
		{
			endpoint = (s_endpoint_descriptor *)node->find_endpoint_40b229(1, 0, 0);
			if (endpoint == 0 || wide)
			{
				node->attach_done_40c8b2(USB_NOT_SUPPORTED);
				return;
			}
			communicator = &earphones_484320[port];
			communicator->input = 0;
		}
		communicator->connected = 1;
		node->set_extension_40b12e(communicator);
		communicator->node = node;
		communicator->number = endpoint->address;
		communicator->packet_size = endpoint->packet_size;
		node->set_type_index_40b13f(communicator->input ? wide ? 2 : 0 : 1);
		node->attach_done_40c8b2(0);
	}
	else
		node->attach_done_40c8b2(USB_NOT_SUPPORTED);
}

dword __stdcall c_communicator::add_reference_41058f()
{
	return increment(&references);
}

// Whether the stream goes in or out, and the smallest packet: 10 ms.
long __stdcall c_communicator::get_info_4105ab(dword *info)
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

long __stdcall c_communicator::not_supported_4105f6()
{
	return 0x80004001;
}

long __stdcall c_communicator::do_nothing_4105fe()
{
	return 0;
}

// Which direction can take a packet: 2 in, 1 out, 0 none.
long __stdcall c_communicator::get_status_410603(dword *status)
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
long c_communicator::set_rate_410646(byte rate, KIRQL irql)
{
	if (!connected)
		return 0x8007048f;
	s_request request;
	SET_OPEN_CONTROL(&request);
	long status = node->send_request_40b4df(&request);
	if (status >= 0)
	{
		busy = 1;
		KfLowerIrql(irql);
		SET_CONTROL(&request, 0, 0, 0, 0, 0, 0, 0x41, 3, 0x100 | rate, 0, 0);
		status = node->send_request_40b4df(&request);
		SET_CLOSE_CONTROL(&request, 0, 0);
		node->send_request_40b4df(&request);
		KeRaiseIrqlToDpcLevel();
		flags &= ~6;
		if (removed)
		{
			node->set_extension_40b12e(0);
			node->detach_done_40c4e6();
			removed = 0;
			node = 0;
			return 0x8007048f;
		}
		if (rate == 2)
			status = 0;
	}
	return HRESULT_FROM_WIN32(win32_error_40b149(status));
}

// Changes setting 1 of the headset; what the setting means does not show here. Opening a headset sets it to 0.
long c_communicator::set_option_410755(byte rate, KIRQL irql)
{
	if (!connected)
		return 0x8007048f;
	s_request request;
	SET_OPEN_CONTROL(&request);
	long status = node->send_request_40b4df(&request);
	if (status >= 0)
	{
		busy = 1;
		KfLowerIrql(irql);
		SET_CONTROL(&request, 0, 0, 0, 0, 0, 0, 0x41, 3, rate, 1, 0);
		status = node->send_request_40b4df(&request);
		SET_CLOSE_CONTROL(&request, 0, 0);
		node->send_request_40b4df(&request);
		KeRaiseIrqlToDpcLevel();
		flags &= ~6;
		if (removed)
		{
			node->set_extension_40b12e(0);
			node->detach_done_40c4e6();
			removed = 0;
			node = 0;
			return 0x8007048f;
		}
	}
	return HRESULT_FROM_WIN32(win32_error_40b149(status));
}

void s_packet_list::append_41085a(s_packet_entry *entry)
{
	entry->next = 0;
	if (last != 0)
		last->next = entry;
	else
		first = entry;
	last = entry;
}

s_packet_entry *s_packet_list::take_first_410876()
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
long c_communicator::open_stream_41088c(dword count, dword rate)
{
	dword size = count * sizeof(s_packet_entry);
	s_packet_entry *entries = (s_packet_entry *)ExAllocatePoolWithTag(size, 'kwah');
	if (entries == 0)
		return 0x8007000e;
	memset(entries, 0, size);
	s_voice_stream *opened = free_voice_streams_40888c;
	free_voice_streams_40888c = opened->next;
	memset(opened, 0, sizeof(*opened));
	opened->entries = entries;
	for (dword i = 0; i < count; i++)
		opened->free.append_41085a(&entries[i]);
	opened->frame_size = voice_rates_408890[rate].frame_size;
	opened->period = voice_rates_408890[rate].period;
	opened->idle = 3;
	opened->transfers[0].owner = opened->transfers[1].owner = this;
	opened->transfers[0].bit = 1;
	opened->transfers[1].bit = 2;
	s_short_request request;
	SET_SHORT(&request, 9);
	request.open.number = number;
	request.open.packet_size = packet_size;
	request.open.repeat = 0;
	long status = node->send_request_40b4df((s_request *)&request);
	if (status < 0)
	{
		ExFreePool(entries);
		opened->next = free_voice_streams_40888c;
		free_voice_streams_40888c = opened;
		return HRESULT_FROM_WIN32(win32_error_40b149(status));
	}
	opened->endpoint = request.endpoint;
	s_short_request start;
	SET_SHORT(&start, 12);
	start.endpoint = opened->endpoint;
	start.start.frame = 0;
	start.start.at_once = 1;
	node->send_request_40b4df((s_request *)&start);
	stream = opened;
	return 0;
}

// Hands the waiting packets to the controller, up to 8 ms in each transfer. A frame that crosses two packets goes through the
// block.
void c_communicator::fill_transfers_4109de()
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
	buffer.done = voice_transfer_done_410c10;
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
			stream->waiting.take_first_410876();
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
		node->send_request_40b4df((s_request *)&request);
		transfer = idle_transfer(this);
	}
	KfLowerIrql(irql);
}

// A transfer is through. A frame of the microphone that came short is filled up with its last sample, a lost one with silence.
void __stdcall voice_transfer_done_410c10(void *result_, void *context)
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
		stream->free.append_41085a(packet);
		function_37f3a8(&copy, done, communicator->callback, communicator->context, 0);
	}
	if (communicator->flags & 0x20)
		communicator->fill_transfers_4109de();
}

// Gives all waiting packets back to the caller as aborted.
void c_communicator::return_packets_410df6()
{
	s_packet_entry *packet;
	if (!((!(stream->idle & 1) && stream->transfers[0].last && (packet = stream->transfers[0].packet) != 0)
		|| (!(stream->idle & 2) && stream->transfers[1].last && (packet = stream->transfers[1].packet) != 0)))
		packet = stream->waiting.take_first_410876();
	while (packet != 0)
	{
		s_media_packet copy = *packet;
		stream->free.append_41085a(packet);
		function_37f3a8(&copy, 0, callback, context, 0x80004004);
		packet = stream->waiting.take_first_410876();
	}
}

// Queues a packet of voice.
long __stdcall c_communicator::queue_packet_410e77(const s_media_packet *in, const s_media_packet *out)
{
	long result = 0;
	const s_media_packet *packet = input ? out : in;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (open)
	{
		s_packet_entry *entry = stream->free.take_first_410876();
		if (entry != 0)
		{
			function_37f38a(packet);
			*(s_media_packet *)entry = *packet;
			stream->waiting.append_41085a(entry);
			fill_transfers_4109de();
			goto done;
		}
		result = 0x800700aa;
	}
	else
		result = 0x8007048f;
	function_37f3a8(packet, 0, callback, context, 0x80004005);
done:
	KfLowerIrql(irql);
	return result;
}

// Opens a headset direction with one of the eight sample rates. Both directions of a headset must have the same one.
long __stdcall create_communicator_410f0c(void *type, dword port, dword count, const s_wave_format *format, c_communicator **out)
{
	c_communicator *communicator = 0;
	long result;
	byte rate = 2;
	byte allowed = 0x1f;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (type == microphone_type_4088b0 || type == wide_microphone_type_4088c8)
	{
		if (microphones_left_408888 == 0)
		{
			KfLowerIrql(irql);
			return 0x8007000e;
		}
		communicator = &microphones_4842b0[port];
		if (type == wide_microphone_type_4088c8)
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
	else if (type == earphone_type_4088bc)
	{
		if (earphones_left_408884 == 0)
		{
			KfLowerIrql(irql);
			return 0x8007000e;
		}
		communicator = &earphones_484320[port];
	}
	if (format != 0)
	{
		for (rate = 0; rate < 8; rate++)
		{
			if (format->samples_per_second == voice_rates_408890[rate].hertz)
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
				result = communicator->set_rate_410646(rate, irql);
			else if (headset_open_counts_4842ac[port])
			{
				headset_open_counts_4842ac[port]++;
				if (headset_rates_4842a8[port] != rate)
				{
					KfLowerIrql(irql);
					return 0x80070057;
				}
				result = 0;
			}
			else
			{
				headset_open_counts_4842ac[port] = 1;
				headset_rates_4842a8[port] = rate;
				result = communicator->set_rate_410646(rate, irql);
				if (result >= 0)
					result = communicator->set_option_410755(0, irql);
			}
			if (result >= 0)
				result = communicator->open_stream_41088c(count, rate);
			if (result >= 0)
			{
				communicator->flags |= 0x22;
				communicator->references = 1;
			}
			else
			{
				communicator = 0;
				headset_open_counts_4842ac[port]--;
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
				microphones_left_408888--;
			else
				earphones_left_408884--;
		}
	}
	KfLowerIrql(irql);
	*out = communicator;
	return result;
}

// The isochronous endpoint is closed.
void __stdcall communicator_closed_4110c7(s_request *, void *context)
{
	c_communicator *communicator = (c_communicator *)context;
	communicator->stream->endpoint = 0;
	long port;
	if (communicator->input)
		port = communicator - microphones_4842b0;
	else
		port = communicator - earphones_484320;
	headset_open_counts_4842ac[port]--;
	communicator->return_packets_410df6();
	if (communicator->removed)
	{
		communicator->node->set_extension_40b12e(0);
		communicator->node->detach_done_40c4e6();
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
long __stdcall open_communicator_411143(void *type, dword port, dword count, const s_wave_format *format, void *callback, void *context, c_communicator **out)
{
	long result = create_communicator_410f0c(type, port, count, format, out);
	if (result >= 0)
	{
		c_communicator *communicator = *out;
		communicator->context = context;
		communicator->callback = callback;
	}
	return result;
}

void c_communicator::begin_close_411173()
{
	open = 0;
	if (!closing)
	{
		closing = 1;
		stream->close_request.size = 0x1c;
		stream->close_request.function = USB_CLOSE_ISOCHRONOUS;
		stream->close_request.done = communicator_closed_4110c7;
		stream->close_request.context = this;
		stream->close_request.endpoint = stream->endpoint;
		node->send_request_40b4df((s_request *)&stream->close_request);
	}
}

// Closes the stream, waits for that and frees it.
void c_communicator::close_4111ce()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (stream->endpoint != 0)
	{
		busy = 1;
		INIT_EVENT(&stream->closed, 1, 0);
		if (!removed)
			begin_close_411173();
		KfLowerIrql(irql);
		KeWaitForSingleObject(&stream->closed, (KWAIT_REASON)0, 0, 0, 0);
	}
	else
	{
		used = 0;
		KfLowerIrql(irql);
	}
	if (input)
		microphones_left_408888++;
	else
		earphones_left_408884++;
	ExFreePool(stream->entries);
	stream->next = free_voice_streams_40888c;
	free_voice_streams_40888c = stream;
	stream = 0;
}

// Driver detach: the headset was taken out.
void __stdcall detach_communicator_411295(c_node *node)
{
	c_communicator *communicator = (c_communicator *)node->get_extension_40b12a();
	communicator->connected = 0;
	communicator->removed = 1;
	if (communicator->open)
		communicator->begin_close_411173();
	else if (!communicator->busy)
	{
		communicator->node = 0;
		node->set_extension_40b12e(0);
		node->detach_done_40c4e6();
		communicator->removed = 0;
	}
}

dword __stdcall c_communicator::release_4112dc()
{
	long left = decrement(&references);
	if (left < 0)
		return 0;
	if (left == 0)
		close_4111ce();
	return left;
}
