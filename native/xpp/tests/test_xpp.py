"""The USB library: gamepads, memory units and headsets on a made-up USB chip, plugged in and taken out. Everything is compared that the library tells the
chip, asks of the kernel, returns and remembers. The runs of one kind of device are in the files whose names end with _runs; here everything happens at once."""
import random

import gamepad_runs  # noqa: F401
import headset_runs  # noqa: F401
from memory_unit_runs import unit
from usb_console import HEADPHONE, IN_PROGRESS, MEMORY_UNIT, MICROPHONE, PAD, RUNS, UsbConsole, UsbRuns, changes, port_of, run, set_motors, start, state_of
from usb_devices import Gamepad, Headset, gamepad_with_sockets


def rows(seed, **setup):
    """Makes a run of random calls and events."""
    def run_rows(g):
        r = random.Random(f'usb {seed}')
        pads = [Gamepad() for _ in range(4)]
        disks = [unit(0x10000, i) for i in range(4)]
        ears = [Headset() for _ in range(4)]
        hubs = [gamepad_with_sockets(pad) for pad in pads]
        start(g)
        there, handles, feedback = [False] * 4, [0] * 4, [None] * 4

        def plug(i):
            if not there[i]:
                hubs[i].ports[1:] = r.choice(([None, None], [ears[i], None], [ears[i], disks[i]], [disks[i], None]))
            there[i] = not there[i]
            g.hardware.plug(port_of(i), hubs[i] if there[i] else None)

        def plug_socket(i):
            if there[i]:
                hubs[i].plug(2, None if hubs[i].ports[2] else disks[i])

        def use(i):
            if not handles[i]:
                handles[i] = g.call('XInputOpen', g.variable(PAD), i, 0, 0)
            elif r.random() < 0.2:
                g.wait(60)                             # until the last order for the motors is over
                g.call('XInputClose', handles[i])
                handles[i] = 0

        def shake(i):
            if handles[i] and (feedback[i] is None or g.memory.read32(feedback[i]) != IN_PROGRESS):
                feedback[i] = set_motors(g, handles[i], r.getrandbits(16), r.getrandbits(16))[0]
        for _ in range(260):
            i, what = r.randrange(4), r.random()
            if what < 0.06:
                plug(i)
            elif what < 0.1:
                plug_socket(i)
            elif what < 0.3:
                use(i)
            elif what < 0.4:
                shake(i)
            elif what < 0.6:
                pads[i].press(digital=r.getrandbits(8), b1=r.randrange(256))
            elif what < 0.7 and handles[i]:
                state_of(g, handles[i])
            elif what < 0.8:
                changes(g, r.choice((PAD, MEMORY_UNIT, MICROPHONE, HEADPHONE)))
            elif what < 0.83:
                pads[i].errors = r.choice((1, 4))
            g.wait(r.choice((1, 3, 16, 16, 100)))
    run_rows.__name__ = f'rows_{seed}'
    run_rows.__doc__ = 'A row of random events: gamepads, memory units and headsets are plugged in, used and taken out.'
    run(run_rows, **setup)


for seed in range(1, 5):
    rows(seed)


TESTS = UsbRuns('xpp', RUNS, UsbConsole)
LEFT_OUT = ('by which numbers a real gamepad and a real headset say what they are, and how often a gamepad is asked; both sides get numbers of ours, from '
            'native/xpp/variables.cpp')
# faults for native/run_tests.py --faults: a file, what stands there, what is put in its place, what that does
FAULTS = [
    ('ohci_endpoints.cpp', 'for (size = k_interval_leaves; size > endpoint->interval; size >>= 1)',
     'for (size = k_interval_leaves; size >= endpoint->interval; size >>= 1)',
     'a gamepad is asked twice as often as the game wants'),
    ('input_polling.cpp', 'if (data[i + k_gamepad_buttons_at] < k_gamepad_button_least)', 'if (data[i + k_gamepad_buttons_at] <= k_gamepad_button_least)',
     'a button that is pressed exactly as far as it has to be does not count'),
    ('memory_unit_disk.cpp', 'transfer->buffer_to = unit->erase_block_bytes - unit->bytes_after;', 'transfer->buffer_to = unit->erase_block_bytes;',
     'a write inside of a block takes the end of the block from the wrong place'),
    ('usb_hub.cpp', '\t\t\thub->connected &= ~mask;\n\t\t\tnode->device_removed(port);\n\t\t}\n\t\thub->status.changed',
     '\t\t\thub->connected &= mask;\n\t\t\tnode->device_removed(port);\n\t\t}\n\t\thub->status.changed',
     'when a device is taken out of a hub, the hub forgets what is in its other ports'),
    ('ohci_isochronous.cpp', 'start += endpoint->descriptors[index].control.packets_minus_one + 1;',
     'start += endpoint->descriptors[index].control.packets_minus_one;',
     'the sound of a headset is sent a frame too early'),
    ('ohci_pool.cpp', 'return whole_frame(frame, high);', 'return frame;', 'once the chip has counted 65,536 frames a headset gets no sound'),
    ('headset.cpp', '(packet = stream->transfers[1].packet) != 0', '(packet = 0) != 0',
     'the packet that is under way in the second transfer does not come back when a headset is given up'),
    ('memory_unit_command.cpp', 'if (unit->status.tag != unit->transfer.command.tag)', 'if (0)',
     'the late answer to the command before counts as that to this one'),
    ('usb_hub.cpp', '\t\tKeCancelTimer(&g_hub_timer);\n\t\t((c_node *)context)->hub_reset_done(request->status, g_hub_port_device);',
     '\t\t((c_node *)context)->hub_reset_done(request->status, g_hub_port_device);',
     'the timer for the reset of a port runs on when the hub has refused the order'),
    ('input_devices.cpp', 'slot += k_slot_second_socket;', ';', 'who asks for the second socket of a port gets what is in the first one'),
    ('memory_unit.cpp', '\tif (IS_ERROR(result))\n\t\tmemory_unit_unmount(port, socket_index);\n\telse',
     '\tif (0)\n\t\tmemory_unit_unmount(port, socket_index);\n\telse', 'a memory unit for which the chip has no endpoint left stays half mounted'),
    # with 64 bits
    ('memory_unit_command.cpp', 'g_unit_globals.block - (unit->transfer.buffer_to - unit->transfer.buffer_from)',
     'g_unit_globals.block + (unit->transfer.buffer_from - unit->transfer.buffer_to)',
     'a difference below zero is added to the address of the shared block, and leads far behind it', 'x86-64'),
    ('usb_nodes.cpp', 'result = FROM_SHORT_ADDRESS(void, k_start_page_end - g_start_page_left);',
     'result = (void *)(size_t)(k_start_page_end - g_start_page_left);',
     'the library takes the number for the memory that it has at the start for the address', 'x86-64'),
    ('ohci_interrupt.cpp', 'descriptor->next = SHORT_ADDRESS(list);', 'descriptor->next = PHYSICAL(list);',
     'the list of the descriptors that are done has physical addresses, where the library looks for its own', 'x86-64'),
    ('ohci_start.cpp', 'memory += k_shared_bytes;', 'memory += k_shared_bytes + 16;',
     'the descriptors for sound lie where the chip does not find them', 'x86-64'),
    # in the console that compares each step
    ('system/console/main.cpp', '\tvariables_from_file();\n\tg_message = message;', '\tg_message = message;\n\tvariables_from_file();',
     'a message is stored before the variables have come back, and lost with that', 'x86-64-windows'),
]
