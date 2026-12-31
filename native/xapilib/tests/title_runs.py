"""Runs of the base library: how a title starts, starts another one, updates itself, and how the console is switched off."""
import struct

from base_console import INVALID, WRONG_PARAMETER, last_error, run
from base_kernel import MISC, P_CONTROL_GAMES, TITLE, number
from saved_game_runs import content_file, signed
from system_kernel import DATA, DISPATCH_LEVEL, MILLISECOND

NOT_FOUND = 1168                                       # an error of Win32
LEFT_DATA = 3072                                       # bytes that a title can leave for the next one
FOR_TITLE, FOR_DASHBOARD, FROM_DASHBOARD, NONE = 0, 1, 2, 0xffffffff      # kinds of such data
SAID_ERROR, SAID_FULL = 1, 2                           # what the dashboard is told: there was an error, or saved games need room
WRONG, NO_DISK, WRONG_RATING = 1, 2, 4                 # which error
DISC, OTHER_TITLE, UPDATE = '\\Device\\CdRom0', 0x12340077, '\\Device\\Harddisk0\\Partition1\\TDATA\\12340064\\$u\\default.xbe'
HOUR = 3600 * 1000


def left_data(g):
    """What the title before has left for this one: its kind and the bytes, or None if there is nothing."""
    kind, data = g.place([0]), g.place(bytes(LEFT_DATA))
    return (g.memory.read32(kind), g.memory.read(data, LEFT_DATA)) if g.call('XGetLaunchInfo', kind, data) == 0 else None


def next_program(g):
    """What the page says that is there for the next program: the kind of the data, the number of a title, the path."""
    page = g.kernel.outlives()['page']
    return page and (*struct.unpack_from('<II', page), page[8:528].split(b'\0')[0].decode())


def said_to_dashboard(g):
    return struct.unpack_from('<4I', g.kernel.outlives()['page'], 0x400)


@run(start=False)
def program(g):
    """A title from the entry of its executable to its end: the library makes a thread and calls the game's own function on it. When that comes back, the
    dashboard starts."""
    seen = []

    def main():
        seen.append((yield 'GetCurrentThreadId',))
        yield 'LocalFree', (yield 'LocalAlloc', 0, 100)
        yield 'Sleep', 5
    g.console.game['main'] = main
    g.call('mainCRTStartup')
    g.wait(20)
    g.expect('the game has not run to its end', len(seen) == 1 and g.restarts)
    g.expect(f'the page has {next_program(g)}', next_program(g) == (FOR_DASHBOARD, TITLE, '') and said_to_dashboard(g) == (SAID_ERROR, 0, WRONG, 0))


@run(start=False, sections={'$$XTINFO': b'the information', '$$XTIMAGE': b'a picture' * 100, '$$XSIMAGE': b'a smaller one'})
def first_start(g):
    """At its first start a title gets folders of its own, with its name or what its executable has in place of that, and with its pictures."""
    g.call('XapiInitProcess')
    g.expect('it has no folder', g.kernel.links['\\??\\u:'].lower() == '\\device\\harddisk0\\partition1\\udata\\12340064')
    g.expect('the files', g.kernel.file('\\??\\U:') == ['saveimage.xbx', 'titleimage.xbx', 'titlemeta.xbx'])
    g.expect('the picture', g.kernel.file('\\??\\U:\\TitleImage.xbx') == b'a picture' * 100)
    g.restart(sections={}, title=OTHER_TITLE)
    g.call('XapiInitProcess')
    g.expect('its name', g.kernel.file('\\??\\U:\\TitleMeta.xbx').decode('utf-16') == 'TitleName=Made-up title\r\n')


@run(start=False, settings={P_CONTROL_GAMES: number(5)})
def wrong_rating(g):
    """The owner does not allow titles for players of this age."""
    g.call('XapiInitProcess')
    g.expect(f'the dashboard is told {said_to_dashboard(g)}', g.restarts and said_to_dashboard(g) == (SAID_ERROR, 0, WRONG_RATING, 3))


@run(start=False)
def disk_full_at_start(g):
    """There is no room for the folders of a new title."""
    volume = g.kernel.volumes['\\device\\harddisk0\\partition1']
    volume.clusters = volume.used()
    g.call('XapiInitProcess')
    g.expect(f'the dashboard is told {said_to_dashboard(g)}', g.restarts and said_to_dashboard(g)[:3] == (SAID_FULL, 0, ord('T')))


@run(start=False)
def no_disk(g):
    """The partition with the data of all titles cannot be used."""
    del g.kernel.volumes['\\device\\harddisk0\\partition1']
    g.call('XapiInitProcess')
    g.expect(f'the dashboard is told {said_to_dashboard(g)}', g.restarts and said_to_dashboard(g) == (SAID_ERROR, 0, NO_DISK, 0))


@run
def another_program(g):
    """A title starts another program of its disc and leaves data for it."""
    data = bytes(range(256)) * 12
    g.expect('something was left', left_data(g) is None)
    g.expect('there is no such place', g.call('XLaunchNewImageA', 'E:\\second.xbe', data) == WRONG_PARAMETER)
    g.call('XLaunchNewImageA', 'D:\\levels\\second.xbe', data)
    g.expect(f'the page has {next_program(g)}', g.restarts and next_program(g) == (FOR_TITLE, TITLE, DISC + ';levels\\second.xbe'))
    g.restart(image=DISC + '\\levels\\second.xbe')
    g.call('XapiInitProcess')
    g.expect('the data is lost', left_data(g) == (FOR_TITLE, data))
    g.expect('it can be taken twice', left_data(g) is None)
    # without data, and with the page written first
    g.call('XLaunchNewImageA', 'D:\\third.xbe', 0)
    g.expect('there is data', g.restarts and next_program(g)[0] == NONE)
    g.restart(image=DISC + '\\third.xbe')
    g.call('XapiInitProcess')
    g.expect('there is still a page', next_program(g) is None and left_data(g) is None)
    g.expect('no page', g.call('XWriteTitleInfoNoReboot', 'fourth.xbe', 0, 1, FROM_DASHBOARD, TITLE, data) == 0 and not g.restarts)
    g.expect('the data is not for all', left_data(g) == (FROM_DASHBOARD, data))
    g.call('XWriteTitleInfoAndRebootA', 'fourth.xbe', DISC + '\\demo', FOR_TITLE, OTHER_TITLE, data)
    g.restart(image=DISC + '\\demo\\fourth.xbe')
    g.call('XapiInitProcess')
    g.expect('it takes what is for another title', left_data(g) is None)


@run
def dashboard(g):
    """A title starts the dashboard, with a reason or without."""
    g.call('XLaunchNewImageA', 0, 0)
    g.expect('it has data', g.restarts and next_program(g) == (NONE, TITLE, ''))
    g.restart()
    g.call('XapiInitProcess')
    g.call('XapiBootToDash', SAID_FULL, ord('U'), 30)
    g.expect('the reason', g.restarts and next_program(g)[0] == FOR_DASHBOARD and said_to_dashboard(g) == (SAID_FULL, 0, ord('U'), 30))
    g.kernel.rooms = 0
    g.restart()
    g.call('XapiInitProcess')
    g.expect('the page is lost', g.kernel.outlives()['page'] is not None)


def executable(title, version):
    """The beginning of a program's file: a header, which says where the certificate is, and that."""
    header, certificate = bytearray(0x200), bytearray(0x1ec)
    struct.pack_into('<I', header, 0x104, 0x10000)
    struct.pack_into('<I', header, 0x118, 0x10200)
    struct.pack_into('<III', certificate, 0, 0x1ec, 0, title)
    struct.pack_into('<I', certificate, 0xac, version)
    return bytes(header + certificate)


def update_file(*versions):
    """The signed file of an update that is for these versions of the title."""
    return content_file(offer=0, names=struct.pack('<17I', len(versions), *versions, *[0] * (16 - len(versions))))


@run(start=False)
def update_of_the_title(g):
    """The title has loaded an update of itself: its start goes on to that, and what was left for the title and drive D: come along."""
    data = b'\x07' * LEFT_DATA
    g.call('XapiInitProcess')
    folder = '\\??\\T:\\$U\\'
    g.kernel.file(folder + 'contentmeta.xbx', update_file(4, 5))
    g.kernel.file(folder + 'default.xbe', executable(TITLE, 6))
    g.call('XLaunchNewImageA', 'D:\\default.xbe', data)
    g.restart(image=DISC + '\\default.xbe')
    g.call('XapiInitProcess')
    g.expect(f'the page has {next_program(g)}', g.restarts and next_program(g)[2].lower() == UPDATE.lower())
    g.restart(image=UPDATE)
    g.call('XapiInitProcess')
    g.expect('the update starts itself again', not g.restarts and g.kernel.links['\\??\\d:'].lower() == DISC.lower())
    g.expect('the data is lost', left_data(g) == (FOR_TITLE, data))
    # an update that is not for this version, and one whose program belongs to another title
    for name, content in (('contentmeta.xbx', update_file(1, 2)), ('contentmeta.xbx', update_file(5)), ('default.xbe', executable(OTHER_TITLE, 6))):
        g.restart(image=DISC + '\\default.xbe')
        g.kernel.file('\\Device\\Harddisk0\\partition1\\TDATA\\12340064\\$U\\' + name, content)
        g.call('XapiInitProcess')
        g.expect(f'the start with another {name}', g.restarts == (content == update_file(5)))


@run
def update_with_a_wrong_list(g):
    """The signed file of an update has a list of the versions that it is for. If that is not as long as its head says, or has another digest, there is no
    update."""
    g.kernel.file('\\??\\T:\\$U\\default.xbe', executable(TITLE, 6))
    good = update_file(4, 5)
    place = next(at for at in range(len(good)) if good[at:at + 8] == struct.pack('<II', 0x88, 17 * 4))          # where the head says where the list is
    for what, head in ('good', b''), ('the length', struct.pack('<II', 0x88, 16 * 4)), ('the digest', good[place:place + 8] + bytes(20)):
        g.kernel.file('\\??\\T:\\$U\\contentmeta.xbx', signed(good[20:place] + head + good[place + len(head):], TITLE))
        result = g.call('XapipUpdateDetectAndVerify', 'default.xbe', TITLE, 5, 0)
        g.expect(f'{what}: {result:x}', (result == 0) == (what == 'good'))


@run
def update_of_the_dashboard(g):
    """The dashboard is older than the one on the disc: a program of the disc puts the new one in its place."""
    data = b'\x05' * LEFT_DATA
    g.call('XapipUpdateDashIfNecessary', data)
    g.expect('there is no such program', not g.restarts)
    g.kernel.volumes['\\device\\cdrom0'].read_only = False
    g.kernel.file('\\??\\D:\\dashupdate.xbe', executable(0xfffe0000, 9))
    for path in ('xboxdash.xbe', 'XODash\\xonlinedash.xbe'):
        g.kernel.file('\\Device\\Harddisk0\\partition2\\' + path, executable(0xfffe0000, 9))
    g.call('XapipUpdateDashIfNecessary', data)
    g.expect('it is not older', not g.restarts)
    g.kernel.file('\\Device\\Harddisk0\\partition2\\XODash\\xonlinedash.xbe', executable(0xfffe0000, 8))
    g.call('XapipUpdateDashIfNecessary', data)
    g.expect(f'the page has {next_program(g)}', g.restarts and next_program(g) == (FOR_DASHBOARD, TITLE, DISC + ';dashupdate.xbe'))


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


@run(settings={MISC: number(0)})
def switched_off(g):
    """After six hours without a button the console switches itself off, if the owner wants that. At first they do not."""
    g.wait(20 * HOUR)
    g.expect('it is off', not is_off(g))
    g.restart(settings={MISC: number(1)})
    g.call('XapiInitProcess')
    g.wait(5 * HOUR)
    g.call('XAutoPowerDownResetTimer')
    g.wait(5 * HOUR)
    g.expect('it is too early', not is_off(g))
    g.wait(HOUR)
    g.expect('it is still on', is_off(g))


@run
def disk_at_rest(g):
    """Before a restart the library keeps new requests from the disk and waits until the last one is done."""
    channel = DATA['IdexChannelObject']
    g.memory.write32(channel + 0x20, 0x1234)           # the request that the disk works on

    def done():
        g.kernel.at_level(DISPATCH_LEVEL, g.memory.read32(channel + 0x14))
    g.kernel.later.append((g.kernel.now + 7 * MILLISECOND, done))
    before = g.kernel.now
    g.call('XapiShutdownNotification', 0)
    g.expect('it has not waited', g.kernel.now - before == 7 * MILLISECOND and g.memory.read32(channel + 0x20) == 0)
