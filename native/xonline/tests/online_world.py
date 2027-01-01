"""The made-up online service around the whole library: a name server, a home router, the servers for tickets, and one server for all services, which reads
the ticket that opens a channel, and answers web requests through it. No name, address, account or key in here is a real one, but for the names of the ticket
servers, for which the library asks: they come from the user's executable, and lead to a made-up server.

    console 192.0.2.1 --- home router 192.0.2.254 | 203.0.113.1 --- tickets 203.0.113.21, services 203.0.113.11, second address for the test of the router .12"""
import hashlib
import struct

import ciphers
import streams
from compare_values import in_the_executable
from consoles import DATE, Failed, mac
from machines import NameServer, address
from native_console import NEVER
from online_service import CLOSE, NOTICES, HomeRouter, Internet, Server
from world import SECOND
from ticket_server import Tickets, digest, encrypted, rc4, members, message, number, record, value, AP_REP

TICKETS, SERVICES = '203.0.113.21', '203.0.113.11'
# k_service_... in include/network_values.h
PRESENCE, TEXTS, _, CONTENT, _, MATCHES, STATS, FEEDBACK = range(1, 9)
SIGNATURES, SEARCHES, FILE_NAMES, STORAGE, ARBITRATION, _, MESSAGES, TEAMS, PROBE = range(12, 21)
FIRST_PORT = 1000                           # a service has the port 1000 plus its number,
ARBITRATION_PORTS = 2000                    # but that for rounds has a row of ports, of which the number of a session picks one
TROUBLE = '.D.S..L.DS'                      # what becomes of the packets of the service in a run with trouble, see world.py


def console_key():
    """The own key of a console, which it keeps enciphered: with RC4, under a digest of the key of its disk. All three are made up (keys.cpp, system.cpp)."""
    return rc4(digest(b'a secret of ours', b'key of the disk.', hashlib.sha1), b'enciphered key..')


def service_at(port):
    return ARBITRATION if port >= ARBITRATION_PORTS else port - FIRST_PORT


class TicketHost(Tickets):
    """The servers for tickets, with their place in the internet."""
    address = address(SERVICES)
    public_address = internet = None
    silent_until = 0
    hears_each = 1                          # of so many questions it hears only the last one
    heard = 0
    about_users = (0,) * 8

    def from_internet(self, source, source_port, target_port, data, time):
        if target_port != 88 or time < self.silent_until:
            return []
        self.heard += 1
        if self.heard % self.hears_each:
            return []
        said = self.answer(data)
        return self.internet.send(self.public_address, 88, source, source_port, said, time) if said else []


class ServiceHost(Server):
    """One server for all services. pages: (number of a service, path) -> a function that gets a Request and the time and returns an Answer. An answer to a
    datagram goes out at once, whatever stands in Answer.after and Answer.cut."""
    faults = {}                             # number of a request, from 1 on -> what comes in place of its right answer, see answer_or_fault

    def __init__(self, tickets):
        super().__init__(())
        self.tickets, self.pages, self.asked, self.streams, self.wrong = tickets, {}, [], {}, []
        self.machines = []                  # keys of tickets, one for each console
        self.told = {}                      # kind of a message of the stack -> a function that gets the channel, the number of the packet and the content
        self.notices, self.out = [], []     # what the presence server has to tell, and packets of a stream, both still to be sent
        self.deaf_to = 0                    # how many of the next tickets it does not answer
        self.count = 0                      # of the requests so far

    # ---- the ticket that opens a channel

    def read_ticket(self, ticket, signed):
        if self.deaf_to:
            self.deaf_to -= 1
            return None
        try:
            key, proof = self.tickets.shown(ticket, 11)
        except (ValueError, KeyError, IndexError) as error:
            self.wrong.append(f'a ticket: {type(error).__name__}: {error}')
            return None
        checksum = members(proof[3])
        if checksum[1] != ciphers.digest(key, signed):
            self.wrong.append('the digest in a ticket')
            return None
        if key not in self.machines:
            self.machines.append(key)

        def reply(own):
            part = message(27, (0, value(24, proof[5])), (1, value(2, proof[4])), (2, record((0, number(-131)), (1, value(4, own)))))
            return message(AP_REP, (0, number(5)), (1, number(AP_REP)), (2, encrypted(key, 12, part)))
        # the channel to the presence server stays open; it is the first one of a logon, and the notices go through it
        return self.machines.index(key), PRESENCE if self.machines.index(key) not in self.internet.consoles else 0, key, reply

    # ---- streams in a channel

    def unprotect(self, channel, data):
        return streams.unprotect(channel.keys, data)

    def in_channel(self, channel, number, content, time):
        if isinstance(content, streams.Datagram):       # a request in one packet, and so is the answer
            answer = self.page(channel, service_at(content.target), streams.Request(content.data), time)
            if answer is not None:
                self.out.append((channel, streams.Datagram(content.target, content.source, answer.text())))
            return self.packed()
        if not isinstance(content, streams.Packet):
            told = self.told.get(struct.unpack_from('<H', content)[0])
            return told(channel, number, content[4:]) if told else self.message(channel, number, content, time)
        place = channel.index, content.source, content.target
        if content.flags & streams.SYN and (place not in self.streams or self.streams[place][0].over):
            web = streams.Web(lambda request, now: self.page(channel, service_at(content.target), request, now))
            self.streams[place] = streams.Stream(content, lambda packet: self.out.append((channel, packet)), web.read), web
        elif place in self.streams:
            self.streams[place][0].receive(content, time)
        else:
            return []
        return self.packed()

    def packed(self):
        """The packets that a stream has sent, in the form of the channel."""
        made = []
        for channel, packet in self.out:
            channel.sent += 1
            made.append((channel.place, streams.protect(channel.keys, channel.remote_index, channel.sent, packet)))
        for notice in self.notices:
            made.append(self.say(self.internet.consoles[0][1], NOTICES, bytes(4) + notice))
        self.out, self.notices = [], []
        return made

    def send_notices(self, world):
        """Sends what a test has given the presence server to tell."""
        for who, frame in self.sent_out(self.packed(), world.time):
            world.send(who.name, who.cable, frame, world.time)

    @property
    def wakes_at(self):
        return min((min(stream.due, web.due) for stream, web in self.streams.values() if not stream.over), default=NEVER)

    def wake(self, time):
        made = []
        for stream, web in self.streams.values():
            if stream.over or min(stream.due, web.due) > time:
                continue
            again = stream.due <= time      # nobody has confirmed it
            web.speak(stream, time)
            stream.push(time, again=again)
            made += self.packed()
        return self.sent_out(made, time)

    def hang_up(self, world, reason=0):
        """Ends all channels, as a server does that is about to stop."""
        for channel in list(self.channels.values()):
            for who, frame in self.sent_out([self.say(channel, CLOSE, struct.pack('<I', reason))], world.time):
                world.send(who.name, who.cable, frame, world.time)
        self.channels.clear()

    # ---- web requests

    def page(self, channel, service, request, time):
        self.asked.append((service, request.path))
        self.count += 1
        page = self.pages.get((service, request.path.partition('?')[0]))
        if page is None:
            self.wrong.append(f'service {service} has no page {request.path}')
            return streams.Answer(status=404)
        try:
            return streams.answer_or_fault([self.faults[self.count]], lambda: page(request, time)) if self.count in self.faults else page(request, time)
        except (ValueError, KeyError, IndexError, struct.error) as error:
            self.wrong.append(f'{request.path}: {type(error).__name__}: {error}')
            return streams.Answer(status=500)


def online(t, granted=(MATCHES, STATS, CONTENT, TEXTS, STORAGE, FILE_NAMES, MESSAGES, PRESENCE, PROBE, SIGNATURES, ARBITRATION, TEAMS,
                       FEEDBACK, SEARCHES), errors=(), home_router=HomeRouter):
    """Puts the online service on the cable, and a console. Returns the two servers. home_router: the class of the router."""
    accounts = {'player_one': (0x1001, b'key of the user!'), 'player_two': (0x1002, b'the second key!!'),
                'console': (0x2001, b'key of the box!!'), 'otherbox': (0x2002, b'key of the other')}
    ports = {service: (0, ARBITRATION_PORTS if service == ARBITRATION else FIRST_PORT + service) for service in granted}
    tickets = TicketHost(accounts, ports, DATE // 10000000, errors)
    tickets.serial_numbers.update({'000000000001': (console_key(), 'console'), '000000000002': (console_key(), 'otherbox')})
    services = ServiceHost(tickets)
    internet = Internet()
    router = home_router('home router', mac(0xfe), '192.0.2.254', 0)
    internet.add(router, '203.0.113.1')
    internet.add(tickets, TICKETS)
    internet.add(services, SERVICES)
    # the library prints a point and the domain of the console into each name, and this console has none
    names = [(name % ('', '')).lower() for name in in_the_executable('g_online_ticket_server_names')]
    t.world.add_machine(NameServer(mac(53), dict.fromkeys(names, [TICKETS])))
    t.world.add_machine(router)
    t.console('a')
    return tickets, services


# ---- for the runs

def sound(*servers):
    """No server has found anything wrong in what it was asked."""
    wrong = [text for server in servers for text in server.wrong]
    if wrong:
        raise Failed('the servers have found something wrong: ' + '; '.join(wrong))


def when(t, text, action, *arguments):
    """Lets the time pass until the console has noted a text once more; then the test does something at the server. The text has to come within a minute."""
    def count():
        return sum(text in note for note in t.world.notes('a'))
    before, end = count(), t.world.time + 60 * SECOND
    t.world.run(until=lambda world: count() > before or world.time > end)
    if count() == before:
        raise Failed(f'the console has not noted "{text}" within a minute')
    action(*arguments)
