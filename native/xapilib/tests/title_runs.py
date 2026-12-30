"""Runs of the base library: parts of the program's file that are loaded when they are needed, and how the console is switched off."""
from base_console import INVALID, last_error, run
from base_kernel import MISC, number

NOT_FOUND = 1168                                       # an error of Win32
HOUR = 3600 * 1000                                     # milliseconds


@run(sections={'maps': b'\x01' * 5000, 'sounds': b'\x02' * 100})
def sections(g):
    """Parts of the program's file are loaded when they are needed. Each load counts."""
    maps = g.call('XGetSectionHandleA', 'MAPS')
    g.expect('its size', maps != INVALID and g.call('XGetSectionSize', maps) == 5000)
    address = g.call('section_load', 'maps')
    g.expect('it is not loaded', g.memory.read(address, 5000) == b'\x01' * 5000 and g.call('section_load', 'maps') == address)
    g.expect('its uses', [g.call('section_free', 'maps') for _ in range(3)] == [1, 1, 0])
    g.expect('there are more', g.call('XGetSectionHandleA', 'music') == INVALID and last_error(g) == NOT_FOUND)
    g.expect('it is loaded', g.call('section_load', 'music') == 0 == g.call('section_free', 'music'))
    g.kernel.rooms = 0
    g.expect('there is room', g.call('section_load', 'sounds') == 0)


def is_off(g):
    return ('note', 'the console is switched off') in g.log


@run(settings={MISC: number(1)})
def switched_off(g):
    """After six hours without a button the console switches itself off, if the owner wants that."""
    g.call('XapiInitAutoPowerDown')
    g.wait(5 * HOUR)
    g.call('XAutoPowerDownResetTimer')
    g.wait(5 * HOUR)
    g.expect('it is too early', not is_off(g))
    g.wait(HOUR)
    g.expect('it is still on', is_off(g))


@run(settings={MISC: number(0)})
def stays_on(g):
    """The owner does not want that."""
    g.call('XapiInitAutoPowerDown')
    g.wait(20 * HOUR)
    g.expect('it is off', not is_off(g))
