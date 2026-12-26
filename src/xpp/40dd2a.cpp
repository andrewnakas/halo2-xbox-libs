// The driver of external hubs: their ports are asked one after the other, new devices are handed to the enumeration.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

struct s_hub_descriptor { byte length, type, port_count; };
struct s_hub_configuration { byte length, type; word total_length; byte interface_count, value; byte rest[0x2a]; };

extern union
{
	byte bytes[0x30];
	s_hub_configuration configuration;
	s_hub_descriptor hub;
} data_484178;                    // the descriptor of the configuration, later of the hub
extern s_request data_4841a8;     // resets and disables a port
extern c_node *data_4841d8;       // the device behind that port
extern KDPC data_484208;
extern dword data_484224;         // what the timer waits for: 0 a descriptor, 1 a reset, 2 the end of a port, 3 a new hub

void __stdcall function_40dd2a(s_request *request, void *context)
{
	if (request->status < 0)
	{
		KeCancelTimer(&data_4841e0);
		((c_node *)context)->function_40c4e1(request->status, data_4841d8);
	}
}

void __stdcall function_40dd56(s_request *request, void *context)
{
	KeCancelTimer(&data_4841e0);
	((c_node *)context)->function_40c7ad(request->status, data_4841d8);
}

void __stdcall function_40e65e(s_request *request, void *context);

void __stdcall function_40dd7a(c_node *node)
{
	s_hub *hub = (s_hub *)node->function_40b12a();
	SET_CONTROL(&hub->request, 0, 0, 0, 0, function_40e65e, node, 0x23, 1, 1, hub->port, 0);
	node->function_40b4df(&hub->request);
}

void __stdcall function_40ddd7(s_hub *hub, dword active)
{
	if (hub->active && !active)
	{
		function_40c463();
		hub->active = 0;
	}
	else if (!hub->active && active)
	{
		function_40c45c();
		hub->active = 1;
	}
}

extern "C" void __stdcall function_40de0d(KDPC *, void *context, void *, void *)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->function_40b12a();
	switch (data_484224)
	{
	case 0:
		node->function_40b117(&hub->request);
		break;
	case 1:
		node->function_40c4e1(0x80000600, data_4841d8);
		break;
	case 2:
		node->function_40c7ad(0x80000600, data_4841d8);
		break;
	case 3:
		if (data_484228 != 0)
		{
			function_40ddd7(data_484228, 0);
			data_484228 = 0;
		}
		break;
	}
}

void __stdcall function_40de7e(dword step)
{
	if (data_484228 != 0)
	{
		KeCancelTimer(&data_4841e0);
		function_40ddd7(data_484228, 0);
		data_484228 = 0;
	}
	LARGE_INTEGER due;
	if (step == 0)
		due.QuadPart = -100000000;
	else if (step == 3)
		due.QuadPart = -750000;
	else
		due.QuadPart = -5000000;
	data_484224 = step;
	KeSetTimer(&data_4841e0, due, &data_484208);
}

void __stdcall function_40dee1(c_node *node)
{
	s_hub *hub = (s_hub *)node->function_40b12a();
	word feature;
	if (hub->status.changed & 0x10)
	{
		if (data_484224 == 1 && data_4841d8 != 0)
		{
			long status = 0;
			KeCancelTimer(&data_4841e0);
			if (hub->status.current & 2 && !(hub->status.current & 0x10))
			{
				if (hub->status.current & 0x200)
					status = 0x1000000;
			}
			else
				status = 0x80000600;
			c_node *device = data_4841d8;
			data_4841d8 = 0;
			node->function_40c4e1(status, device);
		}
		hub->status.changed &= ~0x10;
		feature = 0x14;
	}
	else if (hub->status.changed & 1)
	{
		byte port = hub->port;
		byte mask = 1 << (port - 1);
		if (hub->status.current & 1)
		{
			if (hub->connected & mask)
				node->function_40c65d(port);
			function_40dd7a(node);
			return;
		}
		if (hub->connected & mask)
		{
			hub->connected &= ~mask;
			node->function_40c65d(port);
		}
		hub->status.changed &= ~1;
		feature = 0x10;
	}
	else if (hub->status.changed & 2)
	{
		hub->status.changed &= ~2;
		feature = 0x11;
	}
	else if (hub->status.changed & 4)
	{
		hub->status.changed &= ~4;
		feature = 0x12;
	}
	else if (hub->status.changed & 8)
	{
		hub->status.changed &= ~8;
		feature = 0x13;
	}
	else
	{
		hub->status.changed = 0;
		function_40e62e(&hub->request, node);
		return;
	}
	SET_CONTROL(&hub->request, 0, 0, 0, 0, function_40e62e, node, 0x23, 1, feature, hub->port, 0);
	node->function_40b4df(&hub->request);
}

void __stdcall function_40e02f(s_request *, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->function_40b12a();
	node->function_40b12e(0);
	hub->flags &= ~1;
	data_484232--;
	if (hub->flags & 2)
	{
		function_40ddd7(hub, 0);
		if (hub == data_484228)
		{
			KeCancelTimer(&data_4841e0);
			data_484228 = 0;
		}
		node->function_40c4e6();
	}
	else
		node->function_40c8b2(0x80000100);
}

void __stdcall function_40e092(c_node *node, byte port, c_node *device, byte disable)
{
	s_hub *hub = (s_hub *)node->function_40b12a();
	byte code = 3;
	word feature = 4;
	dword step = 1;
	request_callback done = function_40dd2a;
	if (hub != 0 && hub->port_count >= port)
	{
		data_4841d8 = device;
		if (disable)
		{
			code = 1;
			feature = 1;
			done = function_40dd56;
			step = 2;
		}
		SET_CONTROL(&data_4841a8, 0, 0, 0, 0, done, node, 0x23, code, feature, port, 0);
		function_40de7e(step);
		node->function_40b4df(&data_4841a8);
	}
	else
		node->function_40c4e1(0x80000300, device);
}

void __stdcall function_40e179(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	SET_CLOSE_CONTROL(request, function_40e02f, node);
	node->function_40b4df(request);
}

void __stdcall function_40e19b(c_node *node)
{
	s_hub *hub = (s_hub *)node->function_40b12a();
	SET_CLOSE(&hub->request, hub->endpoint, function_40e179, node);
	node->function_40b4df(&hub->request);
}

void __stdcall function_40e364(s_request *request, void *context);

void __stdcall function_40e1cd(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->function_40b12a();
	if (hub->flags & 2)
	{
		function_40e19b(node);
		return;
	}
	if (request->status < 0)
	{
		hub->flags |= 8;
		node->function_40c6d4();
		return;
	}
	SET_STATE(request, hub->endpoint, 4);
	node->function_40b4df(request);
	SET_INTERRUPT(request, hub->endpoint, &hub->status, hub->packet_size, 2, 1, function_40e364, node);
	node->function_40b4df(request);
}

void __stdcall function_40e25e(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->function_40b12a();
	if (hub->flags & 2)
		function_40e19b(node);
	else if (request->status >= 0)
	{
		hub->errors = 0;
		function_40dee1(node);
	}
	else
	{
		hub->errors++;
		if (hub->errors > 3)
		{
			hub->flags |= 8;
			node->function_40c6d4();
		}
		else
		{
			request->length = 4;
			node->function_40b4df(request);
		}
	}
}

void __stdcall function_40e2b9(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->function_40b12a();
	if (hub->flags & 2)
		function_40e19b(node);
	else if (request->status < 0)
	{
		hub->errors++;
		if (hub->errors > 3)
		{
			hub->flags |= 8;
			node->function_40c6d4();
		}
		else
		{
			request->length = 4;
			node->function_40b4df(request);
		}
	}
	else
	{
		hub->errors = 0;
		function_40e55b(node);
	}
}

void __stdcall function_40e314(c_node *node)
{
	s_hub *hub = (s_hub *)node->function_40b12a();
	hub->flags |= 2;
	dword mask = 1;
	byte port = 1;
	do
	{
		if (hub->connected & mask)
		{
			node->function_40c65d(port);
			hub->connected &= ~mask;
		}
		mask <<= 1;
		port++;
	}
	while (port <= hub->port_count);
	if (hub->flags & 8)
		function_40e19b(node);
}

void __stdcall function_40e364(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->function_40b12a();
	if (hub->flags & 2)
	{
		function_40e19b(node);
		return;
	}
	if (request->status >= 0)
	{
		if (hub == data_484228)
		{
			KeCancelTimer(&data_4841e0);
			data_484228 = 0;
		}
		function_40ddd7(hub, 1);
		hub->errors = 0;
		hub->waiting = (byte)hub->status.current & (1 << (hub->port_count + 1)) - 1;
		function_40e55b(node);
	}
	else
	{
		hub->errors++;
		if (hub->errors > 3)
		{
			hub->flags |= 8;
			node->function_40c6d4();
		}
		else
		{
			SET_CONTROL(request, 0, 0, 0, 0, function_40e1cd, node, 2, 1, 0, hub->number, 0);
			node->function_40b4df(request);
		}
	}
}

void __stdcall function_40e430(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->function_40b12a();
	if (hub->flags & 2)
	{
		function_40e19b(node);
		return;
	}
	if (request->status < 0)
	{
		hub->errors++;
		if (hub->errors > 3)
		{
			hub->flags |= 8;
			node->function_40c6d4();
		}
		else
		{
			request->length = 4;
			node->function_40b4df(request);
		}
		return;
	}
	word feature;
	hub->errors = 0;
	if (hub->status.changed & 1)
	{
		feature = 0;
		hub->status.changed &= ~1;
	}
	else if (hub->status.changed & 2)
	{
		feature = 1;
		hub->status.changed &= ~2;
	}
	else
	{
		function_40e55b(node);
		return;
	}
	SET_CONTROL(&hub->request, 0, 0, 0, 0, function_40e2b9, node, 0x20, 1, feature, 0, 0);
	node->function_40b4df(&hub->request);
}

void __stdcall function_40e4f0(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->function_40b12a();
	if (hub->port == hub->port_count)
	{
		hub->port = 0;
		SET_INTERRUPT(&hub->request, hub->endpoint, &hub->status, hub->packet_size, 2, 1, function_40e364, node);
	}
	else
	{
		hub->port++;
		request->setup.index = hub->port;
	}
	node->function_40b4df(&hub->request);
}

void __stdcall function_40e55b(c_node *node)
{
	s_hub *hub = (s_hub *)node->function_40b12a();
	byte waiting, mask;
	mask = 1;
	hub->port = 0;
	waiting = hub->waiting;
	do
	{
		if (waiting & mask)
		{
			hub->waiting &= ~mask;
			break;
		}
		hub->port++;
		mask <<= 1;
	}
	while (hub->port <= hub->port_count);
	if (hub->port > hub->port_count)
	{
		SET_INTERRUPT(&hub->request, hub->endpoint, &hub->status, hub->packet_size, 2, 1, function_40e364, node);
		function_40ddd7(hub, 0);
	}
	else if (hub->port == 0)
		SET_CONTROL(&hub->request, &hub->status, 4, 2, 0, function_40e430, node, 0xa0, 0, 0, 0, 4);
	else
		SET_CONTROL(&hub->request, &hub->status, 4, 2, 0, function_40e25e, node, 0xa3, 0, 0, hub->port, 4);
	node->function_40b4df(&hub->request);
}

void __stdcall function_40e62e(s_request *, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->function_40b12a();
	if (hub->flags & 2)
		function_40e19b(node);
	else if (hub->status.changed != 0)
		function_40dee1(node);
	else
		function_40e55b(node);
}

void __stdcall function_40e65e(s_request *, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->function_40b12a();
	hub->status.changed &= ~1;
	byte mask = 1 << (hub->port - 1);
	node->function_40c295(hub->port, 5);
	hub->connected |= mask;
	SET_CONTROL(&hub->request, 0, 0, 0, 0, function_40e62e, node, 0x23, 1, 0x10, hub->port, 0);
	node->function_40b4df(&hub->request);
}

void __stdcall function_40e6de(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->function_40b12a();
	KeCancelTimer(&data_4841e0);
	if (request->status < 0)
	{
		function_40e19b(node);
		return;
	}
	hub->port_count = data_484178.hub.port_count;
	if (hub->port_count > 7)
		hub->port_count = 7;
	function_40de7e(3);
	data_484228 = hub;
	function_40ddd7(hub, 1);
	node->function_40c8b2(0);
	hub->port = 1;
	SET_CONTROL(&hub->request, 0, 0, 0, 0, function_40e4f0, node, 0x23, 3, 8, 1, 0);
	node->function_40b4df(&hub->request);
}

void __stdcall function_40e789(s_request *request, void *context)
{
	KeCancelTimer(&data_4841e0);
	if (request->status < 0)
	{
		function_40e19b((c_node *)context);
		return;
	}
	c_node *node = (c_node *)context;
	SET_CONTROL(request, &data_484178, 8, 2, 1, function_40e6de, node, 0xa0, 6, 0x2900, 0, 8);
	function_40de7e(0);
	node->function_40b4df(request);
}

void __stdcall function_40e805(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->function_40b12a();
	KeCancelTimer(&data_4841e0);
	if (request->status >= 0)
	{
		dword offset = 0;
		byte *descriptor = data_484178.bytes;
		if (data_484178.configuration.total_length <= sizeof(data_484178) && request->length >= data_484178.configuration.total_length)
		{
			dword length = data_484178.configuration.total_length;
			do
			{
				offset += *descriptor;
				if (*descriptor == 0 || offset >= length)
					goto failed;
				descriptor = &data_484178.bytes[offset];
			}
			while (descriptor[1] != 5);
			s_endpoint_descriptor *endpoint = (s_endpoint_descriptor *)descriptor;
			if (endpoint->packet_size <= 4)
				hub->packet_size = (byte)endpoint->packet_size;
			else
				hub->packet_size = 4;
			hub->number = endpoint->address;
			SET_OPEN(request, endpoint->address, endpoint->attributes & 3, 0x10, hub->packet_size);
			if (node->function_40b4df(request) >= 0)
			{
				hub->endpoint = request->endpoint;
				SET_CONTROL(request, 0, 0, 0, 0, function_40e789, node, 0, 9, data_484178.configuration.value, 0, 0);
				function_40de7e(0);
				node->function_40b4df(request);
				return;
			}
		}
	}
failed:
	function_40e179(request, node);
}

void __stdcall function_40e92b(c_node *node)
{
	dword i = 0;
	if (data_484232 < data_484230)
	{
		while (data_484234[i].flags & 1)
			i++;
		data_484232++;
		s_hub *hub = &data_484234[i];
		node->function_40b12e(hub);
		hub->flags = hub->flags & 0xf5 | 1;
		hub->connected = 0;
		hub->errors = 0;
		SET_OPEN_CONTROL(&hub->request);
		node->function_40b4df(&hub->request);
		SET_CONTROL(&hub->request, &data_484178, 0x30, 2, 1, function_40e805, node, 0x80, 6, 0x200, 0, 0x30);
		KeInitializeDpc(&data_484208, function_40de0d, node);
		function_40de7e(0);
		node->function_40b4df(&hub->request);
	}
	else
		node->function_40c8b2(0x80000100);
}

void __fastcall function_40ea0d(s_host *host, s_port_changes *changes)
{
	byte mask = 1;
	for (byte i = 0; i < host->port_count; i++, mask <<= 1)
	{
		if (changes->changed & mask)
		{
			if (changes->connected & mask)
			{
				if (mask & host->connected)
					function_40c79a(host, i + 1);
				else
					host->connected |= mask;
				function_40c46a(host, i + 1);
			}
			else if (mask & host->connected)
			{
				host->connected &= ~mask;
				function_40c79a(host, i + 1);
			}
		}
	}
}
