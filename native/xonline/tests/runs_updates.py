"""Runs about new content for a game and new versions of it (native/xonline/programs/updates.cpp)."""
import struct

from consoles import DATE, Failed, Runs
from online_world import CONTENT, sound
from presence_server import with_presence
from streams import Answer
from world import SECOND

IS_NEW, NOTHING_NEW = '153101', '153102'
FIRST_TIME = 0x1c16d689bbd8600              # after which all content counts as new when nobody has asked before
TOO_OLD = 0x80159bad                        # what the ticket server says to an old version. The library hands every such error to the game; this one is made up
AMERICA, GERMANY = 0x67, 0x24               # countries, by the numbers of the service. The first one stands in for a console that has none
# the title, the setting for parents, the flags of the program, the time from which on content is new, and the country
QUESTION = 0x12345678, 0, 3, FIRST_TIME, AMERICA
HOUR = 3600 * SECOND
run = Runs()


class ContentServer:
    """Answers whether there is content that a console has not seen: `answers` has one for each question."""

    def __init__(self, services, *answers):
        self.answers, self.seen = list(answers), []
        services.pages[CONTENT, '/xbos/ContentAvailable.ashx'] = lambda request, time: self.page(request.body)

    def page(self, body):
        title, parental_control, flags, since, country = struct.unpack('<IIIQB', body)
        self.seen.append((title, parental_control, flags, since, country))
        return Answer(b'some text', lines=['X-Err: ' + self.answers.pop(0)])


@run
def new_content(t):
    """The first question is asked before anybody has signed in: there is new content. Later there is none. An answer on the disk then forbids to ask, and the
    next one there says from which time on content is new; it goes away when there is some."""
    tickets, services, presence = with_presence(t)
    server = ContentServer(services, IS_NEW, NOTHING_NEW, NOTHING_NEW, IS_NEW, NOTHING_NEW)
    t.run(200)
    sound(tickets, services)
    *first, later, last = server.seen
    if first != [QUESTION] * 3 or last != QUESTION or not DATE - HOUR < later[3] < DATE:         # an hour before the console says so
        raise Failed(f'the server for content has got {server.seen}')
    t.expect('a', 'it ends: ' + IS_NEW, 'the logon: 1510f0', *['it ends: ' + NOTHING_NEW] * 3, 'it ends: ' + IS_NEW, 'it ends: ' + NOTHING_NEW,
             'still in use: 0')


@run
def new_content_elsewhere(t):
    """The ticket server says that the player lives in Germany. From the first logon on the console takes that for its own country, because it has none yet, and
    asks for the content of that country. It keeps it on the disk, too, for the next start."""
    tickets, services, presence = with_presence(t)
    tickets.about_users = *(0,) * 4, GERMANY << 8, *(0,) * 3
    server = ContentServer(services, *[NOTHING_NEW] * 3)
    t.run(200)
    sound(tickets, services)
    if [country for *_, country in server.seen] != [AMERICA, GERMANY, GERMANY]:
        raise Failed(f'the server for content has got {server.seen}')
    t.expect('a', 'the logon: 1510f0', 'the country on the disk: 24', 'the logon: 1510f0', 'the country on the disk: 24', 'still in use: 0')


@run
def update_from_the_disk(t):
    """This version of the game is too old, and the disk has the update."""
    tickets, services, presence = with_presence(t)
    tickets.status = TOO_OLD
    t.run(200)
    sound(tickets, services)
    t.expect('a', f'the logon: {TOO_OLD:x}', 'is there an update update.xbe for 12345678, version 3?', 'TDATA\\12345678\\$u\\update.xbe on its own drive, 0, of the type 0',
             'it gets 0, 7, 0, 0, 12345678, 0, 3', 'the console begins anew')


@run
def update_from_the_disc(t):
    """The same, but the program on the disc has to bring the update first."""
    tickets, services, presence = with_presence(t)
    tickets.status = TOO_OLD
    t.run(200)
    sound(tickets, services)
    t.expect('a', f'the logon: {TOO_OLD:x}', 'is there an update', 'next comes update.xbe on \\Device\\CdRom0, 1, of the type 0', 'the console begins anew')


# as in test_xonline.py
FAULTS = [
    ('content.cpp', 'task->query.since = k_first_content_time;', 'task->query.since = 0;', 'the first question is not only for content that came after the game'),
    ('title_launch.cpp', 'path = "t:\\\\$u\\\\update.xbe";', ';', 'the update on the hard disk is not started'),
    ('title_launch.cpp', 'page.version = title_version;', 'page.version = 0;', 'the program for the update does not learn how old the game is'),
    ('content.cpp', 'if (record.not_before > now)', 'if (0)', 'a question goes out though it is not time for it'),
    ('content.cpp', 'cache_remove(task->file, &query);', ';', 'the same content is new again and again'),
    ('logon.cpp', 'if (!fits && other_country != 0)', 'if (0)', 'a console without a country does not take that of its player'),
]
