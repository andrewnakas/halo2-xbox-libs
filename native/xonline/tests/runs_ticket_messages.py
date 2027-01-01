"""Runs about messages of Kerberos that no logon has (native/xonline/programs/ticket_messages.cpp). What the console writes is compared with the same
message in Python; what it reads is in forms that the rules of ASN.1 allow, though a careful server would not choose them."""
import hashlib
import struct

from consoles import Runs
from online_world import CONTENT, sound
from presence_server import with_presence
from streams import Answer
from ticket_server import message, number, record, text, value

run = Runs()
TICKET, AUTHENTICATOR, REPLY_PART, RECEIPT_PART, CREDENTIALS_PART, TGS_REQ, CREDENTIALS = 1, 2, 26, 27, 29, 12, 22        # numbers of tags in RFC 4120
TYPES = {TICKET: 29, REPLY_PART: 46, RECEIPT_PART: 34}          # what the library calls them
KEY, SECRET, FLAGS = b'a made-up key..\0', b'this would be encrypted'.ljust(40, b'\0'), bytes([0x50, 0x80, 0, 0])
REALM, OTHER_REALM = b'TICKETS.EXAMPLE', b'OTHER.EXAMPLE'
ADDRESSES = [(2, bytes([192, 0, 2, 1])), (2, bytes([192, 0, 2, 2]))]


# ---- parts of messages

def in_bytes(data):
    return value(4, data)


def bits(data):
    """Whole bytes of bits."""
    return value(3, b'\0' + data)


def many(entries):
    return value(0x30, b''.join(entries))


def typed(kind, data, first=0):
    """A number with bytes: a key, an address, or, with first=1, an item."""
    return record((first, number(kind)), (first + 1, in_bytes(data)))


def name(kind, *names):
    return record((0, number(kind)), (1, many(map(text, names))))


def moment(what):
    return value(24, what.encode())


def open_ended(tag, contents):
    """A value that does not tell its length: two zeros end it."""
    return bytes([tag, 0x80]) + contents + bytes(2)


PLAYER, SERVICE = name(1, b'player one'), name(2, b'service', b'host.example')
ENCRYPTED = record((0, number(23)), (1, number(3)), (2, in_bytes(SECRET)))
LIST_OF_ADDRESSES = many(typed(*a) for a in ADDRESSES)
PLAIN_TICKET = [(0, number(5)), (1, text(REALM)), (2, SERVICE), (3, ENCRYPTED)]
TICKETS = many([message(TICKET, *PLAIN_TICKET), message(TICKET, *PLAIN_TICKET, (4, many([typed(*ADDRESSES[1])])))])


# ---- what the console writes

FORWARDED_PART = message(CREDENTIALS_PART, (0, many([
    record((0, typed(23, KEY)), (1, text(OTHER_REALM)), (2, PLAYER), (3, bits(FLAGS)), (4, moment('20041109013015Z')), (5, moment('20041109023015.5+0330')),
           (6, moment('20041109033015.25+01')), (7, moment('20041109043015.125-0330')), (8, text(REALM)), (9, SERVICE), (10, LIST_OF_ADDRESSES)),
    record((0, typed(23, KEY)))])),
    (1, number(0x12345678)), (2, moment('20041109053015Z')), (3, number(123456)), (4, typed(*ADDRESSES[0])), (5, typed(*ADDRESSES[1])))
FORWARDED = message(CREDENTIALS, (0, number(5)), (1, number(CREDENTIALS)), (2, TICKETS), (3, ENCRYPTED))
BODY = record((0, bits(FLAGS)), (1, PLAYER), (2, text(REALM)), (3, SERVICE), (4, moment('20041109013015Z')), (5, moment('20041109023015Z')),
              (6, moment('20041109033015Z')), (7, number(-2)), (8, many([number(-133), number(23)])), (9, LIST_OF_ADDRESSES), (10, ENCRYPTED), (11, TICKETS))
REQUEST = value(0x60 + TGS_REQ, record((1, number(5)), (2, number(TGS_REQ)), (3, many(typed(*a, first=1) for a in ADDRESSES)), (4, BODY)))
PROOF = message(AUTHENTICATOR, (0, number(5)), (1, text(REALM)), (2, PLAYER), (3, typed(23, KEY)), (4, number(123456)), (5, moment('20041109013015Z')),
                (6, typed(23, KEY)), (7, number(0xfedcba98)), (8, LIST_OF_ADDRESSES))


# ---- what the console reads

NUMBERS = 5, 0x1234, 0x123456, 0x12345678, 0xfedcba98           # each takes one byte more

def answers():
    """(number of a tag, message): a part of an answer in which values come in parts, five receipts with small and large numbers, and a ticket."""
    key = record((0, number(23)), (1, open_ended(0x24, in_bytes(KEY[:5]) + in_bytes(b'') + in_bytes(KEY[5:]))))
    flags = value(0x23, value(3, bytes([3, 0xa8])) + value(3, bytes([4, 0x9f])) + value(3, bytes([0, 0x81, 0x7e])))        # 5 bits, 4 bits and 16
    yield REPLY_PART, open_ended(0x60 + REPLY_PART, open_ended(0x30, b''.join(value(0xa0 + place, member) for place, member in (
        (0, key), (1, many([record((0, number(0)), (1, moment('2004110901.5Z')))])), (2, number(0x77)), (3, moment('200411090130,25Z')), (4, flags),
        (5, moment('20041109023015.5Z')), (6, moment('20041109033015.1234+0230')), (7, moment('2004110904-05')), (8, moment('200411090530-0330')),
        (9, text(REALM)), (10, SERVICE), (11, LIST_OF_ADDRESSES), (12, many(typed(*a, first=1) for a in ADDRESSES))))))
    for n in NUMBERS:
        yield RECEIPT_PART, message(RECEIPT_PART, (0, moment('20041109013015Z')), (1, number(99)), (3, number(n)))
    yield TICKET, message(TICKET, *PLAIN_TICKET, (4, LIST_OF_ADDRESSES))


def page(request, time):
    return Answer(b''.join(struct.pack('<II', TYPES[tag], len(data)) + data + bytes(-len(data) % 4) for tag, data in answers()))


READ = ('type 46: 0', 'the part of an answer: f8, nonce 77, realm TICKETS.EXAMPLE, server service', 'its key: ' + KEY.hex(), 'bits: 25',
        'they are: acc0bf00', 'the last request: 2004-11-9 1:30:0 and 0 ms, UTC 1', 'the logon: 2004-11-9 2:30:15 and 500 ms, UTC 1',
        'from: 2004-11-9 3:30:15 and 123 ms, UTC 0, offset 150', 'until: 2004-11-9 4:0:0 and 0 ms, UTC 0, offset -300',
        'at the latest: 2004-11-9 5:30:0 and 0 ms, UTC 0, offset -210', 'the key is good until: 2004-11-9 1:30:15 and 0 ms, UTC 1',
        'an address: of the type 2', 'its bytes: c0000201', 'an address: of the type 2', 'its bytes: c0000202', *['an item: of the type 2'] * 2,
        *(f'number {n:x}' for n in NUMBERS), 'a ticket: 80, version 5, realm TICKETS.EXAMPLE', 'its data: ' + SECRET.hex(),
        'an extension: of the type 2', 'its bytes: c0000201', 'an extension: of the type 2', 'its bytes: c0000202')


# ---- the packed encoding rules of ASN.1 (PER), which count in bits

DATE = f'{9:05b}{11:04b}{2004:012b}'.ljust(24, '0')


def copies():
    """What the program makes of its copies: up to 40 bits, from and to each place in a byte."""
    source = ''.join(f'{i * 0x35 + 0x9b & 0xff:08b}' for i in range(8))
    lines = (('0' * to + source[at:at + count]).ljust(64, '0') for to in range(8) for at in range(8) for count in range(41))
    return b''.join(int(line, 2).to_bytes(8, 'big') for line in lines)


PACKED = ('packed, type 0: 0', f'the message: {int(DATE, 2):x}', 'it is read: 0', 'day 9, month 11, year 2004', 'packed, type 1: 0',
          f'the message: 03{int(DATE, 2):x}', 'packed, type 1: -1004', 'packed, type 2: 0', 'the message: 00', 'it is read: 0',
          'their digest: ' + hashlib.sha1(copies()).hexdigest())


def notes_of(what, data):
    """How the program notes a message: its length, then 200 bytes in each line."""
    return [f'{what}: 0, {len(data)} bytes'] + ['they are: ' + data[at:at + 200].hex() for at in range(0, len(data), 200)]


@run
def ticket_messages(t):
    """Four messages with everything that may be in them, seven that are read, and a date in 21 bits."""
    tickets, services, presence = with_presence(t)
    services.pages[CONTENT, '/made-up/messages'] = page
    t.run(200)
    sound(tickets, services)
    t.expect('a', *notes_of('what goes with forwarded tickets', FORWARDED_PART), *notes_of('forwarded tickets', FORWARDED),
             *notes_of('a request with everything', REQUEST), *notes_of('a proof with everything', PROOF), *READ, *PACKED, 'still in use: 0')


# as in test_xonline.py
FAULTS = [
    ('kerberos_write.cpp', 'WRITE_LIST(CONTEXT(11), s_kerberos_ticket_list', 'WRITE_LIST(CONTEXT(10), s_kerberos_ticket_list',
     'the further tickets of a request have the number of another member'),
    ('kerberos_read.cpp', 'value->present[0] |= k_part_has_items;', ';', 'the items of an answer do not count as there'),
    ('asn1_time.cpp', 'second = value / k_minute_parts;', '', 'of a fraction of a minute the seconds are lost'),
    ('asn1_coder.cpp', 'from_bit -= to_bit;', 'from_bit = 0;', 'bits are copied from the wrong place'),
    ('asn1_time.cpp', 'time->offset / 60 * 100 + time->offset % 60);', 'time->offset);', 'an offset with minutes counts in minutes, not in hours and minutes'),
]
