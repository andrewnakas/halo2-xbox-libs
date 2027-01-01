"""Runs of the network library with servers that say nothing, refuse, or want something else, and with a cable that is pulled out at a bad moment."""
import struct

from consoles import Failed, Runs, mac
from machines import (ACK, DISCOVER, EVERYBODY, LEASE_TIME, MASK, MESSAGE, NAK, NAME_SERVER, OPTIONS, REQUEST, ROUTER, SERVER, DhcpServer, Neighbor, address,
                      dhcp_options)
from ppp_server import (ADDRESSES, COOKIE, DIGEST, ECHO, END_OF_TAGS, LINK, OF_THE_CONSOLE, OFFER, OPEN, OPENED, REJECT, RELAY, SEARCH, SERVER_NAME,
                        SERVICE, WHO_IS_THERE, PppServer, made_of, options_of)
from world import NEVER, SECOND

run = Runs()
HOST_NAME, OVERLOAD = 12, 52                               # options of DHCP. The second one says where more options stand:
IN_FILE, IN_NAME = 1, 2                                    # in the field for the name of a file, and in that for the name of the server
END, ASKS_TO_END, UNKNOWN_CODE = 0xa7, 5, 12               # code of the search that ends a session; codes of LINK
SIZE, METHOD, MAGIC = 1, 3, 5                              # options of LINK, see PppServer.wants
MICROSOFTS = b'\xc2\x23\x80'                               # a way to prove the password that the console does not know
USERS = {'player': 'made up'}


# ---- the address

class LazyServer(DhcpServer):
    """A DHCP server that does not answer some kinds of messages, and that refuses all requests from `refuses_from` on."""

    def __init__(self, *settings, ignores=(), refuses_from=NEVER, **more):
        super().__init__(mac(67), *settings, **more)
        self.ignores, self.refuses_from, self.now = ignores, refuses_from, 0

    def receive_ip(self, frame, time):
        self.now = time
        return super().receive_ip(frame, time)

    def decide(self, kind, owner, wanted):
        if kind in self.ignores:
            return None, None
        if kind == REQUEST and self.now >= self.refuses_from:
            return NAK, bytes(4)
        return super().decide(kind, owner, wanted)


@run
def nobody_lends(t):
    """There is no DHCP server, and this console may not choose an address itself."""
    t.console('a', program='address_from_a_server')
    t.run(200)
    t.expect('a', 'address 0.0.0.0,', 'still in use: 0')


@run
def lease_never_confirmed(t):
    """The server offers an address, but never answers the request for it."""
    t.world.add_machine(LazyServer(['192.0.2.1'], ignores=(REQUEST,)))
    t.console('a', program='address_from_a_server')
    t.console('b', program='address')
    t.run(400)
    t.expect('a', 'address 0.0.0.0,', 'still in use: 0')
    t.expect('b', 'address 169.254.', 'still in use: 0')


@run
def lease_of_the_last_time(t):
    """At the second start the server is gone: the console has kept its lease, asks for it in vain, and uses it."""
    t.world.add_machine(LazyServer(['192.0.2.1'], seconds=20000, silent_from=2 * SECOND))
    t.console('a', program='lease')
    t.run(900)
    t.expect('a', 'address 192.0.2.1,', 'still in use: 0', 'address 192.0.2.1,', 'address 192.0.2.1,', 'still in use: 0')


@run
def lease_taken_meanwhile(t):
    """While the console was switched off another machine has taken the address of its lease."""
    server = LazyServer(['192.0.2.1'], seconds=20000)
    t.world.add_machine(server)
    t.console('a', program='lease')
    t.world.run(until=lambda world: any('still in use' in note for note in world.notes('a')))
    t.world.add_machine(Neighbor('neighbor', mac(9), '192.0.2.1'))
    server.lent, server.offers = {}, [bytes([192, 0, 2, 8])]
    t.run(900)
    t.expect('a', 'address 192.0.2.1,', 'address 192.0.2.8,', 'still in use: 0')


@run
def renewal_refused(t):
    """The server lends an address for 20 minutes, and refuses to renew it after ten. The console keeps the address, but no longer counts it as one that a
    server has given: the kind, k_own_..., has the bit k_own_other in place of k_own_dhcp."""
    t.world.add_machine(LazyServer(['192.0.2.1'], refuses_from=60 * SECOND))
    t.console('a', program='lease_ends')
    t.run(1500)
    kept = 'address 192.0.2.1, mask 255.255.255.0, router 192.0.2.254, name server 192.0.2.53, kind '
    t.expect('a', kept + '68', kept + '62', 'still in use: 0')


class ForgetfulServer(DhcpServer):
    """A DHCP server that confirms another address when it is asked for more time the first time. names: what the console has called itself in each message."""

    def __init__(self):
        super().__init__(mac(67), ['192.0.2.1'])
        self.names, self.answers = [], ['192.0.2.1', '192.0.2.2']

    def answer_to(self, message, answer, given, lends):
        self.names.append(dhcp_options(message).get(HOST_NAME))
        if answer == ACK and self.answers:
            given = address(self.answers.pop(0))
        return super().answer_to(message, answer, given, lends)


@run
def lease_with_a_name(t):
    """The console tells the DHCP server its name. After half of the lease the server confirms an address that the console has not asked for. The console does
    not take it: it asks once more, and goes on with its own."""
    server = ForgetfulServer()
    t.world.add_machine(server)
    t.console('a')
    t.run(1200)
    if server.names != [b'living-room'] * 4:               # one search, and three requests
        raise Failed(f'the server has heard the names {server.names}')
    t.expect('a', 'address 192.0.2.1,', 'address 192.0.2.1,', 'still in use: 0')


class OddServer(DhcpServer):
    """A DHCP server that first offers what no machine can have as its address, and then puts most of its options into the two fields for a file and for its own
    name, or all of them into one. RFC 2131 lets it do so when they are free, and an option says that it has."""

    def __init__(self, fields=IN_FILE | IN_NAME):
        super().__init__(mac(67), ['224.0.0.1', '192.0.2.1'])
        self.fields = fields
        self.kinds = []                                    # of the messages that have come

    def decide(self, kind, owner, wanted):
        self.kinds.append(kind)
        if self.kinds.count(DISCOVER) == 2:
            self.offers = self.offers[-1:]
        return super().decide(kind, owner, wanted)

    def answer_to(self, message, answer, given, lends):
        options = dhcp_options(super().answer_to(message, answer, given, lends))
        made = super().answer_to(message, answer, given, lends)[:OPTIONS]

        def row(*numbers):
            return b''.join(bytes([number, len(options[number])]) + options[number] for number in numbers) + b'\xff'
        file, name = {IN_FILE: (row(MASK, ROUTER, NAME_SERVER), b''), IN_NAME: (b'', row(MASK, ROUTER, NAME_SERVER))}.get(
            self.fields, (row(MASK, ROUTER), row(NAME_SERVER)))
        options[OVERLOAD] = bytes([self.fields])
        return made[:44] + name.ljust(64, b'\0') + file.ljust(128, b'\0') + made[236:] + row(MESSAGE, SERVER, *[LEASE_TIME] * lends, OVERLOAD)


@run
def lease_odd_offers(t):
    """The first offer of the DHCP server has an address that cannot be: the console asks again. In all answers most options stand in other places than
    usual."""
    server = OddServer()
    t.world.add_machine(server)
    t.console('a', program='address_from_a_server')
    t.run(200)
    t.expect('a', 'address 192.0.2.1, mask 255.255.255.0, router 192.0.2.254, name server 192.0.2.53', 'still in use: 0')
    if server.kinds != [DISCOVER, DISCOVER, REQUEST]:
        raise Failed(f'the server has heard {server.kinds}')


def lease_from_one_field(t, field):
    t.world.add_machine(OddServer(field))
    t.console('a', program='address_from_a_server')
    t.run(200)
    t.expect('a', 'address 192.0.2.1, mask 255.255.255.0, router 192.0.2.254, name server 192.0.2.53', 'still in use: 0')


@run
def lease_options_in_the_file(t):
    """The answers of the DHCP server have most options in the field for a file."""
    lease_from_one_field(t, IN_FILE)


@run
def lease_options_in_the_name(t):
    """The answers of the DHCP server have most options in the field for its own name."""
    lease_from_one_field(t, IN_NAME)


@run
def impossible_settings(t):
    """Fixed settings in which a name server, the address, the mask, the router or the hardware address cannot be."""
    t.console('a')
    t.run(60)
    fixed = 'address 192.0.2.1, mask 255.255.255.0, router 192.0.2.254, name server '
    t.expect('a', 'the name server cannot be', fixed + '0.0.0.0', 'the address cannot be', 'address 0.0.0.0', 'the mask cannot be', fixed + '192.0.2.53',
             'the router cannot be', 'address 192.0.2.1, mask 255.255.255.0, router 0.0.0.0', 'the hardware address cannot be', fixed + '192.0.2.53',
             'still in use: 0')


@run
def lease_lists(t):
    """Keep four distinct routers and name servers in order of preference (RFC 2132)."""
    server = LazyServer(['192.0.2.1'])
    server.router = b''.join(address(f'192.0.2.{n}') for n in (254, 254, 253, 252, 251))
    server.name_server = b''.join(address(f'192.0.2.{n}') for n in (53, 54, 53, 55, 56))
    t.world.add_machine(server)
    t.console('a', program='address_from_a_server')
    t.run(60)
    t.expect('a', 'routers 192.0.2.254 192.0.2.253 192.0.2.252 192.0.2.251', 'servers 192.0.2.53 192.0.2.54 192.0.2.55 192.0.2.56')


@run
def impossible_leases(t):
    """Only a valid lease that has begun and has yet to expire lets the console skip discovery."""
    server = LazyServer(['192.0.2.1'], seconds=20000)
    t.world.add_machine(server)
    t.console('a')
    t.run(200)
    t.expect('a', 'a lease in which this cannot be: nothing', *['address 192.0.2.1,', 'still in use: 0'] * 11)
    kinds = [data[42 + OPTIONS + 2] for _, data in t.packets('a', lambda frame: frame[23] == 17 and frame[36:38] == b'\0\x43')]
    if kinds != [REQUEST] + [DISCOVER, REQUEST] * 10:
        raise Failed(f'the console has sent {kinds}')


@run
def tested_address_alone(t):
    """The test of a fixed address, and the router that the settings name is not there."""
    t.console('a', program='tested_address')
    t.run(60)
    t.expect('a', 'address 192.0.2.1,', 'still in use: 0')


@run
def tested_address_taken(t):
    """The test of a fixed address that another machine has already."""
    t.world.add_machine(Neighbor('neighbor', mac(9), '192.0.2.1'))
    t.console('a', program='tested_address')
    t.run(60)
    t.expect('a', 'address 0.0.0.0,', 'still in use: 0')


@run
def informed_by_nobody(t):
    """The address is fixed, and no server tells the name servers."""
    t.console('a', program='informed')
    t.run(60)
    t.expect('a', 'address 192.0.2.1, mask 255.255.255.0, router 192.0.2.254, name server 0.0.0.0', 'still in use: 0')


# ---- PPP over Ethernet

def tags_of(data):
    """The parts of a message of the search: a list of (tag, value)."""
    found, at = [], 0
    while at < len(data):
        tag, size = struct.unpack_from('>HH', data, at)
        found.append((tag, data[at + 4:at + 4 + size]))
        at += 4 + size
    return found


class StubbornServer(PppServer):
    """A PPP server that does not do at once what the console wants.

    opens_from: before this time it gives no session. refuses: the options of the console that it does not know, as pairs (protocol, option). methods: it requests
    only the first method, or none for an empty list. same_number: it first has the number for its packets
    that the console has. says: what it says on its own once the connection stands, as (time, packet). services: what it offers; without any, what the
    console wants."""

    def __init__(self, *settings, name='ppp server', called=b'made-up', services=(), opens_from=0, refuses=(), methods=(b'\xc2\x23\x05',), same_number=False,
                 says=(), **more):
        super().__init__(*settings, **more)
        self.name, self.called, self.services, self.opens_from, self.refuses, self.methods = name, called, services, opens_from, refuses, list(methods)
        self.same_number, self.says, self.time = same_number, list(says), 0
        self.wants = [(SIZE, struct.pack('>H', 1492)), *((METHOD, method) for method in self.methods[:1]), (MAGIC, b'\x01\x02\x03\x04')]

    @property
    def due(self):
        return self.says[0][0] if self.says and hasattr(self, 'console') else NEVER

    def wake(self, time):
        return [(self, self.console + self.mac + self.says.pop(0)[1](self))]

    def receive(self, frame, time):
        self.time = time
        return super().receive(frame, time) if frame[:6] in (self.mac, EVERYBODY) else []

    def search(self, code, data):
        if code == OPEN and self.time < self.opens_from:
            return []
        answers = super().search(code, data)
        if code != WHO_IS_THERE:
            return answers
        kept = [(tag, value) for tag, value in tags_of(data) if tag not in (SERVICE, SERVER_NAME) or tag == SERVICE and not self.services]
        made = b''.join(struct.pack('>HH', tag, len(value)) + value
                        for tag, value in (*kept, *((SERVICE, service) for service in self.services), (SERVER_NAME, self.called), (COOKIE, b'cookie')))
        return [answers[0][:6] + struct.pack('>H', len(made)) + made]

    def options(self, protocol, code, number, data):
        asked = options_of(data)
        if code == 1:
            unknown = [option for option in asked if (protocol, option[0]) in self.refuses]
            if unknown:
                return [self.control(protocol, REJECT, made_of(unknown), number)]
            if protocol == LINK and self.same_number:
                self.wants[-1] = MAGIC, dict(asked)[MAGIC]
        elif code == 3 and protocol == LINK:                   # the console wants other values
            changes = dict(asked)
            self.same_number = False
            self.wants = [(kind, changes.get(kind, value)) for kind, value in self.wants]
            return [self.control(LINK, 1, made_of(self.wants))]
        answers = super().options(protocol, code, number, data)
        return [answer for answer in answers if self.methods or answer[8:10] != struct.pack('>H', DIGEST)]


class OddOffers(StubbornServer):
    """Sends several incomplete or invalid replies before the expected one (RFC 2516). The expected offer lists two services, the first unnamed.
    It has no cookie. The relay tag must come back in the request."""
    def search(self, code, data):
        ours = [(tag, value) for tag, value in tags_of(data) if tag == OF_THE_CONSOLE]
        name, any_service = (SERVER_NAME, b'made-up'), (SERVICE, b'')
        if code == WHO_IS_THERE:
            kind, session, right = OFFER, 0, [*ours, any_service, (SERVICE, b'games'), name, (RELAY, b'a relay'), (END_OF_TAGS, b'')]
            odd = [(0x99, right), (0, [any_service, name]), (0, [*ours, name]), (0, [*ours, any_service]), (0, [(OF_THE_CONSOLE, b'xx'), any_service, name]),
                   (0, [(OF_THE_CONSOLE, b'xxxx'), any_service, name])]
            first = [self.control(LINK, ECHO, b'\x01\x02\x03\x04')]          # of a session that the console does not have
        elif code == OPEN:
            kind, session, right = OPENED, self.session, [*ours, any_service]
            if (RELAY, b'a relay') not in tags_of(data):
                raise Failed('the tag of the relay does not come back')
            odd, first = [(0, right), (session, [any_service])], []
        else:
            return []
        packets = []
        for number, tags in (*odd, (session, right)):
            made = b''.join(struct.pack('>HH', tag, len(value)) + value for tag, value in tags)
            packets.append(struct.pack('>HBBHH', SEARCH, 0x11, kind, number, len(made)) + made)
        return first + packets


@run
def ppp_odd_offers(t):
    """The console waits for an offer in which everything is right."""
    t.world.add_machine(OddOffers(mac(80), USERS, {}))
    t.console('a', program='ppp')
    t.run(600)
    t.expect('a', 'address 203.0.113.7,', 'after 1 minutes: 203.0.113.7', 'still in use: 0')
    ended = [struct.unpack_from('>H', data, 16)[0] for _, data in t.packets('a') if data[15] == END and data[12:14] == struct.pack('>H', SEARCH)]
    if ended[:1] != [0x1234]:
        raise Failed(f'the console has ended the sessions {ended}')


@run
def ppp_opens_late(t):
    """The server makes offers, but gives a session only after a while, when the console has begun to search again."""
    t.world.add_machine(StubbornServer(mac(80), USERS, {}, opens_from=20 * SECOND))
    t.console('a', program='ppp')
    t.run(600)
    t.expect('a', 'address 203.0.113.7,', 'still in use: 0')


@run
def ppp_bargains(t):
    """The server does not know the options of the console, wants another way to prove the password and rejects the proposed magic number. Later it asks for a sign
    of life, says something that the console does not know, and ends the link."""
    says = ((100 * SECOND, lambda server: server.control(LINK, ECHO, b'\x01\x02\x03\x04made up')),
            (101 * SECOND, lambda server: server.control(LINK, UNKNOWN_CODE, b'made up')),
            (102 * SECOND, lambda server: server.control(LINK, ASKS_TO_END, b'')))
    t.world.add_machine(StubbornServer(mac(80), USERS, {}, refuses=((LINK, SIZE), (LINK, MAGIC)), methods=(MICROSOFTS,), says=says))
    t.console('a', program='ppp')
    t.run(600)
    t.expect('a', 'address 203.0.113.7,', 'after 1 minutes: 203.0.113.7', 'after 2 minutes: 0.0.0.0', 'still in use: 0')


@run
def ppp_same_number(t):
    """The server has the same random number for its packets as the console, which asks it for another one."""
    t.world.add_machine(StubbornServer(mac(80), USERS, {}, same_number=True))
    t.console('a', program='ppp')
    t.run(600)
    t.expect('a', 'address 203.0.113.7,', 'still in use: 0')


@run
def ppp_without_password(t):
    """The server wants no password, and knows no name servers."""
    t.world.add_machine(StubbornServer(mac(80), USERS, {}, refuses=((ADDRESSES, 0x81), (ADDRESSES, 0x83)), methods=()))
    t.console('a', program='ppp')
    t.run(600)
    t.expect('a', 'address 203.0.113.7, mask 0.0.0.0, router 0.0.0.0, name server 0.0.0.0', 'still in use: 0')


@run
def ppp_gives_no_address(t):
    """The server gives no address."""
    t.world.add_machine(StubbornServer(mac(80), USERS, {}, refuses=((ADDRESSES, 3),)))
    t.console('a', program='ppp')
    t.run(600)
    t.expect('a', 'address 0.0.0.0,', 'still in use: 0')


@run
def ppp_wrong_plain_password(t):
    """The server wants the password as it is, and refuses it."""
    t.world.add_machine(PppServer(mac(80), {'player': 'another one'}, {}, plain=True))
    t.console('a', program='ppp')
    t.run(500)
    t.expect('a', 'address 0.0.0.0,', 'still in use: 0')


@run
def ppp_chosen(t):
    """Of three servers one has another service and one another name. The third one is taken, and hears first that a session of the last time has ended. After
    40 seconds it ends the new one."""
    ends = (40 * SECOND, lambda server: struct.pack('>HBBHH', SEARCH, 0x11, END, server.session, 0)),
    t.world.add_machine(StubbornServer(mac(80), USERS, {}, name='other service', called=b'the right one', services=(b'films',)))
    t.world.add_machine(StubbornServer(mac(81), USERS, {}, name='other name', called=b'somebody else', services=(b'games',)))
    t.world.add_machine(StubbornServer(mac(82), USERS, {}, called=b'the right one', services=(b'films', b'games'), says=ends))
    t.console('a')
    t.run(200)
    t.expect('a', 'address 203.0.113.7,', 'still in use: 0')
    ended = [struct.unpack_from('>H', data, 16)[0] for _, data in t.packets('a') if data[:6] == mac(82) and data[15] == END]
    if ended != [0x7777, 0x1234]:
        raise Failed(f'the console has ended the sessions {ended}')


# ---- calls that have to fail

@run
def calls_too_early(t):
    """A program makes all calls before it starts the network, then before it starts the sockets, and then with a socket that it has closed."""
    t.console('a')
    t.run(100)
    t.expect('a', 'without a network', 'XNetXnAddrToInAddr: 10093', 'sendto: -1, error 10093', 'without sockets', 'XNetXnAddrToInAddr: 0',
             'sendto: -1, error 10093', 'with a socket that is closed', 'sendto: -1, error 10038', 'still in use: 0')


@run
def network_without_memory(t):
    """The network starts and does a little of everything, again and again, each time with memory for one piece more."""
    t.console('a')
    t.run(600)
    t.expect('a', '0 pieces: start 10055', 'pieces: start 0', 'sockets 0 0, sent 0 (1200)', 'a name 0, a key 0, listening 0, measuring 0')


@run
def full_tables(t):
    """The tables of keys, channels and sockets are full, and a place is free again when one goes."""
    t.console('a')
    t.run(60)
    t.expect('a', 'key 7: 0', 'key 8: 10102', 'the same once more: 10037', 'the console itself: 0', 'its address: 127.0.0.1', 'channel 16: 10102',
             'now there is a place: 0, a new address: 1', 'the closed one: 10022', 'its last channel: 10022', '32 sockets, then error 10055', 'still in use: 0')


@run
def connects_in_vain(t):
    """Streams that cannot be: places that nobody has, a socket that listens, two streams between the same ports. A socket whose connection was refused may try
    another place, but as in the original not the same one again: the library takes the socket itself for an old stream to there."""
    t.two()
    t.run(300)
    t.expect('b', *[f'{place}: -1, error 10049' for place in ('to port 0', 'to no address', 'to everybody', 'to a group', 'to this console by another name')],
             'with a socket that listens: -1, error 10022', 'without waiting: -1, error 10035', 'while that goes on: -1, error 10037',
             'from the same port to the same place: -1, error 10048', 'where nobody listens: -1, error 10061', 'there again: -1, error 10048',
             'where somebody listens: 0', 'still in use: 0')


@run
def probes_in_vain(t):
    """The way to several consoles is measured: one is the console itself, one does not want that, one is not there, and one has a wrong kind of key."""
    t.two()
    t.run(120)
    t.expect('b', 'it is given up: 0', '0: flags', '2: flags', 'XNetQosRelease: 0', '1: flags', 'XNetQosRelease: 0', 'still in use: 0')
