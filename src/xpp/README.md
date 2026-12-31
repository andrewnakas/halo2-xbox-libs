# xpp: gamepads, memory units, headsets

This library reads the gamepads, and drives the memory units, the headsets and what is plugged in between, the hubs. All of it speaks USB,
so the library has a USB driver from the chip up to the single devices. The game (*the title* in the comments) starts it with `XInitDevices`
(4098c0), asks what was plugged in with `XGetDeviceChanges` (4098c5), opens a gamepad with `XInputOpen` (409932) and reads it with
`XInputGetState` (409b6c). The kernel uses the memory units as disks, and the [voice library](../xvoice/README.md) uses the headsets.

## Start here

1. The head of [xpp_lib.h](../../include/xpp_lib.h) explains USB in a few words, and the way of a request.
2. `input_report_done` ([input_polling.cpp](input_polling.cpp)) takes what a gamepad sends.
3. `c_node::send_request` ([usb_nodes.cpp](usb_nodes.cpp)) is the one way in which the drivers send something to USB.

## How it works

In USB the console asks and the devices answer. A gamepad cannot say "a button was pressed" by itself: it is asked again and again.

**A gamepad is plugged in.**

1. The chip notices it at one of its ports, which `ohci_root_hub_changed` ([ohci_ports.cpp](ohci_ports.cpp)) finds. What sits there is a hub: each gamepad has
   one inside. Its driver ([usb_hub.cpp](usb_hub.cpp)) finds the gamepad itself at the first port. So steps 2 and 3 are done twice.
2. `c_node::device_connected` ([usb_nodes.cpp](usb_nodes.cpp)) makes a *node*, the library's record of a device. The steps of
   [usb_enumeration.cpp](usb_enumeration.cpp) follow: the device rests for 100 ms, is reset, gets the lowest free number from 1 to 127 as
   its address (`usb_take_address`), and says what it is. All new devices answer to the address 0 at first, so only one at a time goes
   through these steps, and the others wait in a queue.
3. `usb_find_driver` ([usb_nodes.cpp](usb_nodes.cpp)) finds a driver for the class of the device. That of a gamepad is `input_attach`
   ([input_polling.cpp](input_polling.cpp)), which asks what kind of input device it is. Without a driver the port is switched off.
4. The game learns of it at its next `XGetDeviceChanges`, if it is still there. The *slot* there, 0 to 3 for a gamepad, comes from the
   port alone (`c_node::find_slot`), whatever was plugged in first. In the second socket of a gamepad it is 16 more.

**A button, from the finger to the game.**

1. `input_open_at` ([input_polling.cpp](input_polling.cpp)) opens an *endpoint* of the gamepad, a source of data in the device, asks once
   how things stand, and then for the next *report*, unless the game has switched that off in `XInputOpen`. A report has the state of all
   buttons and sticks.
2. `c_node::send_request` hands the request to `ohci_dispatch_request` ([ohci_requests.cpp](ohci_requests.cpp)), which takes it to the
   chip's side.
3. `ohci_transfer` ([ohci_transfers.cpp](ohci_transfers.cpp)) puts it into a queue and makes descriptors of it, records that tell the chip
   what to move. The chip now asks the gamepad again and again until it has something to say: every 1, 2, 4, 8, 16 or 32 ms. The game
   chooses that in `XInputOpen` (`s_polling`), else the usual setting for this kind of device counts, and `ohci_link_periodic_endpoint`
   ([ohci_endpoints.cpp](ohci_endpoints.cpp)) rounds it down. So this is the time from one question to the next.
4. The chip interrupts. `ohci_interrupt` ([ohci_interrupt.cpp](ohci_interrupt.cpp)) leaves the work to `ohci_interrupt_dpc`, which finds the
   descriptors that are done and calls whoever has asked.
5. That is `input_report_done`. It lets `input_new_gamepad_data` copy the report, counts it, and asks for the next one at once. A button
   that reports how far it is pressed counts as not pressed below 32 of 255.
6. `XInputGetState` copies the newest report for the game. It never waits. A number tells the game whether another report has come; it may
   say the same as the last one.

**The motors.** `XInputSetState` (409bdf) sends a report the other way, with the speeds of the two motors. It does not wait:
`feedback->status` is `ERROR_IO_PENDING` until the report has gone out, and so long the record must stay as it is. So the game may ask for
new speeds in every picture, but only after it has looked at that.

**A block of a saved game.** The kernel sends its disk requests to `memory_unit_queue_request`
([memory_unit_disk.cpp](memory_unit_disk.cpp)), and `memory_unit_start_request` takes one after the other. `memory_unit_read_write` turns
one into a SCSI command, a public language of disks. A memory unit can only write whole *erase blocks*, of 8 KB if it does not say
otherwise. If a write begins or ends inside one, the rest of that block is read first, and then all of it is written.

**A memory unit is pulled out.** `memory_unit_detach` ([memory_unit.cpp](memory_unit.cpp)) closes the endpoints. The request under way ends
with `STATUS_DEVICE_NOT_CONNECTED`, and `memory_unit_queue_request` answers each later one in the same way.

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

- The memory for all devices is allocated at the start. The game can say in `XInitDevices` how many devices of each kind it wants. Little is
  added later: the packets of a headset that is opened, and the few bytes in which a memory unit says how large it is.
- A pressed button starts the six hours anew after which the console switches itself off (`XAutoPowerDownResetTimer`). The sticks and two of
  the digital buttons do not.
- After four errors in a row a gamepad is reset, and goes through the enumeration again.
- `XInputGetState` still gives the last report of a gamepad that was pulled out, with the result `ERROR_DEVICE_NOT_CONNECTED`. The game has
  to close it.
- Most callbacks run in deferred procedures, which the kernel calls soon after an interrupt; some run before the call that has asked
  returns. They may not wait.
- The chip's clock is kept in step with that of the sound chip (`ohci_follow_sound_clock`).
