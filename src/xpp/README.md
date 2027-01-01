# xpp: gamepads, memory units, headsets

This library reads the gamepads, and drives the memory units, the headsets and what is plugged in between, the hubs. All of it speaks USB,
so the library has a USB driver from the chip up to the single devices. The game (*the title* in the comments) starts it with `XInitDevices`
(4098c0), asks what was plugged in with `XGetDeviceChanges` (4098c5), opens a gamepad with `XInputOpen` (409932) and reads it with
`XInputGetState` (409b6c). The kernel uses the memory units as disks, and the [voice library](../xvoice/README.md) uses the headsets.

## Start here

1. The head of [xpp_lib.h](../../include/xpp_lib.h) explains USB in a few words, and the way of a request.
2. `input_report_done` ([input_polling.cpp](input_polling.cpp)) takes what a gamepad sends.
3. `c_node::send_request` ([usb_nodes.cpp](usb_nodes.cpp)) submits requests. To cancel one, drivers call `c_node::cancel_request`.

## How it works

In USB the console asks and the devices answer. A gamepad cannot say "a button was pressed" by itself: it is asked again and again.

**A gamepad is plugged in and removed.**

1. The chip notices it at one of its ports, which `ohci_root_hub_changed` ([ohci_ports.cpp](ohci_ports.cpp)) finds. What sits there is a hub: each gamepad has
   one inside. Its driver ([usb_hub.cpp](usb_hub.cpp)) finds the gamepad itself at the first port. So steps 2 and 3 are done twice.
2. `c_node::device_connected` ([usb_nodes.cpp](usb_nodes.cpp)) makes a *node*, the record of a device. Each new device starts at address
   0, so [usb_enumeration.cpp](usb_enumeration.cpp) handles one at a time. After at least 100 ms it resets the port and reads the control
   packet size. `usb_take_address` returns the lowest free address from 1 to 127, or 0 if none is free. The device gets that address.
3. `usb_find_driver` ([usb_nodes.cpp](usb_nodes.cpp)) picks a driver. For a gamepad, `input_attach` ([input_polling.cpp](input_polling.cpp))
   asks what kind of input device it is. If no driver accepts the device, `c_node::attach_done` disables the port. On a composite
   device it drops each refused interface and disables the port only if none remain.
4. `XGetDeviceChanges` reports the gamepad by *slot*. The port determines the slot (0 to 3) in `c_node::find_slot`. The second socket adds 16.
5. On unplug, `usb_hub_detach` calls `device_removed` for the pad. `input_detach` marks it removed and closes any open endpoints.
   Only then does `detach_done` record removal. If the slot was occupied at the last poll and the pad is back by the next one,
   `both` in `XGetDeviceChanges` ([input_devices.cpp](input_devices.cpp)) puts the slot in both the removal and insertion masks.

**A button, from the finger to the game.**

1. `input_open_at` ([input_polling.cpp](input_polling.cpp)) opens an *endpoint*, a source of data on the pad. It asks for the current state
   and starts polling unless the game disabled it in `XInputOpen`. Each *report* gives the state of the buttons and sticks.
2. `c_node::send_request` passes the request to the chip driver through `ohci_dispatch_request` ([ohci_requests.cpp](ohci_requests.cpp)).
3. `ohci_transfer` ([ohci_transfers.cpp](ohci_transfers.cpp)) puts it into a queue and makes descriptors of it, records that tell the chip
   what to move. The chip now asks the gamepad again and again until it has something to say: every 1, 2, 4, 8, 16 or 32 ms. The game
   chooses that in `XInputOpen` (`s_polling`), else the usual setting for this kind of device counts, and `ohci_link_periodic_endpoint`
   ([ohci_endpoints.cpp](ohci_endpoints.cpp)) rounds it down. This is the poll interval while a request is ready.
4. The chip interrupts. `ohci_interrupt` ([ohci_interrupt.cpp](ohci_interrupt.cpp)) leaves the work to `ohci_interrupt_dpc`, which finds the
   descriptors that are done and calls whoever has asked.
5. That is `input_report_done`. For an open, connected pad it passes successful reports to `input_new_gamepad_data` and counts them.
   It asks again if polling is automatic. A report shorter than the header changes no buttons. An analog button below 32 of 255 counts as not pressed.
6. `XInputGetState` copies the newest report for the game. It never waits. A number tells the game whether another report has come; it may
   say the same as the last one.

**The motors.** `XInputSetState` (409bdf) sends a report the other way, with the speeds of the two motors. It does not wait:
a request can fail at once. If it returns `ERROR_IO_PENDING`, the game must leave the record alone until `feedback->status` changes to
success or an error.

**A block of a saved game.** The kernel sends its disk requests to `memory_unit_queue_request`
([memory_unit_disk.cpp](memory_unit_disk.cpp)), and `memory_unit_start_request` takes one after the other. `memory_unit_read_write` uses
one or more commands in SCSI, a public language of disks. A memory unit can only write whole *erase blocks*, of 8 KB if it does not say
otherwise. If a write begins or ends inside one, the rest of that block is read first, and then all of it is written.

**A memory unit is pulled out.** `memory_unit_detach` ([memory_unit.cpp](memory_unit.cpp)) starts closing open endpoints. A command that finds it
gone returns `STATUS_DEVICE_NOT_CONNECTED`. So does `memory_unit_queue_request` while the unit is marked removed or empty.

## The files

| File | What it does |
| --- | --- |
| **Start** | |
| [usb_start.cpp](usb_start.cpp) | Adds up what all drivers need, allocates it once, starts the chip. |
| **Gamepads** | |
| [input_devices.cpp](input_devices.cpp) | Which slots have a device. The calls of the game to start, open and close. |
| [input_polling.cpp](input_polling.cpp) | Asks for reports and takes them. Sends reports to a device. The calls of the game for both. |
| **Memory units** | |
| [memory_unit.cpp](memory_unit.cpp) | Notes, mounts and removes them. |
| [memory_unit_disk.cpp](memory_unit_disk.cpp) | Reads and writes for the kernel. Cuts writes to whole blocks. |
| [memory_unit_command.cpp](memory_unit_command.cpp) | Sends one command and repairs the connection after an error. |
| [memory_unit_helpers.cpp](memory_unit_helpers.cpp) | Small functions for `memory_unit_disk.cpp`. |
| [memory_unit_header.cpp](memory_unit_header.cpp) | Reads the first 4 KB, where the online library finds accounts. |
| **Headsets** | |
| [headset.cpp](headset.cpp) | Cuts packets of sound into pieces of up to 8 ms, for microphone and headphone. |
| **Devices and requests** | |
| [usb_nodes.cpp](usb_nodes.cpp) | The tree of hubs and devices. All requests of the drivers go through it. |
| [usb_tree.cpp](usb_tree.cpp) | Walks through that tree. |
| [usb_enumeration.cpp](usb_enumeration.cpp) | Finds out what a new device is and gives it to a driver. Also takes devices away. |
| [usb_hub.cpp](usb_hub.cpp) | The driver of hubs. |
| **The chip** (OHCI, a public standard) | |
| [ohci_start.cpp](ohci_start.cpp) | Starts and stops it. |
| [ohci_requests.cpp](ohci_requests.cpp) | Sorts requests by kind. Opens, closes and cancels. |
| [ohci_transfers.cpp](ohci_transfers.cpp) | Queues transfers and hands them to the chip. |
| [ohci_endpoints.cpp](ohci_endpoints.cpp) | Decides in which milliseconds an endpoint is asked, and whether there is time for one more. |
| [ohci_isochronous.cpp](ohci_isochronous.cpp) | Transfers for sound, each with a fixed time and no second try. |
| [ohci_interrupt.cpp](ohci_interrupt.cpp) | Finishes what the chip has done. |
| [ohci_ports.cpp](ohci_ports.cpp) | The console's own ports. |
| [ohci_pool.cpp](ohci_pool.cpp) | Free descriptors, and small helpers. |

## Good to know

- Most device memory is allocated at the start. The game can say in `XInitDevices` how many devices of each kind it wants. Little is
  added later: a headset's packet records, a memory unit's capacity record and a 4 KB buffer to read its header.
- A button report can restart the six-hour timer for automatic shutdown (`XAutoPowerDownResetTimer`). The sticks and two of
  the digital buttons do not count. The console switches off only if the owner enabled it.
- Four consecutive failed polls reset the gamepad and start enumeration again. Failure to clear a halt can reset it sooner.
- `XInputGetState` still gives the last report of a gamepad that was pulled out, with the result `ERROR_DEVICE_NOT_CONNECTED`. The game has
  to close it.
- Most callbacks run in deferred procedures, which the kernel calls soon after an interrupt; some run before the call that has asked
  returns. They may not wait.
- The chip's clock is kept in step with that of the sound chip (`ohci_follow_sound_clock`).
