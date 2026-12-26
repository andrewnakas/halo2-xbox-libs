// The host controller's driver: opening, closing and flushing of endpoints, cancelling of requests; the dispatcher of all requests.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

void __fastcall function_40d70e(s_unit *unit)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (unit->flags & 6)
		unit->transfer.done(unit, 0xc000009d);
	else
		function_40d465(unit);
	KfLowerIrql(irql);
}

s_endpoint *__stdcall function_40d73c()
{
	s_endpoint *endpoint = data_55f000.endpoints;
	if (endpoint != 0)
		data_55f000.endpoints = endpoint->next;
	return endpoint;
}

long __fastcall function_40d74f(s_host *host, s_request *request)
{
	long result = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_endpoint *endpoint = function_40d73c();
	if (endpoint == 0)
		result = 0x80000100;
	else
	{
		memset(endpoint, 0, sizeof(*endpoint));
		endpoint->address = (dword)endpoint - data_55f000.to_physical;
		endpoint->type = request->open.type;
		endpoint->interval = request->open.interval;
		endpoint->bandwidth = function_40b054(request->open.packet_size, endpoint->type, request->open.low_speed);
		endpoint->control.address = request->open.address;
		endpoint->control.number = request->open.number;
		if (endpoint->type == 0)
			endpoint->control.direction = 0;
		else
			endpoint->control.direction = request->open.number & 0x80 ? 2 : 1;
		endpoint->control.low_speed = request->open.low_speed;
		endpoint->control.skip = 1;
		endpoint->control.isochronous = 0;
		endpoint->control.packet_size = request->open.packet_size;
		endpoint->next_address = 0;
		endpoint->head = 0;
		endpoint->tail = 0;
		if (request->open.toggle != 0)
		{
			dword mask = 1 << endpoint->control.number;
			if (endpoint->control.direction == 2)
				mask <<= 16;
			if (mask & *request->open.toggle)
				endpoint->head = 2;
		}
		if (endpoint->type != 0 && endpoint->type != 2)
			result = function_40ed27(host, endpoint);
		else
			function_40ec0d(host, endpoint);
		if (result >= 0)
			request->endpoint = endpoint;
		else
		{
			request->endpoint = 0;
			endpoint->next = data_55f000.endpoints;
			data_55f000.endpoints = endpoint;
		}
	}
	request->status = result;
	KfLowerIrql(irql);
	return result;
}

long __fastcall function_40d8c3(s_host *, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	request->state = endpoint->head & 1;
	if (endpoint->pending || endpoint->running)
		request->state |= 2;
	return 0;
}

long __fastcall function_40d8e4(s_host *, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	dword state = request->state;
	if (state & 4)
		endpoint->head &= ~2;
	if (state & 8)
		endpoint->head |= 2;
	if (!(state & 1) && endpoint->head & 1)
		endpoint->head &= ~1;
	return 0;
}

void __fastcall function_40d912(s_host *host, s_request *request)
{
	s_request *before = 0;
	s_request *entry = host->control_queue;
	while (entry != request)
	{
		before = entry;
		entry = entry->queued;
	}
	if (before == 0)
		host->control_queue = entry->queued;
	else
		before->queued = entry->queued;
	if (request == host->control_queue_end)
		host->control_queue_end = before;
}

void __fastcall function_40d94b(s_host *host, s_request *request)
{
	s_request *before = 0;
	s_request *entry = host->bulk_queue;
	while (entry != request)
	{
		before = entry;
		entry = entry->queued;
	}
	if (before == 0)
		host->bulk_queue = entry->queued;
	else
		before->queued = entry->queued;
	if (request == host->bulk_queue_end)
		host->bulk_queue_end = before;
}

void __fastcall function_40d984(s_endpoint *endpoint, s_request *request)
{
	s_request *before = 0;
	s_request *entry = endpoint->queue;
	while (entry != request)
	{
		before = entry;
		entry = entry->queued;
	}
	if (before == 0)
		endpoint->queue = entry->queued;
	else
		before->queued = entry->queued;
	if (request == endpoint->queue_end)
		endpoint->queue_end = before;
}

void __fastcall function_40d9b3(s_host *host, s_endpoint *endpoint)
{
	if (endpoint->pending)
	{
		s_request **link, **end;
		s_request *request, *before;
		switch (endpoint->type)
		{
		case 3:
			link = &endpoint->queue;
			end = &endpoint->queue_end;
			break;
		case 2:
			link = &host->bulk_queue;
			end = &host->bulk_queue_end;
			break;
		case 0:
			link = &host->control_queue;
			end = &host->control_queue_end;
			break;
		default:
			return;
		}
		do
		{
			request = *link;
			if (request->endpoint == endpoint)
			{
				*link = request->queued;
				request->status = 0xc000000f;
				endpoint->pending--;
				function_40b040(request);
			}
			else
			{
				before = request;
				link = &request->queued;
			}
		}
		while (*end != request);
		*end = before;
	}
}

void __fastcall function_40da29(s_host *host, s_endpoint *endpoint)
{
	endpoint->pauses++;
	if (!(endpoint->flags & 0x20))
	{
		endpoint->control.skip = 1;
		endpoint->frame = function_40f112(host) + 1;
		if (host->interrupts != 0)
			endpoint->flags |= 0x40;
		host->registers->interrupt_status = 4;
		host->registers->interrupt_enable = 4;
		endpoint->flags |= 0x20;
	}
}

extern "C" void __stdcall function_40da66(HAL_SHUTDOWN_REGISTRATION *registration)
{
	s_host *host = CONTAINING_RECORD(registration, s_host, shutdown);
	KIRQL irql = KfRaiseIrql(data_55f000.interrupts[host->index].Irql);
	host->registers->interrupt_disable = 0x80000033;
	host->registers->control = 2;
	KfLowerIrql(irql);
}

long __stdcall function_40daa1(s_host *host, s_request *request)
{
	if (request->flags & 1)
		return 0x40020000;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	long result;
	if (endpoint->flags & 0x10)
		result = 0x40020000;
	else if (request->flags & 2)
	{
		switch (endpoint->type)
		{
		case 0:
			function_40d912(host, request);
			break;
		case 2:
			function_40d94b(host, request);
			break;
		case 3:
			function_40d984(endpoint, request);
			break;
		default:
			result = 0x80000600;
			goto done;
		}
		endpoint->pending--;
		request->flags |= 1;
		request->status = 0xc000000f;
		function_40b040(request);
		result = 0;
	}
	else
	{
		request->flags |= 1;
		request->queued = host->cancelled;
		host->cancelled = request;
		function_40da29(host, endpoint);
		result = 0x40020000;
	}
done:
	KfLowerIrql(irql);
	return result;
}

long __fastcall function_40db58(s_host *host, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	endpoint->flags |= 0x10;
	function_40d9b3(host, endpoint);
	if (endpoint->type != 0 && endpoint->type != 2)
		function_40ef03(host, endpoint);
	else
		function_40ec4a(host, endpoint);
	function_40da29(host, endpoint);
	request->close.link = host->closed;
	host->closed = request;
	KfLowerIrql(irql);
	return 0x40000000;
}

long __fastcall function_40dbbf(s_host *host, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	long result = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	function_40d9b3(host, endpoint);
	if (endpoint->running)
	{
		request->close.link = host->flushed;
		host->flushed = request;
		function_40da29(host, endpoint);
		result = 0x40000000;
	}
	KfLowerIrql(irql);
	return result;
}

long __stdcall function_40dc12(s_host *host, s_request *request)
{
	long result;
	switch (request->function)
	{
	case 0x02:
		result = function_40d74f(host, request);
		break;
	case 0x04:
		result = function_40d8c3(host, request);
		break;
	case 0x05:
		result = function_40d8e4(host, request);
		break;
	case 0x07:
		request->state = function_40f112(host);
		result = 0;
		break;
	case 0x09:
		result = function_40f878(host, request);
		break;
	case 0x0b:
		result = function_40faf2(host, request);
		break;
	case 0x0c:
		result = function_40fc59(host, request);
		break;
	case 0x0d:
		result = function_40fd78(host, request);
		break;
	case 0x40:
	case 0x41:
		result = function_410422(host, request);
		break;
	case 0x43:
		result = function_40db58(host, request);
		break;
	case 0x46:
		result = function_40dbbf(host, request);
		break;
	case 0x4a:
		result = function_40fa25(host, request);
		break;
	default:
		result = 0x80000200;
		break;
	}
	if ((result & 0xc0000000) != 0x40000000)
	{
		request->status = result;
		function_40b040(request);
	}
	return result;
}
