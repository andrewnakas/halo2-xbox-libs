// USB host stack: enumeration of new devices, one at a time (address, descriptors, interfaces, drivers); resets of a memory unit.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

// ---- enumeration

union u_kind                      // of a device or an interface, to look up its driver
{
	dword value;
	struct { byte type, class_code, subclass, protocol; };
};

void __fastcall function_40c359()
{
	data_484090.timer_state = 1;
	start_timer(&data_484090.timer, -50000000, &data_484090.dpc);
}

void __stdcall function_40c37b(long status, void *context)
{
	data_484090.state = 0x81;
	if (status < 0)
		function_40c7e0(0, context);
	else
	{
		if (status == 0x1000000)
			((c_node *)context)->port |= 0x80;
		data_484090.timer_state = 2;
		start_timer(&data_484090.timer, -100000, &data_484090.dpc);
	}
}

void __stdcall function_40c3cc(s_request *, void *)
{
	data_484090.state = 0x84;
	data_484090.timer_state = 3;
	start_timer(&data_484090.timer, -20000, &data_484090.dpc);
}

byte __fastcall function_40c3f7(s_controller *controller)
{
	byte index = 0;
	dword mask = 1;
	byte address;
	for (address = 1; address < 0x80; address++)
	{
		if (!(controller->addresses[index] & mask))
		{
			controller->addresses[index] |= mask;
			break;
		}
		mask <<= 1;
		if (mask == 0)
		{
			index++;
			mask = 1;
		}
	}
	address &= 0x7f;
	return address;
}

void __fastcall function_40c428(s_controller *controller, byte address)
{
	byte index = 0;
	address--;
	while (address > 31)
	{
		address -= 32;
		index++;
	}
	controller->addresses[index] &= ~(1 << address);
}

void function_40c45c()
{
	data_484090.field_e4++;
}

void function_40c463()
{
	data_484090.field_e4--;
}

void __stdcall function_40c46a(s_host *host, byte port)
{
	((s_controller *)host - 1)->root->function_40c295(port, 5);
}

void function_40c47f()
{
	c_node *node = data_484090.current;
	s_host *host = HOST(node->controller);
	if (data_484090.field_1)
	{
		function_40c7e0(0, node);
		return;
	}
	data_484090.state = 0;
	c_node *hub = node->function_40b0d2();
	if (hub->type == 0)
		function_40ea9c(host, node->port & 0x7f, function_40c37b, node);
	else
		function_40e092(hub, node->port & ~0x80, node, 0);
}

void c_node::function_40c4e1(long status, c_node *node)
{
	function_40c37b(status, node);
}

void c_node::function_40c4e6()
{
	if (field_7 != 0xff)
	{
		s_public_type *public_type = driver->types[field_7];
		if (public_type != 0)
			function_409862(public_type, slot, 0);
	}
	if (type == 5)
	{
		c_node *device = function_40b0d2();
		if (!device->function_40b40e(this))
		{
			function_40c428(device->controller, device->address);
			data_484090.function_40c263(device);
		}
	}
	else if (address != 0)
		function_40c428(controller, address);
	data_484090.function_40c263(this);
}

void __stdcall function_40c55c(c_node *node)
{
	if (node->type == 4)
	{
		c_node *child = node->function_40b0e9();
		while (child != 0)
		{
			c_node *next = child->function_40b100();
			if (child->driver != 0)
				child->driver->detach(child);
			else
				child->function_40c4e6();
			child = next;
		}
	}
	else if (node->driver != 0)
		node->driver->detach(node);
	else
		node->function_40c4e6();
}

void __stdcall function_40c5ae(s_request *, void *context)
{
	if (data_484090.field_1)
		function_40c55c((c_node *)context);
	data_484090.field_1 = 0;
	if (data_484090.waiting == 0)
	{
		data_484090.current = 0;
		data_484090.busy = 0;
	}
	else
	{
		data_484090.current = data_484090.waiting;
		data_484090.waiting = data_484090.current->next;
		data_484090.port = data_484090.current->address;
		data_484090.state = 0x80;
		data_484090.current->type = 0xfd;
		data_484090.current->next = 0;
		data_484090.current->address = 0;
		LARGE_INTEGER now;
		KeQuerySystemTime(&now);
		if (now.QuadPart > data_484090.current->time.QuadPart)
			function_40c47f();
		else
		{
			data_484090.timer_state = 0;
			KeSetTimer(&data_484090.timer, data_484090.current->time, &data_484090.dpc);
		}
	}
}

void c_node::function_40c65d(byte in_port)
{
	c_node *node = function_40b395(in_port);
	if (node != 0)
	{
		function_40b40e(node);
		if (node->type == 0xfe)
		{
			if (data_484090.waiting == node)
				data_484090.waiting = node->next;
			else
			{
				c_node *before = data_484090.waiting;
				while (node != before->next)
					before = before->next;
				before->next = node->next;
			}
			node->next = 0;
			data_484090.function_40c263(node);
		}
		else if (data_484090.busy && data_484090.current == node)
			data_484090.field_1 = 1;
		else
			function_40c55c(node);
	}
}

void c_node::function_40c6d4()
{
	c_node *device;
	if (type == 5)
		device = function_40b0d2();
	else
		device = this;
	c_node *hub = device->function_40b0d2();
	if (hub != 0)
	{
		byte number = device->port & 0x7f;
		hub->function_40c65d(number);
		hub->function_40c295(number, 5);
	}
}

void c_node::function_40c719()
{
	byte tries = 0;
	byte number = 0;
	c_node *hub = 0;
	data_484090.state = 10;
	if (!data_484090.field_1)
	{
		hub = function_40b0d2();
		hub->function_40b40e(this);
		if (data_484090.port)
		{
			tries = data_484090.port;
			number = port & 0x7f;
		}
	}
	if (address != 0)
		function_40c428(controller, address);
	data_484090.function_40c263(this);
	if (tries)
		hub->function_40c295(number, tries - 1);
	data_484090.field_1 = 0;
	function_40c5ae(0, this);
}

void __stdcall function_40c79a(s_host *host, byte port)
{
	((s_controller *)host - 1)->root->function_40c65d(port);
}

void c_node::function_40c7ad(long status, c_node *node)
{
	data_484090.state = 9;
	if (status < 0 && !data_484090.field_1)
		node->address = 0;
	if (data_484090.field_1)
		data_484090.port = 0;
	node->function_40c719();
}

void __stdcall function_40c7e0(s_request *, void *context)
{
	data_484090.state = 8;
	if (!data_484090.field_1)
	{
		c_node *node = (c_node *)context;
		c_node *hub = node->function_40b0d2();
		if (hub->type == 0)
		{
			function_40eae9(HOST(node->controller), node->port & 0x7f);
			node->function_40c7ad(0, node);
		}
		else
			function_40e092(hub, node->port & ~0x80, node, 1);
	}
	else
	{
		data_484090.port = 0;
		((c_node *)context)->function_40c719();
	}
}

void __stdcall function_40c84d(s_request *request, void *context)
{
	KeCancelTimer(&data_484090.timer);
	data_484090.state = 3;
	if (request->status >= 0 && !data_484090.field_1)
		data_484090.request.done = function_40c3cc;
	else
		data_484090.request.done = function_40c7e0;
	c_node *node = (c_node *)context;
	data_484090.request.size = 0x1c;
	data_484090.request.function = 0x43;
	function_40dc12(HOST(node->controller), &data_484090.request);
	node->endpoint = 0;
}

void c_node::function_40c8b2(long status)
{
	long again = 1;
	data_484090.state = 7;
	if (status < 0)
	{
		if (status == 0x80000400)
			again = 0;
		driver = 0;
	}
	else if (field_7 != 0xff)
	{
		s_public_type *public_type = driver->types[field_7];
		if (public_type != 0)
			function_409862(public_type, slot, 1);
	}
	if (type != 2 && type != 1)
	{
		c_node *node = this;
		void *old_endpoint = endpoint;
		endpoint = 0;
		request_callback done = function_40c5ae;
		if (type == 5)
		{
			c_node *after = function_40b100();
			node = function_40b0d2();
			if (!data_484090.field_1)
			{
				if (driver == 0)
				{
					node->function_40b40e(this);
					data_484090.function_40c263(this);
					if (node->function_40b0e9() == 0)
					{
						data_484090.port = 0;
						function_40c7e0(0, node);
						return;
					}
				}
				if (after != 0)
				{
					byte *descriptor = data_484090.interface_descriptor;
					do
						descriptor += *descriptor;
					while (descriptor[1] != 4);
					data_484090.interface_descriptor = descriptor;
					after->child = data_484090.interface_descriptor[2];
					u_kind kind;
					kind.class_code = data_484090.interface_descriptor[5];
					kind.subclass = data_484090.interface_descriptor[6];
					kind.protocol = data_484090.interface_descriptor[7];
					kind.type = 0x82;
					after->function_40ca3e(kind.value);
					return;
				}
			}
		}
		else if (status < 0)
		{
			if (!again)
				data_484090.port = 0;
			done = function_40c7e0;
		}
		data_484090.request.done = done;
		data_484090.request.endpoint = old_endpoint;
		data_484090.request.size = 0x1c;
		data_484090.request.function = 0x43;
		data_484090.request.context = node;
		function_40dc12(HOST(node->controller), &data_484090.request);
	}
	else if (status < 0)
	{
		if (!again)
			data_484090.port = 0;
		function_40c7e0(0, this);
	}
	else
		function_40c5ae(0, this);
}

void c_node::function_40ca3e(dword kind)
{
	function_40b60b();
	if (slot != 0x20)
	{
		driver = function_40b09d(kind);
		if (driver != 0)
		{
			driver->attach(this);
			return;
		}
		function_40c8b2(0x80000400);
	}
	else
		function_40c8b2(0x80000400);
}

#define SET_NEXT_CONTROL(r, buffer_, length_, done_, setup_type_, setup_request_, value_, index_, setup_length_) \
	((r)->done = (done_), (r)->buffer = (buffer_), (r)->length = (length_), \
	(r)->setup.type = (setup_type_), (r)->setup.request = (setup_request_), (r)->setup.value = (value_), (r)->setup.index = (index_), \
	(r)->setup.length = (setup_length_))

void __stdcall function_40ca72(s_request *request, void *context)
{
	KeCancelTimer(&data_484090.timer);
	data_484090.state = 2;
	if (request->status >= 0 && !data_484090.field_1)
	{
		if (request->length >= 8 && data_484090.device.packet_size <= 0x40 && data_484090.device.type == 1
			&& (data_484090.device.length == 8 || data_484090.device.length == 0x12))
		{
			c_node *node = (c_node *)context;
			node->packet_size = data_484090.device.packet_size;
			node->address = function_40c3f7(node->controller);
			SET_NEXT_CONTROL(&data_484090.request, 0, 0, function_40c84d, 0, 5, node->address, 0, 0);
			function_40c359();
			function_40dc12(HOST(node->controller), &data_484090.request);
			return;
		}
		request->status = 0x80000600;
	}
	function_40c84d(request, context);
}

void __stdcall function_40cb4d(s_request *request, c_node *node)
{
	KeCancelTimer(&data_484090.timer);
	data_484090.state = 6;
	if (request->status >= 0 && !data_484090.field_1)
	{
		node->toggle = 0;
		byte *descriptor = data_484090.configuration;
		do
		{
			descriptor += *descriptor;
			if (descriptor >= data_484090.configuration + sizeof(data_484090.configuration) || *descriptor == 0)
			{
				data_484090.port = 0;
				request->status = 0x80000400;
				function_40c84d(request, node);
				return;
			}
		}
		while (descriptor[1] != 4);
		data_484090.interface_descriptor = descriptor;
		if (data_484090.header.interface_count != 1 && data_484090.field_7b != 0)
		{
			node->type = 4;
			node->child = 0x80;
			for (dword i = 0; i < data_484090.header.interface_count && data_484090.field_7b > i; i++)
			{
				c_node *child = data_484090.function_40aff0();
				if (child == 0)
					break;
				child->type = 5;
				child->port = node->port & 0x80 | (byte)i + 1;
				child->address = node->address;
				child->endpoint = node->endpoint;
				child->controller = node->controller;
				child->packet_size = node->packet_size;
				child->toggle = node->toggle;
				node->function_40b3c6(child);
			}
			node->endpoint = 0;
			node = node->function_40b0e9();
		}
		else
			node->type = 3;
		node->child = data_484090.interface_descriptor[2];
		u_kind kind;
		kind.class_code = data_484090.interface_descriptor[5];
		kind.subclass = data_484090.interface_descriptor[6];
		kind.protocol = data_484090.interface_descriptor[7];
		kind.type = 0x82;
		node->function_40ca3e(kind.value);
	}
	else
		function_40c84d(request, node);
}

void __stdcall function_40cd94(s_request *request, void *context);

void __fastcall function_40cc94(c_node *node)
{
	s_host *host = HOST(node->controller);
	data_484090.state = 1;
	if (data_484090.field_1)
	{
		function_40c7e0(0, node);
		return;
	}
	node->toggle = 0;
	s_request *request = &data_484090.request;
	SET_OPEN(&data_484090.request, 0, 0, 0, 8);
	data_484090.request.open.low_speed = node->port >> 7;
	data_484090.request.open.address = 0;
	function_40dc12(host, request);
	node->endpoint = data_484090.request.endpoint;
	SET_CONTROL_ON(&data_484090.request, node->endpoint, &data_484090.device, 8, 2, 0, function_40ca72, node, 0x80, 6, 0x100, 0, 8);
	function_40c359();
	function_40dc12(host, request);
}

void __stdcall function_40cd94(s_request *request, void *context)
{
	KeCancelTimer(&data_484090.timer);
	data_484090.state = 5;
	if (request->status >= 0 && !data_484090.field_1)
	{
		if (data_484090.header.total_length > 0x50)
		{
			data_484090.port = 0;
			request->status = 0x80000400;
			function_40c84d(request, context);
		}
		else if (data_484090.header.total_length != request->length)
		{
			request->status = 0x80000000;
			function_40c84d(request, context);
		}
		else
		{
			SET_NEXT_CONTROL(&data_484090.request, 0, 0, (request_callback)function_40cb4d, 0, 9, data_484090.header.value, 0, 0);
			function_40c359();
			function_40dc12(HOST(((c_node *)context)->controller), &data_484090.request);
		}
	}
	else
		function_40c84d(request, context);
}

void __fastcall function_40ce4d(s_request *, c_node *node)
{
	data_484090.state = 4;
	if (data_484090.field_1)
	{
		function_40c7e0(0, node);
		return;
	}
	if (data_484090.device.class_code != 0)
	{
		node->type = data_484090.device.class_code != 9 ? 2 : 1;
		u_kind kind;
		kind.class_code = data_484090.device.class_code;
		kind.subclass = data_484090.device.subclass;
		kind.protocol = data_484090.device.protocol;
		kind.type = 0x81;
		node->function_40ca3e(kind.value);
		return;
	}
	s_request *request = &data_484090.request;
	SET_OPEN(&data_484090.request, 0, 0, 0, data_484090.device.packet_size);
	data_484090.request.open.low_speed = node->port >> 7;
	data_484090.request.open.address = node->address;
	function_40dc12(HOST(node->controller), request);
	node->endpoint = data_484090.request.endpoint;
	SET_CONTROL_ON(&data_484090.request, node->endpoint, &data_484090.header, 0x50, 2, 1, function_40cd94, node, 0x80, 6, 0x200, 0, 0x50);
	function_40c359();
	function_40dc12(HOST(node->controller), request);
}

void __stdcall function_40cf98(KDPC *, void *, void *, void *)
{
	switch (data_484090.timer_state)
	{
	case 0:
		function_40c47f();
		break;
	case 1:
		function_40daa1(HOST(data_484090.current->controller), &data_484090.request);
		break;
	case 2:
		function_40cc94(data_484090.current);
		break;
	case 3:
		function_40ce4d(&data_484090.request, data_484090.current);
		break;
	}
}

// ---- memory units: one SCSI command

void __stdcall function_40cfec(KDPC *, void *context, void *, void *)
{
	s_unit *unit = (s_unit *)context;
	unit->flags &= ~0x100;
	if (unit->flags & 0x200)
		unit->slot->node->function_40b117(&unit->request);
	if (unit->flags & 0x400)
		unit->slot->node->function_40b117((s_request *)&unit->second_request);
}

void __stdcall function_40d50e(s_request *request, void *context);
void __stdcall function_40d3fd(s_request *request, void *context);
void __stdcall function_40d23a(s_request *request, void *context);

void __fastcall function_40d027(s_unit *unit, long status)
{
	s_unit_slot *slot = unit->slot;
	if (unit->flags & 0x100)
	{
		KeCancelTimer(&unit->timer);
		unit->flags &= ~0x100;
	}
	if (unit->flags & 6)
	{
		unit->transfer.done(unit, 0xc000009d);
		return;
	}
	unit->flags |= 0x1000;
	unit->moved = status;
	SET_STATE(&unit->request, unit->out_endpoint, 4);
	slot->node->function_40b4df(&unit->request);
	unit->flags |= 0x300;
	start_timer(&unit->timer, -1000000, &unit->dpc);
	SET_CONTROL(&unit->request, 0, 0, 0, 0, function_40d50e, unit, 2, 1, 0, slot->in_number, 0);
	slot->node->function_40b4df(&unit->request);
}

void __stdcall function_40d12d(s_request *request, void *context)
{
	s_unit *unit = (s_unit *)context;
	long result = 0;
	if (unit->flags & 0x100)
	{
		KeCancelTimer(&unit->timer);
		unit->flags &= ~0x100;
	}
	unit->flags &= ~0x200;
	if (request->status < 0)
		result = function_40b1b7(request->status);
	if (unit->status.signature != 'SBSU')
		result = 0xc0000001;
	if (unit->status.tag != unit->transfer.command.tag)
		result = 0xc0000001;
	if (unit->status.status == 2)
		result = 0xc0000001;
	if (unit->status.status == 1)
		result = 0xc000003e;
	if ((result & 0xc0000000) == 0xc0000000)
		function_40d027(unit, result);
	else
		unit->transfer.done(unit, 0);
}

void __fastcall function_40d1b1(s_unit *unit)
{
	SET_INTERRUPT(&unit->request, unit->out_endpoint, &unit->status, sizeof(unit->status), 2, 0, function_40d12d, unit);
	start_timer(&unit->timer, (int64)unit->transfer.timeout * -100000, &unit->dpc);
	unit->slot->node->function_40b4df(&unit->request);
}

void __fastcall function_40d337(s_request *request, s_unit *unit)
{
	void *endpoint;
	byte direction;
	if ((unit->transfer.direction & 3) == 1)
	{
		endpoint = unit->out_endpoint;
		direction = 2;
	}
	else
	{
		endpoint = unit->in_endpoint;
		direction = 1;
	}
	byte *buffer;
	if (unit->transfer.direction & 4)
	{
		if (unit->moved < unit->transfer.skip_head)
			buffer = data_480fd8.block + unit->moved;
		else if (unit->moved < unit->transfer.skip_tail)
			buffer = unit->transfer.buffer - unit->transfer.skip_head + unit->moved;
		else
			buffer = data_480fd8.block + (unit->transfer.skip_head - unit->transfer.skip_tail) + unit->moved;
	}
	else
		buffer = unit->transfer.buffer + unit->moved;
	dword length = unit->transfer.length - unit->moved;
	if (length > 0x400)
		length = 0x400;
	unit->moved += length;
	SET_INTERRUPT(request, endpoint, buffer, length, direction, 0, function_40d23a, unit);
	start_timer(&unit->timer, -1500000, &unit->dpc);
	unit->slot->node->function_40b4df(request);
}

void __stdcall function_40d23a(s_request *request, void *context)
{
	s_unit *unit = (s_unit *)context;
	if (unit->flags & 0x800)
	{
		long status;
		unit->flags &= ~0x800;
		if (request == &unit->request)
			status = unit->second_request.status;
		else
			status = unit->request.status;
		unit->flags &= ~0x600;
		function_40d027(unit, function_40b1b7(status));
		return;
	}
	if (request->status >= 0 && !(unit->flags & 6))
	{
		if (unit->moved < unit->transfer.length)
			function_40d337(request, unit);
		else
		{
			if (request == &unit->request)
			{
				unit->flags &= ~0x200;
				if (unit->flags & 0x400)
					return;
			}
			else
			{
				unit->flags &= ~0x400;
				if (unit->flags & 0x200)
					return;
			}
			unit->flags |= 0x200;
			function_40d1b1(unit);
		}
		return;
	}
	if (request == &unit->request)
	{
		unit->flags &= ~0x200;
		if (unit->flags & 0x400)
		{
			unit->flags |= 0x800;
			unit->slot->node->function_40b117((s_request *)&unit->second_request);
			return;
		}
	}
	else
	{
		unit->flags &= ~0x400;
		if (unit->flags & 0x200)
		{
			unit->flags |= 0x800;
			unit->slot->node->function_40b117(&unit->request);
			return;
		}
	}
	function_40d027(unit, function_40b1b7(request->status));
}

void __stdcall function_40d3fd(s_request *request, void *context)
{
	s_unit *unit = (s_unit *)context;
	if (request->status >= 0 && !(unit->flags & 6))
	{
		if (unit->transfer.buffer != 0)
		{
			unit->moved = 0;
			function_40d337(&unit->request, unit);
			if (unit->moved < unit->transfer.length)
			{
				unit->flags |= 0x400;
				function_40d337((s_request *)&unit->second_request, unit);
			}
		}
		else
			function_40d1b1(unit);
	}
	else
	{
		unit->flags &= ~0x200;
		function_40d027(unit, function_40b1b7(request->status));
	}
}

void __fastcall function_40d465(s_unit *unit)
{
	s_command *command = &unit->transfer.command;
	command->signature = 'CBSU';
	command->tag = (dword)unit->irp;
	command->length = unit->transfer.length;
	command->flags = unit->transfer.direction << 7;
	command->lun = 0;
	command->size = 10;
	unit->flags |= 0x100;
	start_timer(&unit->timer, -800000, &unit->dpc);
	unit->flags |= 0x200;
	SET_INTERRUPT(&unit->request, unit->in_endpoint, command, 0x1f, 1, 0, function_40d3fd, unit);
	unit->slot->node->function_40b4df(&unit->request);
}

void __stdcall function_40d50e(s_request *request, void *context)
{
	s_unit *unit = (s_unit *)context;
	s_unit_slot *slot = unit->slot;
	dword step = unit->flags & 0x7000;
	unit->flags &= ~0x200;
	if (unit->flags & 0x100)
	{
		KeCancelTimer(&unit->timer);
		unit->flags &= ~0x100;
	}
	if (unit->flags & 6)
	{
		unit->transfer.done(unit, 0xc000009d);
		return;
	}
	if (request->status < 0)
	{
		unit->flags &= ~0x7000;
		slot->node->function_40c6d4();
		unit->transfer.done(unit, 0xc000009d);
		return;
	}
	switch (step)
	{
	case 0x1000:
		unit->flags = unit->flags & ~0x1000 | 0x2000;
		SET_STATE(&unit->request, unit->in_endpoint, 4);
		slot->node->function_40b4df(&unit->request);
		SET_CONTROL(&unit->request, 0, 0, 0, 0, function_40d50e, unit, 2, 1, 0, slot->out_number, 0);
		break;
	case 0x2000:
		unit->flags = unit->flags & ~0x2000 | 0x4000;
		SET_CONTROL(&unit->request, 0, 0, 1, 0, function_40d50e, unit, 0x21, 0xff, 0, slot->interface_number, 0);
		break;
	case 0x4000:
		unit->flags &= ~0x4000;
		if (unit->transfer.retries-- != 0)
			function_40d465(unit);
		else
			unit->transfer.done(unit, unit->moved);
		return;
	default:
		return;
	}
	unit->flags |= 0x300;
	start_timer(&unit->timer, -1000000, &unit->dpc);
	unit->flags |= 0x200;
	slot->node->function_40b4df(&unit->request);
}
