// Memory units: one SCSI command, and the recovery after an error. The command goes through USB in a wrapper, its data follow,
// and an answer ends it (USB mass storage, "bulk only"). Begin with memory_unit_send_command, which sends unit->transfer. Then
// the callbacks follow each other:
//   memory_unit_command_sent   starts the data, two pieces at a time
//   memory_unit_piece_done     starts the next piece, once for each
//   memory_unit_status_read    checks the answer and calls transfer.done
// After an error memory_unit_begin_recovery puts the endpoints and the memory unit back into order, and
// memory_unit_recovery_step sends the command again or gives up. transfer.done is called exactly once in each case; it gets
// STATUS_DEVICE_NOT_CONNECTED if the memory unit was taken out.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

void __fastcall memory_unit_transfer_next_piece(s_request *request, s_unit *unit);
void __stdcall memory_unit_recovery_step(s_request *request, void *context);
void __stdcall memory_unit_command_sent(s_request *request, void *context);
void __stdcall memory_unit_piece_done(s_request *request, void *context);

#define k_command_time MILLISECONDS(80)   // what the memory unit has for the command,
#define k_piece_time MILLISECONDS(150)    // for the data, counted from the start of the last piece,
#define k_recovery_time MILLISECONDS(100) // and for a step of the recovery. For the answer it has transfer.timeout_10ms

#define k_piece_size 0x400                // bytes

#define k_command_signature 'CBSU'        // "USBC" in memory
#define k_status_signature 'SBSU'         // "USBS"
#define k_mass_storage_reset 0xff         // request of the class (USB mass storage): makes the memory unit ready for the next command

// Stops the timer of the command, if it runs.
__forceinline void stop_timer(s_unit *unit)
{
	if (unit->flags & k_unit_timer_runs)
	{
		KeCancelTimer(&unit->timer);
		unit->flags &= ~k_unit_timer_runs;
	}
}

// Cancels the requests that are under way when the timer has run out. Their callbacks see an error then: a command goes on with
// the recovery, and a recovery ends with the reset of the device.
// @retail 0x40cfec
void __stdcall memory_unit_timed_out(KDPC *, void *context, void *, void *)
{
	s_unit *unit = (s_unit *)context;
	unit->flags &= ~k_unit_timer_runs;
	if (unit->flags & k_unit_request_1_runs)
		unit->socket->node->cancel_request(&unit->request);
	if (unit->flags & k_unit_request_2_runs)
		unit->socket->node->cancel_request((s_request *)&unit->second_request);
}

// Begins the recovery after a command that has failed with `status`: clears the halt of the input endpoint, on our side and in
// the device. memory_unit_recovery_step goes on. If the memory unit was taken out, the command ends here.
// @retail 0x40d027
void __fastcall memory_unit_begin_recovery(s_unit *unit, long status)
{
	s_unit_socket *socket = unit->socket;
	stop_timer(unit);
	if (unit->flags & k_unit_gone)
	{
		unit->transfer.done(unit, STATUS_DEVICE_NOT_CONNECTED);
		return;
	}
	unit->flags |= k_unit_clears_in;
	unit->first_error = status;           // for the case that all tries fail
	SET_STATE(&unit->request, unit->in_endpoint, k_endpoint_state_data0);
	socket->node->send_request(&unit->request);
	unit->flags |= k_unit_timer_runs | k_unit_request_1_runs;
	start_timer(&unit->timer, -k_recovery_time, &unit->dpc);
	SET_CONTROL_NO_DATA(&unit->request, memory_unit_recovery_step, unit, k_setup_endpoint, k_clear_feature, k_feature_endpoint_halt, socket->in_endpoint_address);
	socket->node->send_request(&unit->request);
}

// Checks the answer to a command. If the request went well, the answer has the right signature and the tag of the command, and
// its status is neither of the two errors, the command ends with 0. Otherwise the recovery begins, with STATUS_DATA_ERROR if
// the memory unit says that the command has failed, whatever else is wrong.
// @retail 0x40d12d
void __stdcall memory_unit_status_read(s_request *request, void *context)
{
	s_unit *unit = (s_unit *)context;
	long result = 0;
	stop_timer(unit);
	unit->flags &= ~k_unit_request_1_runs;
	if (request->status < 0)
		result = usb_nt_status(request->status);
	if (unit->status.signature != k_status_signature)
		result = STATUS_UNSUCCESSFUL;
	if (unit->status.tag != unit->transfer.command.tag)
		result = STATUS_UNSUCCESSFUL;
	if (unit->status.status == k_command_out_of_step)
		result = STATUS_UNSUCCESSFUL;
	if (unit->status.status == k_command_failed)
		result = STATUS_DATA_ERROR;
	if (IS_ERROR(result))
		memory_unit_begin_recovery(unit, result);
	else
		unit->transfer.done(unit, 0);
}

// Asks for the answer that ends each command. The memory unit has transfer.timeout_10ms for that, because it may still be at
// work.
// @retail 0x40d1b1
void __fastcall memory_unit_read_status(s_unit *unit)
{
	SET_TRANSFER(&unit->request, unit->in_endpoint, &unit->status, sizeof(unit->status), k_direction_in, 0, memory_unit_status_read, unit);
	start_timer(&unit->timer, (int64)unit->transfer.timeout_10ms * -MILLISECONDS(10), &unit->dpc);
	unit->socket->node->send_request(&unit->request);
}

// Starts the next piece of the data with the request that is free now, or asks for the answer when all pieces are through. Two
// requests may be under way, so after an error the other one is cancelled, and the recovery begins only when that has ended,
// too, with the error of the first one.
// @retail 0x40d23a
void __stdcall memory_unit_piece_done(s_request *request, void *context)
{
	s_unit *unit = (s_unit *)context;
	if (unit->flags & k_unit_error_waits)
	{
		// this is the other one, which was cancelled; the status of the first one counts
		long status;
		unit->flags &= ~k_unit_error_waits;
		if (request == &unit->request)
			status = unit->second_request.status;
		else
			status = unit->request.status;
		unit->flags &= ~(k_unit_request_1_runs | k_unit_request_2_runs);
		memory_unit_begin_recovery(unit, usb_nt_status(status));
		return;
	}
	if (request->status >= 0 && !(unit->flags & k_unit_gone))
	{
		if (unit->moved < unit->transfer.length)
			memory_unit_transfer_next_piece(request, unit);
		else
		{
			// no piece is left to be started; if the other request is still under way, it goes on
			if (request == &unit->request)
			{
				unit->flags &= ~k_unit_request_1_runs;
				if (unit->flags & k_unit_request_2_runs)
					return;
			}
			else
			{
				unit->flags &= ~k_unit_request_2_runs;
				if (unit->flags & k_unit_request_1_runs)
					return;
			}
			unit->flags |= k_unit_request_1_runs;
			memory_unit_read_status(unit);
		}
		return;
	}
	// an error
	if (request == &unit->request)
	{
		unit->flags &= ~k_unit_request_1_runs;
		if (unit->flags & k_unit_request_2_runs)
		{
			unit->flags |= k_unit_error_waits;
			unit->socket->node->cancel_request((s_request *)&unit->second_request);
			return;
		}
	}
	else
	{
		unit->flags &= ~k_unit_request_2_runs;
		if (unit->flags & k_unit_request_1_runs)
		{
			unit->flags |= k_unit_error_waits;
			unit->socket->node->cancel_request(&unit->request);
			return;
		}
	}
	memory_unit_begin_recovery(unit, usb_nt_status(request->status));
}

// Sends or receives the next piece of a command's data, at most k_piece_size bytes. With k_unit_shared_ends some pieces lie in
// the shared block and not in the caller's buffer. No piece is part this and part that, because the borders are at whole
// sectors.
// @retail 0x40d337
void __fastcall memory_unit_transfer_next_piece(s_request *request, s_unit *unit)
{
	void *endpoint;
	byte direction;
	if ((unit->transfer.direction & k_unit_direction_mask) == k_unit_direction_in)
	{
		endpoint = unit->in_endpoint;
		direction = k_direction_in;
	}
	else
	{
		endpoint = unit->out_endpoint;
		direction = k_direction_out;
	}
	byte *buffer;
	if (unit->transfer.direction & k_unit_shared_ends)
	{
		// The shared block has what comes before the caller's data and, directly behind that, what comes after it.
		if (unit->moved < unit->transfer.buffer_from)
			buffer = g_unit_globals.block + unit->moved;
		else if (unit->moved < unit->transfer.buffer_to)
			buffer = unit->transfer.buffer - unit->transfer.buffer_from + unit->moved;
		else
			buffer = g_unit_globals.block + (unit->transfer.buffer_from - unit->transfer.buffer_to) + unit->moved;
	}
	else
		buffer = unit->transfer.buffer + unit->moved;
	dword length = unit->transfer.length - unit->moved;
	if (length > k_piece_size)
		length = k_piece_size;
	unit->moved += length;
	SET_TRANSFER(request, endpoint, buffer, length, direction, 0, memory_unit_piece_done, unit);
	start_timer(&unit->timer, -k_piece_time, &unit->dpc);
	unit->socket->node->send_request(request);
}

// Starts the first piece of the data after the command was sent, and a second one if there is more. Without data it asks for
// the answer at once. If the command could not be sent, the recovery begins.
// @retail 0x40d3fd
void __stdcall memory_unit_command_sent(s_request *request, void *context)
{
	s_unit *unit = (s_unit *)context;
	if (request->status >= 0 && !(unit->flags & k_unit_gone))
	{
		if (unit->transfer.buffer != 0)
		{
			unit->moved = 0;
			memory_unit_transfer_next_piece(&unit->request, unit);
			if (unit->moved < unit->transfer.length)
			{
				unit->flags |= k_unit_request_2_runs;
				memory_unit_transfer_next_piece((s_request *)&unit->second_request, unit);
			}
		}
		else
			memory_unit_read_status(unit);
	}
	else
	{
		unit->flags &= ~k_unit_request_1_runs;
		memory_unit_begin_recovery(unit, usb_nt_status(request->status));
	}
}

// Sends the SCSI command of unit->transfer in its wrapper. transfer.done hears of the end: after a success, when the recovery
// gives up, or when the memory unit was taken out.
// @retail 0x40d465
void __fastcall memory_unit_send_command(s_unit *unit)
{
	s_command *command = &unit->transfer.command;
	command->signature = k_command_signature;
	command->tag = (dword)unit->irp;
	command->length = unit->transfer.length;
	command->flags = unit->transfer.direction << 7;       // bit 0, the data goes to the console, becomes bit 7
	command->lun = 0;
	command->size = k_scsi_command_size;
	unit->flags |= k_unit_timer_runs;
	start_timer(&unit->timer, -k_command_time, &unit->dpc);
	unit->flags |= k_unit_request_1_runs;
	SET_TRANSFER(&unit->request, unit->out_endpoint, command, sizeof(*command), k_direction_out, 0, memory_unit_command_sent, unit);
	unit->socket->node->send_request(&unit->request);
}

// Does the next step of the recovery: clears the halt of the output endpoint, then resets the memory unit, then sends the
// command again. If it may not be sent again, it ends with the error that began the recovery. If a step has failed, the whole
// device is reset as if it was taken out and put in again, and the command ends with STATUS_DEVICE_NOT_CONNECTED.
// @retail 0x40d50e
void __stdcall memory_unit_recovery_step(s_request *request, void *context)
{
	s_unit *unit = (s_unit *)context;
	s_unit_socket *socket = unit->socket;
	dword step = unit->flags & k_unit_recovery;
	unit->flags &= ~k_unit_request_1_runs;
	stop_timer(unit);
	if (unit->flags & k_unit_gone)
	{
		unit->transfer.done(unit, STATUS_DEVICE_NOT_CONNECTED);
		return;
	}
	if (request->status < 0)
	{
		unit->flags &= ~k_unit_recovery;
		socket->node->reset_device();
		unit->transfer.done(unit, STATUS_DEVICE_NOT_CONNECTED);
		return;
	}
	switch (step)
	{
	case k_unit_clears_in:
		unit->flags = unit->flags & ~k_unit_clears_in | k_unit_clears_out;
		SET_STATE(&unit->request, unit->out_endpoint, k_endpoint_state_data0);
		socket->node->send_request(&unit->request);
		SET_CONTROL_NO_DATA(&unit->request, memory_unit_recovery_step, unit, k_setup_endpoint, k_clear_feature, k_feature_endpoint_halt, socket->out_endpoint_address);
		break;
	case k_unit_clears_out:
		unit->flags = unit->flags & ~k_unit_clears_out | k_unit_resets;
		SET_CONTROL(&unit->request, 0, 0, k_direction_out, 0, memory_unit_recovery_step, unit,
			k_setup_class | k_setup_interface, k_mass_storage_reset, 0, socket->interface_number, 0);
		break;
	case k_unit_resets:
		unit->flags &= ~k_unit_resets;
		if (unit->transfer.retries-- != 0)
			memory_unit_send_command(unit);
		else
			unit->transfer.done(unit, unit->first_error);
		return;
	default:
		return;
	}
	unit->flags |= k_unit_timer_runs | k_unit_request_1_runs;
	start_timer(&unit->timer, -k_recovery_time, &unit->dpc);
	unit->flags |= k_unit_request_1_runs;    // once more, which changes nothing; the bytes ask for it
	socket->node->send_request(&unit->request);
}
