// Memory units: one SCSI command, and the recovery after an error (USB mass storage, "bulk only"). Begin with memory_unit_send_command,
// which sends unit->transfer. Then the callbacks follow each other:
//   memory_unit_command_sent   starts the data, two pieces at a time
//   memory_unit_piece_done     starts the next piece, once for each
//   memory_unit_status_read    checks the status that ends each command, and calls transfer.done
// After an error memory_unit_begin_recovery puts the endpoints and the unit back into order, and memory_unit_recovery_step sends the
// command again or gives up. If the unit was taken out, transfer.done gets STATUS_DEVICE_NOT_CONNECTED. transfer.done is called once in
// each case.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

void __fastcall memory_unit_transfer_next_piece(s_request *request, s_unit *unit);
void __stdcall memory_unit_recovery_step(s_request *request, void *context);
void __stdcall memory_unit_command_sent(s_request *request, void *context);
void __stdcall memory_unit_piece_done(s_request *request, void *context);

#define COMMAND_TIME MILLISECONDS(80)   // what the unit has for the command,
#define PIECE_TIME MILLISECONDS(150)    // for the data, after the last piece was started,
#define RECOVERY_TIME MILLISECONDS(100) // and for a step of the recovery. For the status it has transfer.timeout_10ms

#define PIECE_SIZE 0x400

#define COMMAND_SIGNATURE 'CBSU'        // "USBC" in memory
#define STATUS_SIGNATURE 'SBSU'
#define MASS_STORAGE_RESET 0xff         // request of the class: puts the unit back into order

// Stops the timer, if it runs.
__forceinline void stop_timer(s_unit *unit)
{
	if (unit->flags & UNIT_TIMER_RUNS)
	{
		KeCancelTimer(&unit->timer);
		unit->flags &= ~UNIT_TIMER_RUNS;
	}
}

// Timer: cancels the transfers that are under way. Their callbacks then see an error, and the recovery begins.
// @retail 0x40cfec
void __stdcall memory_unit_timed_out(KDPC *, void *context, void *, void *)
{
	s_unit *unit = (s_unit *)context;
	unit->flags &= ~UNIT_TIMER_RUNS;
	if (unit->flags & UNIT_REQUEST_1_RUNS)
		unit->slot->node->cancel_request(&unit->request);
	if (unit->flags & UNIT_REQUEST_2_RUNS)
		unit->slot->node->cancel_request((s_request *)&unit->second_request);
}

// A command failed with `status`: begins the recovery by clearing the halt of the input endpoint; memory_unit_recovery_step goes on. If the
// unit was taken out, the command ends here.
// @retail 0x40d027
void __fastcall memory_unit_begin_recovery(s_unit *unit, long status)
{
	s_unit_slot *slot = unit->slot;
	stop_timer(unit);
	if (unit->flags & UNIT_GONE)
	{
		unit->transfer.done(unit, STATUS_DEVICE_NOT_CONNECTED);
		return;
	}
	unit->flags |= UNIT_CLEARS_IN;
	unit->moved = status;             // kept for the case that all tries fail
	SET_STATE(&unit->request, unit->in_endpoint, ENDPOINT_STATE_DATA0);
	slot->node->send_request(&unit->request);
	unit->flags |= UNIT_TIMER_RUNS | UNIT_REQUEST_1_RUNS;
	start_timer(&unit->timer, -RECOVERY_TIME, &unit->dpc);
	SET_CONTROL(&unit->request, 0, 0, 0, 0, memory_unit_recovery_step, unit, SETUP_ENDPOINT, CLEAR_FEATURE, FEATURE_ENDPOINT_HALT, slot->in_number, 0);
	slot->node->send_request(&unit->request);
}

// The status of a command has arrived, or has failed to. It must have the right signature and the tag of the command and say that all is
// well; then the command ends with 0, otherwise the recovery begins. A command that the unit itself has failed counts as
// STATUS_DATA_ERROR.
// @retail 0x40d12d
void __stdcall memory_unit_status_read(s_request *request, void *context)
{
	s_unit *unit = (s_unit *)context;
	long result = 0;
	stop_timer(unit);
	unit->flags &= ~UNIT_REQUEST_1_RUNS;
	if (request->status < 0)
		result = usb_nt_status(request->status);
	if (unit->status.signature != STATUS_SIGNATURE)
		result = STATUS_UNSUCCESSFUL;
	if (unit->status.tag != unit->transfer.command.tag)
		result = STATUS_UNSUCCESSFUL;
	if (unit->status.status == COMMAND_OUT_OF_STEP)
		result = STATUS_UNSUCCESSFUL;
	if (unit->status.status == COMMAND_FAILED)
		result = STATUS_DATA_ERROR;
	if (IS_ERROR(result))
		memory_unit_begin_recovery(unit, result);
	else
		unit->transfer.done(unit, 0);
}

// Asks for the status that ends each command. The unit has the time that the command allows: until then it may still be at work.
// @retail 0x40d1b1
void __fastcall memory_unit_read_status(s_unit *unit)
{
	SET_TRANSFER(&unit->request, unit->in_endpoint, &unit->status, sizeof(unit->status), DIRECTION_IN, 0, memory_unit_status_read, unit);
	start_timer(&unit->timer, (int64)unit->transfer.timeout_10ms * -MILLISECONDS(10), &unit->dpc);
	unit->slot->node->send_request(&unit->request);
}

// A piece is through: starts the next one with the same request, or asks for the status when all pieces are through. As two requests may
// be under way, an error has to wait for the other one: that is cancelled, and when it comes here as well, the recovery begins.
// @retail 0x40d23a
void __stdcall memory_unit_piece_done(s_request *request, void *context)
{
	s_unit *unit = (s_unit *)context;
	if (unit->flags & UNIT_ERROR_WAITS)
	{
		// this is the other one; the status of the one that failed first counts
		long status;
		unit->flags &= ~UNIT_ERROR_WAITS;
		if (request == &unit->request)
			status = unit->second_request.status;
		else
			status = unit->request.status;
		unit->flags &= ~(UNIT_REQUEST_1_RUNS | UNIT_REQUEST_2_RUNS);
		memory_unit_begin_recovery(unit, usb_nt_status(status));
		return;
	}
	if (request->status >= 0 && !(unit->flags & UNIT_GONE))
	{
		if (unit->moved < unit->transfer.length)
			memory_unit_transfer_next_piece(request, unit);
		else
		{
			if (request == &unit->request)
			{
				unit->flags &= ~UNIT_REQUEST_1_RUNS;
				if (unit->flags & UNIT_REQUEST_2_RUNS)
					return;
			}
			else
			{
				unit->flags &= ~UNIT_REQUEST_2_RUNS;
				if (unit->flags & UNIT_REQUEST_1_RUNS)
					return;
			}
			unit->flags |= UNIT_REQUEST_1_RUNS;
			memory_unit_read_status(unit);
		}
		return;
	}
	if (request == &unit->request)
	{
		unit->flags &= ~UNIT_REQUEST_1_RUNS;
		if (unit->flags & UNIT_REQUEST_2_RUNS)
		{
			unit->flags |= UNIT_ERROR_WAITS;
			unit->slot->node->cancel_request((s_request *)&unit->second_request);
			return;
		}
	}
	else
	{
		unit->flags &= ~UNIT_REQUEST_2_RUNS;
		if (unit->flags & UNIT_REQUEST_1_RUNS)
		{
			unit->flags |= UNIT_ERROR_WAITS;
			unit->slot->node->cancel_request(&unit->request);
			return;
		}
	}
	memory_unit_begin_recovery(unit, usb_nt_status(request->status));
}

// Sends or receives the next piece, at most PIECE_SIZE bytes. With UNIT_SHARED_ENDS the bytes outside of the caller's buffer come from the
// shared block or go there. (The borders lie between pieces: no piece is part this and part that.)
// @retail 0x40d337
void __fastcall memory_unit_transfer_next_piece(s_request *request, s_unit *unit)
{
	void *endpoint;
	byte direction;
	if ((unit->transfer.direction & UNIT_DIRECTION_MASK) == UNIT_DIRECTION_IN)
	{
		endpoint = unit->in_endpoint;
		direction = DIRECTION_IN;
	}
	else
	{
		endpoint = unit->out_endpoint;
		direction = DIRECTION_OUT;
	}
	byte *buffer;
	if (unit->transfer.direction & UNIT_SHARED_ENDS)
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
	if (length > PIECE_SIZE)
		length = PIECE_SIZE;
	unit->moved += length;
	SET_TRANSFER(request, endpoint, buffer, length, direction, 0, memory_unit_piece_done, unit);
	start_timer(&unit->timer, -PIECE_TIME, &unit->dpc);
	unit->slot->node->send_request(request);
}

// The command was sent: starts the first piece of the data, and the second one if there is more. A command without data goes on with the
// status at once. If the command could not be sent, the recovery begins.
// @retail 0x40d3fd
void __stdcall memory_unit_command_sent(s_request *request, void *context)
{
	s_unit *unit = (s_unit *)context;
	if (request->status >= 0 && !(unit->flags & UNIT_GONE))
	{
		if (unit->transfer.buffer != 0)
		{
			unit->moved = 0;
			memory_unit_transfer_next_piece(&unit->request, unit);
			if (unit->moved < unit->transfer.length)
			{
				unit->flags |= UNIT_REQUEST_2_RUNS;
				memory_unit_transfer_next_piece((s_request *)&unit->second_request, unit);
			}
		}
		else
			memory_unit_read_status(unit);
	}
	else
	{
		unit->flags &= ~UNIT_REQUEST_1_RUNS;
		memory_unit_begin_recovery(unit, usb_nt_status(request->status));
	}
}

// Sends the SCSI command of unit->transfer in its wrapper. The end comes through transfer.done, after a success, when the recovery gives
// up, or when the unit is gone.
// @retail 0x40d465
void __fastcall memory_unit_send_command(s_unit *unit)
{
	s_command *command = &unit->transfer.command;
	command->signature = COMMAND_SIGNATURE;
	command->tag = (dword)unit->irp;
	command->length = unit->transfer.length;
	command->flags = unit->transfer.direction << 7;       // bit 0, the data goes to the console, becomes bit 7
	command->lun = 0;
	command->size = SCSI_COMMAND_SIZE;
	unit->flags |= UNIT_TIMER_RUNS;
	start_timer(&unit->timer, -COMMAND_TIME, &unit->dpc);
	unit->flags |= UNIT_REQUEST_1_RUNS;
	SET_TRANSFER(&unit->request, unit->out_endpoint, command, sizeof(*command), DIRECTION_OUT, 0, memory_unit_command_sent, unit);
	unit->slot->node->send_request(&unit->request);
}

// A step of the recovery is through; the next one: clears the output endpoint, resets the unit, sends the command again. When no tries are
// left, the command ends with the error that began the recovery. If a step fails, the device is reset as a whole, and the command ends with
// STATUS_DEVICE_NOT_CONNECTED.
// @retail 0x40d50e
void __stdcall memory_unit_recovery_step(s_request *request, void *context)
{
	s_unit *unit = (s_unit *)context;
	s_unit_slot *slot = unit->slot;
	dword step = unit->flags & UNIT_RECOVERY;
	unit->flags &= ~UNIT_REQUEST_1_RUNS;
	stop_timer(unit);
	if (unit->flags & UNIT_GONE)
	{
		unit->transfer.done(unit, STATUS_DEVICE_NOT_CONNECTED);
		return;
	}
	if (request->status < 0)
	{
		unit->flags &= ~UNIT_RECOVERY;
		slot->node->reset_device();
		unit->transfer.done(unit, STATUS_DEVICE_NOT_CONNECTED);
		return;
	}
	switch (step)
	{
	case UNIT_CLEARS_IN:
		unit->flags = unit->flags & ~UNIT_CLEARS_IN | UNIT_CLEARS_OUT;
		SET_STATE(&unit->request, unit->out_endpoint, ENDPOINT_STATE_DATA0);
		slot->node->send_request(&unit->request);
		SET_CONTROL(&unit->request, 0, 0, 0, 0, memory_unit_recovery_step, unit, SETUP_ENDPOINT, CLEAR_FEATURE, FEATURE_ENDPOINT_HALT, slot->out_number, 0);
		break;
	case UNIT_CLEARS_OUT:
		unit->flags = unit->flags & ~UNIT_CLEARS_OUT | UNIT_RESETS;
		SET_CONTROL(&unit->request, 0, 0, DIRECTION_OUT, 0, memory_unit_recovery_step, unit,
			SETUP_CLASS | SETUP_INTERFACE, MASS_STORAGE_RESET, 0, slot->interface_number, 0);
		break;
	case UNIT_RESETS:
		unit->flags &= ~UNIT_RESETS;
		if (unit->transfer.retries-- != 0)
			memory_unit_send_command(unit);
		else
			unit->transfer.done(unit, unit->moved);
		return;
	default:
		return;
	}
	unit->flags |= UNIT_TIMER_RUNS | UNIT_REQUEST_1_RUNS;
	start_timer(&unit->timer, -RECOVERY_TIME, &unit->dpc);
	unit->flags |= UNIT_REQUEST_1_RUNS;
	slot->node->send_request(&unit->request);
}
