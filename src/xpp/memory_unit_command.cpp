// Memory units: one SCSI command, and the recovery after an error.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

void __fastcall transfer_next_piece_40d337(s_request *request, s_unit *unit);
void __stdcall unit_recovery_step_40d50e(s_request *request, void *context);
void __stdcall unit_command_sent_40d3fd(s_request *request, void *context);
void __stdcall unit_piece_done_40d23a(s_request *request, void *context);

// Timer: cancels the transfers that are under way.
void __stdcall unit_timed_out_40cfec(KDPC *, void *context, void *, void *)
{
	s_unit *unit = (s_unit *)context;
	unit->flags &= ~0x100;
	if (unit->flags & 0x200)
		unit->slot->node->cancel_request_40b117(&unit->request);
	if (unit->flags & 0x400)
		unit->slot->node->cancel_request_40b117((s_request *)&unit->second_request);
}

// A command failed: resets the unit in three steps, then the command is tried again.
void __fastcall begin_unit_recovery_40d027(s_unit *unit, long status)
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
	slot->node->send_request_40b4df(&unit->request);
	unit->flags |= 0x300;
	start_timer(&unit->timer, -1000000, &unit->dpc);
	SET_CONTROL(&unit->request, 0, 0, 0, 0, unit_recovery_step_40d50e, unit, 2, 1, 0, slot->in_number, 0);
	slot->node->send_request_40b4df(&unit->request);
}

// The status of a command has arrived.
void __stdcall unit_status_read_40d12d(s_request *request, void *context)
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
		result = nt_status_40b1b7(request->status);
	if (unit->status.signature != 'SBSU')
		result = STATUS_UNSUCCESSFUL;
	if (unit->status.tag != unit->transfer.command.tag)
		result = STATUS_UNSUCCESSFUL;
	if (unit->status.status == 2)
		result = STATUS_UNSUCCESSFUL;
	if (unit->status.status == 1)
		result = STATUS_DATA_ERROR;
	if ((result & 0xc0000000) == 0xc0000000)
		begin_unit_recovery_40d027(unit, result);
	else
		unit->transfer.done(unit, 0);
}

// Asks for the status that ends each command.
void __fastcall read_unit_status_40d1b1(s_unit *unit)
{
	SET_INTERRUPT(&unit->request, unit->in_endpoint, &unit->status, sizeof(unit->status), 2, 0, unit_status_read_40d12d, unit);
	start_timer(&unit->timer, (int64)unit->transfer.timeout * -100000, &unit->dpc);
	unit->slot->node->send_request_40b4df(&unit->request);
}

// A piece is through: starts the next one. Two requests are always under way, so an error has to wait for the other one.
void __stdcall unit_piece_done_40d23a(s_request *request, void *context)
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
		begin_unit_recovery_40d027(unit, nt_status_40b1b7(status));
		return;
	}
	if (request->status >= 0 && !(unit->flags & 6))
	{
		if (unit->moved < unit->transfer.length)
			transfer_next_piece_40d337(request, unit);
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
			read_unit_status_40d1b1(unit);
		}
		return;
	}
	if (request == &unit->request)
	{
		unit->flags &= ~0x200;
		if (unit->flags & 0x400)
		{
			unit->flags |= 0x800;
			unit->slot->node->cancel_request_40b117((s_request *)&unit->second_request);
			return;
		}
	}
	else
	{
		unit->flags &= ~0x400;
		if (unit->flags & 0x200)
		{
			unit->flags |= 0x800;
			unit->slot->node->cancel_request_40b117(&unit->request);
			return;
		}
	}
	begin_unit_recovery_40d027(unit, nt_status_40b1b7(request->status));
}

// Sends or receives the next 0x400 bytes. Bytes outside of the caller's buffer come from the shared block or go there.
void __fastcall transfer_next_piece_40d337(s_request *request, s_unit *unit)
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
			buffer = unit_globals_480fd8.block + unit->moved;
		else if (unit->moved < unit->transfer.skip_tail)
			buffer = unit->transfer.buffer - unit->transfer.skip_head + unit->moved;
		else
			buffer = unit_globals_480fd8.block + (unit->transfer.skip_head - unit->transfer.skip_tail) + unit->moved;
	}
	else
		buffer = unit->transfer.buffer + unit->moved;
	dword length = unit->transfer.length - unit->moved;
	if (length > 0x400)
		length = 0x400;
	unit->moved += length;
	SET_INTERRUPT(request, endpoint, buffer, length, direction, 0, unit_piece_done_40d23a, unit);
	start_timer(&unit->timer, -1500000, &unit->dpc);
	unit->slot->node->send_request_40b4df(request);
}

// The command was sent: starts the first two pieces of the data.
void __stdcall unit_command_sent_40d3fd(s_request *request, void *context)
{
	s_unit *unit = (s_unit *)context;
	if (request->status >= 0 && !(unit->flags & 6))
	{
		if (unit->transfer.buffer != 0)
		{
			unit->moved = 0;
			transfer_next_piece_40d337(&unit->request, unit);
			if (unit->moved < unit->transfer.length)
			{
				unit->flags |= 0x400;
				transfer_next_piece_40d337((s_request *)&unit->second_request, unit);
			}
		}
		else
			read_unit_status_40d1b1(unit);
	}
	else
	{
		unit->flags &= ~0x200;
		begin_unit_recovery_40d027(unit, nt_status_40b1b7(request->status));
	}
}

// Sends the SCSI command in its wrapper.
void __fastcall send_unit_command_40d465(s_unit *unit)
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
	SET_INTERRUPT(&unit->request, unit->out_endpoint, command, 0x1f, 1, 0, unit_command_sent_40d3fd, unit);
	unit->slot->node->send_request_40b4df(&unit->request);
}

// Next step of the recovery: clears the output endpoint, resets the unit, sends the command again.
void __stdcall unit_recovery_step_40d50e(s_request *request, void *context)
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
		slot->node->reset_device_40c6d4();
		unit->transfer.done(unit, STATUS_DEVICE_NOT_CONNECTED);
		return;
	}
	switch (step)
	{
	case 0x1000:
		unit->flags = unit->flags & ~0x1000 | 0x2000;
		SET_STATE(&unit->request, unit->out_endpoint, 4);
		slot->node->send_request_40b4df(&unit->request);
		SET_CONTROL(&unit->request, 0, 0, 0, 0, unit_recovery_step_40d50e, unit, 2, 1, 0, slot->out_number, 0);
		break;
	case 0x2000:
		unit->flags = unit->flags & ~0x2000 | 0x4000;
		SET_CONTROL(&unit->request, 0, 0, 1, 0, unit_recovery_step_40d50e, unit, 0x21, 0xff, 0, slot->interface_number, 0);
		break;
	case 0x4000:
		unit->flags &= ~0x4000;
		if (unit->transfer.retries-- != 0)
			send_unit_command_40d465(unit);
		else
			unit->transfer.done(unit, unit->moved);
		return;
	default:
		return;
	}
	unit->flags |= 0x300;
	start_timer(&unit->timer, -1000000, &unit->dpc);
	unit->flags |= 0x200;
	slot->node->send_request_40b4df(&unit->request);
}
