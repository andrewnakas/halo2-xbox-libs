"""The USB library inside a program that has threads and a clock of its own, with the USB controller in C (native/xpp/chip): what the program says a game sees of its
gamepads. The original has no part in this. It is compared with the library in native/xpp/tests, on the same controller in Python."""
from beside import Cases, cases


@cases(1, program='gamepads')
def gamepads(o, r, turn):
    """The words of native/gamepads/program.cpp. They follow from what it does with the gamepads. The library takes 0.3 seconds to get to know a new one."""
    return 'the program', b'', [('words', b'player 0 has a gamepad after 330 milliseconds\n'
                                          b'pressed: player 0, report 1, buttons 10 255, sticks 32767 -32768 100 -100\n'
                                          b'a second order at once is too early\n'
                                          b'the motors run with 40000 and 20000\n'
                                          b'pressed again: player 0, report 2, buttons 10 0, sticks 0 0 0 0\n'
                                          b'a stick that another thread moves ends at 2998\n'
                                          b'taken out: error 1167\n'
                                          b'the last report: player 0, report 2, buttons 10 0, sticks 0 0 0 0\n'
                                          b'player 0 has no gamepad\n'
                                          b'back again: player 0, report 0, buttons 00 0, sticks 0 0 0 0\n'
                                          b'pressed: player 0, report 1, buttons 10 255, sticks 32767 -32768 100 -100\n'
                                          b'pressures 0 32 33 255, motors 0 65535\n')]


TESTS = Cases('gamepads', [gamepads], alone=True)
FAULTS = [
    ('xpp/chip/usb_gamepads.c', 'gamepad->has_news = 0;', 'gamepad->has_news = 1;', 'a gamepad sends the same report again and again'),
    ('xpp/chip/usb_gamepads.c', 'device->marks ^= bit;', 'device->marks &= ~bit;', 'a gamepad gives each packet the mark DATA0, so the chip gets only every second one'),
    ('xpp/chip/usb_chip.c', 'REGISTER(STATUS) |= k_ports_changed;', '', 'the driver does not hear that a gamepad was put in or taken out'),
    ('xpp/chip/usb_chip.c', 'chip->resets[port] = k_reset_time;', 'chip->resets[port] = 0;', 'the reset of a port never comes to its end'),
]
