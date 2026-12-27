// Memory units: one SCSI command, and the recovery after an error.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

void __fastcall memory_unit_transfer_next_piece(s_request *request, s_unit *unit);
void __stdcall memory_unit_recovery_step(s_request *request, void *context);
void __stdcall memory_unit_command_sent(s_request *request, void *context);
void __stdcall memory_unit_piece_done(s_request *request, void *context);

// Timer: cancels the transfers that are under way.
// @retail 0x40cfec
void __stdcall memory_unit_timed_out(KDPC *, void *context, void *, void *)
{
	s_unit *unit = (s_unit *)context;
	unit->flags &= ~0x100;
	if (unit->flags & 0x200)
		unit->slot->node->cancel_request(&unit->request);
	if (unit->flags & 0x400)
		unit->slot->node->cancel_request((s_request *)&unit->second_request);
}

// A command failed: resets the unit in three steps, then the command is tried again.
// @retail 0x40d027
void __fastcall memory_unit_begin_recovery(s_unit *unit, long status)
{
	s_unit_slot *slot = unit->slot;
	if (unit->flags & 0x100)
	{
		KeCancelTimer(&unit->timer);
		unit->flags &= ~0x100;
	}
	if (unit->flags & 6)
	{
		unit->transfer.done(unit, STATUS_DEVICE_NOT_CONNECTED);
		return;
	}
	unit->flags |= 0x1000;
	unit->moved = status;
	SET_STATE(&unit->request, unit->in_endpoint, 4);
	slot->node->send_request(&unit->request);
	unit->flags |= 0x300;
	start_timer(&unit->timer, -1000000, &unit->dpc);
	SET_CONTROL(&unit->request, 0, 0, 0, 0, memory_unit_recovery_step, unit, 2, 1, 0, slot->in_number, 0);
	slot->node->send_request(&unit->request);
}

// The status of a command has arrived.
// @retail 0x40d12d
void __stdcall memory_unit_status_read(s_request *request, void *context)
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
		result = usb_nt_status(request->status);
	if (unit->status.signature != 'SBSU')
		result = STATUS_UNSUCCESSFUL;
	if (unit->status.tag != unit->transfer.command.tag)
		result = STATUS_UNSUCCESSFUL;
	if (unit->status.status == 2)
		result = STATUS_UNSUCCESSFUL;
	if (unit->status.status == 1)
		result = STATUS_DATA_ERROR;
	if ((result & 0xc0000000) == 0xc0000000)
		memory_unit_begin_recovery(unit, result);
	else
		unit->transfer.done(unit, 0);
}

// Asks for the status that ends each command.
// @retail 0x40d1b1
void __fastcall memory_unit_read_status(s_unit *unit)
{
	SET_INTERRUPT(&unit->request, unit->in_endpoint, &unit->status, sizeof(unit->status), 2, 0, memory_unit_status_read, unit);
	start_timer(&unit->timer, (int64)unit->transfer.timeout * -100000, &unit->dpc);
	unit->slot->node->send_request(&unit->request);
}

// A piece is through: starts the next one. Two requests are always under way, so an error has to wait for the other one.
// @retail 0x40d23a
void __stdcall memory_unit_piece_done(s_request *request, void *context)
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
		memory_unit_begin_recovery(unit, usb_nt_status(status));
		return;
	}
	if (request->status >= 0 && !(unit->flags & 6))
	{
		if (unit->moved < unit->transfer.length)
			memory_unit_transfer_next_piece(request, unit);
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
			memory_unit_read_status(unit);
		}
		return;
	}
	if (request == &unit->request)
	{
		unit->flags &= ~0x200;
		if (unit->flags & 0x400)
		{
			unit->flags |= 0x800;
			unit->slot->node->cancel_request((s_request *)&unit->second_request);
			return;
		}
	}
	else
	{
		unit->flags &= ~0x400;
		if (unit->flags & 0x200)
		{
			unit->flags |= 0x800;
			unit->slot->node->cancel_request(&unit->request);
			return;
		}
	}
	memory_unit_begin_recovery(unit, usb_nt_status(request->status));
}

// Sends or receives the next 0x400 bytes. Bytes outside of the caller's buffer come from the shared block or go there.
// @retail 0x40d337
void __fastcall memory_unit_transfer_next_piece(s_request *request, s_unit *unit)
{
	void *endpoint;
	byte direction;
	if ((unit->transfer.direction & 3) == 1)
	{
		endpoint = unit->in_endpoint;
		direction = 2;
	}
	else
	{
		endpoint = unit->out_endpoint;
		direction = 1;
	}
	byte *buffer;
	if (unit->transfer.direction & 4)
	{
		if (unit->moved < unit->transfer.skip_head)
			buffer = g_unit_globals.block + unit->moved;
		else if (unit->moved < unit->transfer.skip_tail)
			buffer = unit->transfer.buffer - unit->transfer.skip_head + unit->moved;
		else
			buffer = g_unit_globals.block + (unit->transfer.skip_head - unit->transfer.skip_tail) + unit->moved;
	}
	else
		buffer = unit->transfer.buffer + unit->moved;
	dword length = unit->transfer.length - unit->moved;
	if (length > 0x400)
		length = 0x400;
	unit->moved += length;
	SET_INTERRUPT(request, endpoint, buffer, length, direction, 0, memory_unit_piece_done, unit);
	start_timer(&unit->timer, -1500000, &unit->dpc);
	unit->slot->node->send_request(request);
}

// The command was sent: starts the first two pieces of the data.
// @retail 0x40d3fd
void __stdcall memory_unit_command_sent(s_request *request, void *context)
{
	s_unit *unit = (s_unit *)context;
	if (request->status >= 0 && !(unit->flags & 6))
	{
		if (unit->transfer.buffer != 0)
		{
			unit->moved = 0;
			memory_unit_transfer_next_piece(&unit->request, unit);
			if (unit->moved < unit->transfer.length)
			{
				unit->flags |= 0x400;
				memory_unit_transfer_next_piece((s_request *)&unit->second_request, unit);
			}
		}
		else
			memory_unit_read_status(unit);
	}
	else
	{
		unit->flags &= ~0x200;
		memory_unit_begin_recovery(unit, usb_nt_status(request->status));
	}
}

// Sends the SCSI command in its wrapper.
// @retail 0x40d465
void __fastcall memory_unit_send_command(s_unit *unit)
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
	SET_INTERRUPT(&unit->request, unit->out_endpoint, command, 0x1f, 1, 0, memory_unit_command_sent, unit);
	unit->slot->node->send_request(&unit->request);
}

// Next step of the recovery: clears the output endpoint, resets the unit, sends the command again.
// @retail 0x40d50e
void __stdcall memory_unit_recovery_step(s_request *request, void *context)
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
		unit->transfer.done(unit, STATUS_DEVICE_NOT_CONNECTED);
		return;
	}
	if (request->status < 0)
	{
		unit->flags &= ~0x7000;
		slot->node->reset_device();
		unit->transfer.done(unit, STATUS_DEVICE_NOT_CONNECTED);
		return;
	}
	switch (step)
	{
	case 0x1000:
		unit->flags = unit->flags & ~0x1000 | 0x2000;
		SET_STATE(&unit->request, unit->out_endpoint, 4);
		slot->node->send_request(&unit->request);
		SET_CONTROL(&unit->request, 0, 0, 0, 0, memory_unit_recovery_step, unit, 2, 1, 0, slot->out_number, 0);
		break;
	case 0x2000:
		unit->flags = unit->flags & ~0x2000 | 0x4000;
		SET_CONTROL(&unit->request, 0, 0, 1, 0, memory_unit_recovery_step, unit, 0x21, 0xff, 0, slot->interface_number, 0);
		break;
	case 0x4000:
		unit->flags &= ~0x4000;
		if (unit->transfer.retries-- != 0)
			memory_unit_send_command(unit);
		else
			unit->transfer.done(unit, unit->moved);
		return;
	default:
		return;
	}
	unit->flags |= 0x300;
	start_timer(&unit->timer, -1000000, &unit->dpc);
	unit->flags |= 0x200;
	slot->node->send_request(&unit->request);
}
