// Memory units: one SCSI command, and the recovery after an error. The command goes through USB in a wrapper, its data follows,
// and an answer ends it (USB mass storage, "bulk only"). Begin with memory_unit_send_command, which sends unit->transfer. Then
// the callbacks follow each other:
//   memory_unit_command_sent   starts the data, two pieces at a time
//   memory_unit_piece_done     starts the next piece each time one is done
//   memory_unit_status_read    checks the answer and calls transfer.done
// After an error memory_unit_begin_recovery begins to clear the endpoints. memory_unit_recovery_step goes on with that, resets
// the memory unit and sends the command again, or gives up. For each command transfer.done is called exactly once. It gets
// STATUS_DEVICE_NOT_CONNECTED if the memory unit was taken out, unless the answer with a success has come anyway.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

void __fastcall memory_unit_transfer_next_piece(s_request *request, s_unit *unit);
void __stdcall memory_unit_recovery_step(s_request *request, void *context);
void __stdcall memory_unit_command_sent(s_request *request, void *context);
void __stdcall memory_unit_piece_done(s_request *request, void *context);

// How long the memory unit may take. For the answer to a command the time is transfer.timeout_10ms.
#define k_command_time MILLISECONDS(80)   // for the command itself
#define k_piece_time MILLISECONDS(150)    // for the data, counted from the start of the last piece
#define k_recovery_time MILLISECONDS(100) // for a step of the recovery

#define k_piece_size 0x400                // bytes

#define k_command_signature 'CBSU'        // "USBC" in memory
#define k_status_signature 'SBSU'         // "USBS"
#define k_mass_storage_reset 0xff         // request of the class (USB mass storage): makes the memory unit ready for the next command

// Stops the timer of the memory unit, if it runs.
__forceinline void stop_timer(s_unit *unit)
{
	if (unit->flags & k_unit_timer_runs)
	{
		KeCancelTimer(&unit->timer);
		unit->flags &= ~k_unit_timer_runs;
	}
}

// Cancels the requests that are under way when the timer has run out. Their callbacks then see an error: after a command the
// recovery begins, and a recovery ends with the reset of the device, unless that is gone already.
// @retail 0x40cfec
extern "C" void __stdcall memory_unit_timed_out(KDPC *, void *context, void *, void *)
{
	s_unit *unit = (s_unit *)context;
	unit->flags &= ~k_unit_timer_runs;
	if (unit->flags & k_unit_request_1_runs)
		unit->socket->node->cancel_request(&unit->request);
	if (unit->flags & k_unit_request_2_runs)
		unit->socket->node->cancel_request((s_request *)&unit->second_request);
}

// Notes that the first request runs, now for the recovery, and starts the timer that cancels it after k_recovery_time.
__forceinline void start_recovery_timer(s_unit *unit)
{
	unit->flags |= k_unit_timer_runs | k_unit_request_1_runs;
	start_timer(&unit->timer, -k_recovery_time, &unit->dpc);
}

// Begins the recovery after a command has failed with `status`: clears the halt of the input endpoint, on our side and in the
// device. memory_unit_recovery_step goes on. If the memory unit was taken out, the command ends here instead.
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
	unit->recovery_error = status;        // the result of the command if this was the last try
	SET_STATE(&unit->request, unit->in_endpoint, k_endpoint_state_data0);
	socket->node->send_request(&unit->request);
	start_recovery_timer(unit);
	SET_CONTROL_NO_DATA(&unit->request, memory_unit_recovery_step, unit, k_setup_endpoint, k_clear_feature, k_feature_endpoint_halt,
		socket->in_endpoint_address);
	socket->node->send_request(&unit->request);
}

// Checks the answer to a command. The command ends with 0 if the request has succeeded, the answer has the right signature and
// the tag of the command, and its status is neither k_command_failed nor k_command_out_of_step. Otherwise the recovery begins.
// Its error is STATUS_DATA_ERROR after k_command_failed, whatever else is wrong.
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

// Asks for the answer that ends each command. The memory unit may take as long as transfer.timeout_10ms says, because it may
// still be at work.
// @retail 0x40d1b1
void __fastcall memory_unit_read_status(s_unit *unit)
{
	SET_TRANSFER(&unit->request, unit->in_endpoint, &unit->status, sizeof(unit->status), k_direction_in, k_all_or_error,
		memory_unit_status_read, unit);
	start_timer(&unit->timer, (int64)unit->transfer.timeout_10ms * -MILLISECONDS(10), &unit->dpc);
	unit->socket->node->send_request(&unit->request);
}

// Goes on when a piece of the data is done (callback): starts the next piece with the request that is free now. Two requests can be
// under way at a time; when no piece is left, the one that ends last asks for the answer to the command. If one fails while the
// other is under way, the other one is canceled and k_unit_error_waits is set. This is then called again for the canceled request,
// and only now the recovery begins, with the error of the one that has failed first.
// @retail 0x40d23a
void __stdcall memory_unit_piece_done(s_request *request, void *context)
{
	s_unit *unit = (s_unit *)context;
	if (unit->flags & k_unit_error_waits)
	{
		// this is the one that was canceled; the status of the other one, which has failed before, counts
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
		if (unit->bytes_started < unit->transfer.length)
			memory_unit_transfer_next_piece(request, unit);
		else
		{
			// no piece is left to be started; if the other request is still under way, its callback goes on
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

// Starts to send or to receive the next piece of a command's data, at most k_piece_size bytes. With k_unit_shared_ends some
// pieces lie in the shared block and not in the caller's buffer. No piece lies in both, because the borders are at whole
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
		// The shared block has the data that comes before that of the caller and, directly after it, the data that comes after.
		if (unit->bytes_started < unit->transfer.buffer_from)
			buffer = g_unit_globals.block + unit->bytes_started;
		else if (unit->bytes_started < unit->transfer.buffer_to)
			buffer = unit->transfer.buffer - unit->transfer.buffer_from + unit->bytes_started;
		else
			buffer = g_unit_globals.block - (unit->transfer.buffer_to - unit->transfer.buffer_from) + unit->bytes_started;
	}
	else
		buffer = unit->transfer.buffer + unit->bytes_started;
	dword length = unit->transfer.length - unit->bytes_started;
	if (length > k_piece_size)
		length = k_piece_size;
	unit->bytes_started += length;
	SET_TRANSFER(request, endpoint, buffer, length, direction, k_all_or_error, memory_unit_piece_done, unit);
	start_timer(&unit->timer, -k_piece_time, &unit->dpc);
	unit->socket->node->send_request(request);
}

// Starts the first piece of the data after the command was sent, and the second one if there is more. For a command without data
// it asks for the answer at once. If the command could not be sent, the recovery begins.
// @retail 0x40d3fd
void __stdcall memory_unit_command_sent(s_request *request, void *context)
{
	s_unit *unit = (s_unit *)context;
	if (request->status >= 0 && !(unit->flags & k_unit_gone))
	{
		if (unit->transfer.buffer != 0)
		{
			unit->bytes_started = 0;
			memory_unit_transfer_next_piece(&unit->request, unit);
			if (unit->bytes_started < unit->transfer.length)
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

// Sends the SCSI command of unit->transfer in its wrapper. transfer.done is called at the end: after a success, when the
// recovery gives up, or when the memory unit was taken out.
// @retail 0x40d465
void __fastcall memory_unit_send_command(s_unit *unit)
{
	s_command *command = &unit->transfer.command;
	command->signature = k_command_signature;
	command->tag = SHORT_ADDRESS(unit->irp);
	command->length = unit->transfer.length;
	command->flags = unit->transfer.direction << 7;       // bit 0, the data goes to the console, becomes bit 7
	command->lun = 0;
	command->size = k_scsi_command_size;
	unit->flags |= k_unit_timer_runs;
	start_timer(&unit->timer, -k_command_time, &unit->dpc);
	unit->flags |= k_unit_request_1_runs;
	SET_TRANSFER(&unit->request, unit->out_endpoint, command, sizeof(*command), k_direction_out, k_all_or_error,
		memory_unit_command_sent, unit);
	unit->socket->node->send_request(&unit->request);
}

// Does the next step of the recovery: clears the halt of the output endpoint, then resets the memory unit, then sends the
// command again. If no try is left, the command ends with the error that began this recovery. If the memory unit was taken out,
// or if a step has failed, the command ends with STATUS_DEVICE_NOT_CONNECTED; after a failed step the whole device is also
// reset, as if it had been taken out and put back in.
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
		SET_CONTROL_NO_DATA(&unit->request, memory_unit_recovery_step, unit, k_setup_endpoint, k_clear_feature, k_feature_endpoint_halt,
			socket->out_endpoint_address);
		break;
	case k_unit_clears_out:
		unit->flags = unit->flags & ~k_unit_clears_out | k_unit_resets;
		SET_CONTROL(&unit->request, 0, 0, k_direction_out, k_all_or_error, memory_unit_recovery_step, unit,
			k_setup_class | k_setup_interface, k_mass_storage_reset, 0, socket->interface_number, 0);
		break;
	case k_unit_resets:
		unit->flags &= ~k_unit_resets;
		if (unit->transfer.retries-- != 0)
			memory_unit_send_command(unit);
		else
			unit->transfer.done(unit, unit->recovery_error);
		return;
	default:
		return;
	}
	start_recovery_timer(unit);
	unit->flags |= k_unit_request_1_runs;    // start_recovery_timer has set it already
	socket->node->send_request(&unit->request);
}
