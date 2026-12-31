"""Runs of the base library: the settings of the console, dates and time zones, and texts in other alphabets."""
import datetime
import struct

from base_console import INVALID, WRONG_PARAMETER, last_error, run, text_at, wide, wide_at
from base_kernel import (ALL_AT_ONCE, FACTORY_AV_REGION, FACTORY_GAME_REGION, FIRST_DAY, LANGUAGE, MISC, P_CONTROL_GAMES, TIMEZONE_BIAS, TZ_DLT_BIAS,
                         TZ_DLT_DATE, TZ_DLT_NAME, TZ_STD_BIAS, TZ_STD_DATE, TZ_STD_NAME, VIDEO, number)
from system_kernel import START

NO_ROOM = 122                                          # an error of Win32
SUMMER_UNWANTED = 2                                    # a bit of the setting MISC


@run
def settings(g):
    """The settings that the owner has chosen, and those of the factory."""
    chosen = g.kernel.settings
    for function, setting, answers in (
            ('XGetLanguage', LANGUAGE, {1: 1, 9: 9, 10: 1, 0: 0}), ('XGetParentalControlSetting', P_CONTROL_GAMES, {0: 0, 3: 3}),
            ('XGetAutoLogonFlag', MISC, {0: 1, 4: 2, 5: 2}), ('XGetGameRegion', FACTORY_GAME_REGION, {1: 1, 4: 4}),
            ('XGetVideoStandard', FACTORY_AV_REGION, {0x400100: 1, 0x400200: 2, 0x800300: 3})):
        for value, answer in answers.items():
            chosen[setting] = number(value)
            found = g.call(function)
            g.expect(f'{function} makes {found} of {value}', found == answer)
        chosen[setting] = None
        g.expect(f'{function} without a setting', g.call(function) == (2 if setting == MISC else 0))
    kind, value, length = g.place([0]), g.place(bytes(256)), g.place([0])
    g.expect('all of them', g.call('XQueryValue', ALL_AT_ONCE, kind, value, 256, length) == 0 and g.memory.read32(length) == 256)
    g.expect('there is room', g.call('XQueryValue', 1, kind, value, 1, length) == NO_ROOM)
    g.expect('there is such a setting', g.call('XQueryValue', 0x77, kind, value, 4, 0) == 2)


@run(cable=1)
def picture(g):
    """What the owner has chosen for the picture depends on the cable and on the television standard."""
    chosen = g.kernel.settings
    for standard, cable, answer in ((0x400100, 1, 0x5f), (0x800300, 1, 0x51), (0x400100, 6, 0x51), (0x400100, 0, 0x51)):
        chosen[VIDEO], chosen[FACTORY_AV_REGION], g.kernel.setup['cable'] = number(0x5f0000), number(standard), cable
        found = g.call('XGetVideoFlags')
        g.expect(f'{found:x} with cable {cable} and the standard {standard:x}', found == answer)
    chosen[VIDEO] = None
    g.expect('without a setting', g.call('XGetVideoFlags') == 0)


def file_time(date):
    return struct.pack('<Q', (date - FIRST_DAY) // datetime.timedelta(microseconds=1) * 10)


def fields(date):
    return struct.pack('<8H', date.year, date.month, (date.weekday() + 1) % 7, date.day, date.hour, date.minute, date.second, date.microsecond // 1000)


@run
def dates(g):
    """A time becomes a date and the other way round."""
    for date in (datetime.datetime(1601, 1, 1), datetime.datetime(2000, 2, 29, 23, 59, 59, 999000), datetime.datetime(2004, 11, 9, 12, 30),
                 datetime.datetime(2038, 1, 19, 3, 14, 8)):
        time, record = g.place(file_time(date)), g.place(bytes(16))
        g.expect('there is no date', g.call('FileTimeToSystemTime', time, record) == 1)
        g.expect(f'another date than {date}', g.memory.read(record, 16) == fields(date))
        back = g.place(bytes(8))
        g.expect('another time', g.call('SystemTimeToFileTime', record, back) == 1 and g.memory.read(back, 8) == file_time(date))
        g.expect('they differ', g.call('CompareFileTime', time, back) == 0)
    wrong = g.place(struct.pack('<8H', 2003, 2, 0, 29, 0, 0, 0, 0))
    g.expect('the 29th of February in 2003', g.call('SystemTimeToFileTime', wrong, g.place(bytes(8))) == 0 and last_error(g) == WRONG_PARAMETER)
    early, late = g.place([5, 1]), g.place([4, 2])
    g.expect('the order', (g.call('CompareFileTime', early, late), g.call('CompareFileTime', late, early)) == (0xffffffff, 1))
    # the clocks
    now = g.place(bytes(8))
    g.wait(1234)
    g.call('GetSystemTimeAsFileTime', now)
    g.expect('the time', struct.unpack('<Q', g.memory.read(now, 8))[0] == START + 12340000 and g.call('GetTickCount') == 1234)
    g.call('QueryPerformanceFrequency', now)
    g.expect('the frequency', g.memory.read32(now) == 733333333)
    g.call('QueryPerformanceCounter', now)


BERLIN = (-60, b'CET\0', b'CEST', bytes([10, 5, 0, 3]), bytes([3, 5, 0, 2]), 0, -60)      # ends on the last Sunday of October at 3, begins in March at 2
SYDNEY = (-600, b'EST\0', b'EDT\0', bytes([3, 5, 0, 3]), bytes([10, 5, 0, 2]), 0, -60)    # there the summer goes over the end of the year
NEW_YORK = (300, b'EST\0', b'EDT\0', bytes([10, 5, 0, 2]), bytes([4, 1, 0, 2]), 0, -60)
KOLKATA = (-330, b'IST\0', b'\0' * 4, bytes(4), bytes(4), 0, 0)      # no summer time


# a time zone: the bias, the names in winter and in summer, when the summer ends and begins, and the bias of each besides; see SETTINGS in base_kernel.py
def set_zone(g, zone, summer_wanted=True):
    """The owner has chosen this time zone."""
    bias, name, summer_name, ends, begins, standard_bias, summer_bias = zone
    g.kernel.settings.update({TIMEZONE_BIAS: number(bias), TZ_STD_NAME: name, TZ_STD_DATE: ends, TZ_STD_BIAS: number(standard_bias), TZ_DLT_NAME: summer_name,
                              TZ_DLT_DATE: begins, TZ_DLT_BIAS: number(summer_bias), MISC: number(0 if summer_wanted else SUMMER_UNWANTED)})


def set_time(g, date):
    """Sets the clock of the console."""
    g.kernel.now = struct.unpack('<Q', file_time(date))[0]


@run
def time_zones(g):
    """The local time in four places, in summer and in winter and around the change; when the clocks change next; and settings without summer time or none."""
    winter, summer, unknown = 1, 2, 0
    for zone, date, kind, minutes in (
            (BERLIN, (2003, 1, 15, 12), winter, 60), (BERLIN, (2003, 7, 15, 23), summer, 120), (BERLIN, (2003, 3, 30, 0, 59, 59), winter, 60),
            (BERLIN, (2003, 3, 30, 1), summer, 120), (BERLIN, (2003, 10, 26, 0, 59, 59), summer, 120), (BERLIN, (2003, 10, 26, 1), winter, 60),
            (SYDNEY, (2004, 1, 1, 0), summer, 660), (SYDNEY, (2004, 6, 1, 0), winter, 600), (SYDNEY, (2004, 12, 31, 20), summer, 660),
            (NEW_YORK, (2004, 4, 4, 6, 59), winter, -300), (NEW_YORK, (2004, 4, 4, 7), summer, -240), (NEW_YORK, (2004, 2, 29, 3), winter, -300),
            (KOLKATA, (2004, 6, 1, 0), unknown, 330)):
        set_zone(g, zone)
        set_time(g, datetime.datetime(*date))
        record = g.place(bytes(0xac))
        found = g.call('GetTimeZoneInformation', record)
        g.expect(f'{date}: {found} instead of {kind}', found == kind and wide_at(g, record + 4, 32) == zone[1].decode().strip('\0'))
        local = g.place(bytes(16))
        g.call('GetLocalTime', local)
        wanted = datetime.datetime(*date) + datetime.timedelta(minutes=minutes)
        g.expect(f'{date} is not {wanted} there', g.memory.read(local, 16) == fields(wanted))
        time = g.place(file_time(datetime.datetime(2000, 1, 1)))
        g.call('FileTimeToLocalFileTime', time, time)
        g.expect('another time', g.memory.read(time, 8) == file_time(datetime.datetime(2000, 1, 1) + datetime.timedelta(minutes=minutes)))
    # When the clocks change next: on a Sunday of a month, by the week in it, of which the fifth is the last; seen from a date.
    for month, week, now in (
            (4, 1, (2004, 4, 20)), (2, 1, (2004, 4, 20)), (10, 5, (2004, 10, 31, 23)),             # over for this year: it is that of the next one
            (10, 5, (2004, 10, 5)), (12, 2, (2004, 4, 20)),                                        # still to come
            (5, 7, (2004, 4, 1)), (5, 0, (2004, 4, 1))):                                           # no such week
        cutover, result = g.place(struct.pack('<8H', 0, month, 0, week, 2, 0, 0, 0)), g.place(bytes(8))
        found = g.call('RtlpCutoverTimeToSystemTime', cutover, result, g.place(file_time(datetime.datetime(*now))), 0)
        g.expect(f'week {week} of month {month}: {found}', found == (1 <= week <= 5))
    # A change that has a year comes only once: one that is over, one that is still to come, and one in a month that does not exist.
    for year, month, comes in (2003, 5, 0), (2004, 5, 1), (2004, 13, 0):
        cutover = g.place(struct.pack('<8H', year, month, 0, 1, 2, 0, 0, 0))
        found = g.call('RtlpCutoverTimeToSystemTime', cutover, g.place(bytes(8)), g.place(file_time(datetime.datetime(2004, 4, 1))), 0)
        g.expect(f'the change of {month}/{year}: {found}', found == comes)
    # the owner does not want summer time
    set_zone(g, BERLIN, summer_wanted=False)
    set_time(g, datetime.datetime(2003, 7, 15))
    g.expect('it is summer time', g.call('GetTimeZoneInformation', g.place(bytes(0xac))) == unknown)
    g.kernel.settings[ALL_AT_ONCE] = None
    g.expect('there is a time zone', g.call('GetTimeZoneInformation', g.place(bytes(0xac))) == INVALID)
    g.call('GetLocalTime', g.place(bytes(16)))


@run
def texts(g):
    """Texts go from one alphabet to another, and are copied and measured."""
    text = 'Gr\u00fc\u00dfe, \u6f22\u5b57, \u20ac'
    out = g.place(bytes(100))
    many = g.call('UTF8ToUnicode', text.encode() + b'\0', -1, 0, 0)
    g.expect('how many words', many == len(text) + 1 == g.call('UTF8ToUnicode', text.encode() + b'\0', -1, out, 50) and wide_at(g, out, 50) == text)
    count = g.call('UnicodeToUTF8', wide(text), -1, out, 100)
    g.expect('how many bytes', count == len(text.encode()) + 1 and g.memory.read(out, count) == text.encode() + b'\0')
    g.expect('it fits', g.call('UnicodeToUTF8', wide(text), -1, out, 8) == 0 and last_error(g) == NO_ROOM)
    g.expect('it fits', g.call('UTF8ToUnicode', text.encode() + b'\0', -1, out, 4) == 0 and last_error(g) == NO_ROOM)
    g.expect('two letters', g.call('MultiByteToWideChar', 0, 0, b'abc\0', 2, out, 50) == 3 and wide_at(g, out, 50) == 'ab')
    g.expect('all letters', g.call('MultiByteToWideChar', 0, 0, b'abc\0', -1, out, 50) == 4 == g.call('MultiByteToWideChar', 0, 0, b'abc\0', -1, 0, 0))
    g.expect('UTF-8', g.call('MultiByteToWideChar', 65001, 0, text.encode() + b'\0', -1, out, 50) == len(text) + 1)
    used = g.place([7])
    g.expect('back', g.call('WideCharToMultiByte', 0, 0, wide('abc'), -1, out, 100, 0, used) == 4 and g.memory.read(out, 4) == b'abc\0')
    g.expect('UTF-8 back', g.call('WideCharToMultiByte', 65001, 0, wide(text), -1, out, 100, 0, 0) == len(text.encode()) + 1)
    g.expect('it fits', g.call('MultiByteToWideChar', 0, 0, b'abc\0', -1, out, 2) == 0 == g.call('WideCharToMultiByte', 0, 0, wide('abc'), -1, out, 2, 0, 0))
    g.expect('no text has letters', g.call('lstrlenA', 0) == 0 == g.call('lstrlenW', 0) and g.call('WideCharToMultiByte', 0, 0, wide('abc'), -1, 0, 0, 0, 0) == 4)
    g.expect('to UTF-7', g.call('WideCharToMultiByte', 65000, 0, wide('abc'), -1, out, 100, 0, 0) == 0)
    g.expect('from UTF-7', g.call('MultiByteToWideChar', 65000, 0, 'abc', -1, out, 50) == 0)
    # a character that takes two words, and forms of five and six bytes, which stand for nothing that UTF-16 can show
    for data, words in (('\U0001f600'.encode(), '\U0001f600'), (b'\xf8\x88\x80\x80\x81', '\ufffd'), (b'\xfc\x84\x80\x80\x80\x81', '\ufffd')):
        g.expect(f'{data.hex()} is {words!r}', g.call('UTF8ToUnicode', data + b'\0', -1, out, 50) == len(wide(words)) // 2 and wide_at(g, out, 50) == words)
        g.expect(f'{data.hex()} fits', g.call('UTF8ToUnicode', data + b'\0', -1, out, 1) == 0 and last_error(g) == NO_ROOM)
    # one half of a pair of words, which is no character by itself, becomes that word all the same
    g.expect('half of a pair', g.call('UTF8ToUnicode', b'\xed\xa0\x80\0', -1, out, 50) == 2 and g.memory.read(out, 4) == b'\0\xd8\0\0')
    g.call('lstrcpynA', out, 'a text that is too long', 7)
    g.expect('it was not cut', text_at(g, out) == 'a text' and g.call('lstrlenA', out) == 6 and g.call('lstrlenW', wide(text)) == len(text))
