"""A made-up ticket server and a made-up service, by the public descriptions of Kerberos: RFC 4120 for the messages, which are records in ASN.1, and RFC
4757 for the encryption. This is a second version of what src/xonline/kerberos*.cpp and asn1_*.cpp do, written the other way round: it reads the requests
and writes the answers. What it expects of a request it looks up there, and a request in which something is wrong gets no answer.

The parts that only this library has (the items from 0xc9 on) are written from its comments."""
import datetime
import hashlib
import hmac
import struct

AS_REQ, AS_REP, TGS_REQ, TGS_REP, AP_REQ, AP_REP, ERROR = 10, 11, 12, 13, 14, 15, 30
PREAUTHENTICATION_REQUIRED, CLOCK_IS_WRONG = 25, 37
END = b'20370913024805Z'                    # as tickets for the longest time have it


# ---- ASN.1: a value is a tag, a length and the contents

def value(tag, contents):
    length = len(contents)
    size = bytes([length]) if length < 0x80 else bytes([0x80 + (length.bit_length() + 7) // 8]) + length.to_bytes((length.bit_length() + 7) // 8, 'big')
    return bytes([tag]) + size + contents


def number(n):
    return value(2, n.to_bytes(n.bit_length() // 8 + 1, 'big', signed=True))


def text(t):
    return value(27, t)


def record(*members, tag=0x30):
    """members: each (number of the member, its value), in this order."""
    return value(tag, b''.join(value(0xa0 + place, member) for place, member in members))


def message(kind, *members):
    return value(0x60 + kind, record(*members))


def parts(data):
    """The values that lie one after the other: a list of (tag, contents)."""
    found, at = [], 0
    while at < len(data):
        tag, length = data[at], data[at + 1]
        at += 2
        if length & 0x80:
            count = length & 0x7f
            length = int.from_bytes(data[at:at + count], 'big')
            at += count
        found.append((tag, data[at:at + length]))
        at += length
    return found


def in_parts(data):
    """The same values in another form that ASN.1 allows (X.690): each string and each time in two parts, that of bits without its length, but with two zeros at
    its end. Kerberos asks for the shortest form, but the library reads this one as well."""
    made = b''
    for tag, contents in parts(data):
        half = len(contents) // 2
        if tag & 0x20:
            made += value(tag, in_parts(contents))
        elif tag == 3 and half > 1:         # in front of the bits of each part stands how many of its last byte do not count
            made += bytes([0x23, 0x80]) + value(3, b'\0' + contents[1:half]) + value(3, contents[:1] + contents[half:]) + bytes(2)
        elif tag in (4, 24, 27) and half:
            made += value(tag | 0x20, value(4, contents[:half]) + value(4, contents[half:]))
        else:
            made += value(tag, contents)
    return made


def members(contents):
    """The members of a record by their numbers, each without its own tag. contents: of the record."""
    return {place - 0xa0: parts(member)[0][1] for place, member in parts(contents)}


def opened(message):
    """The members of a message, which is a record in a value with a tag of its own."""
    return members(parts(parts(message)[0][1])[0][1])


def opened_record(data):
    return members(parts(data)[0][1])


def as_number(contents):
    return int.from_bytes(contents, 'big', signed=True)


# ---- the encryption of RFC 4757: RC4, with a key from the checksum of the data

def rc4(key, data):
    s, j = list(range(256)), 0
    for i in range(256):
        j = j + s[i] + key[i % len(key)] & 0xff
        s[i], s[j] = s[j], s[i]
    out, i, j = bytearray(), 0, 0
    for b in data:
        i = i + 1 & 0xff
        j = j + s[i] & 0xff
        s[i], s[j] = s[j], s[i]
        out.append(b ^ s[s[i] + s[j] & 0xff])
    return bytes(out)


def digest(key, data, kind=hashlib.md5):
    return hmac.new(key, data, kind).digest()


def encrypt(key, use, data):
    use_key, plain = digest(key, struct.pack('<I', use)), b'confound' + data        # eight bytes in front, random ones in a real server
    checksum = digest(use_key, plain)
    return checksum + rc4(digest(use_key, checksum), plain)


def decrypt(key, use, data):
    use_key = digest(key, struct.pack('<I', use))
    plain = rc4(digest(use_key, data[:16]), data[16:])
    if digest(use_key, plain) != data[:16]:
        raise ValueError(f'a wrong key or a wrong checksum (use {use:#x})')
    return plain[8:]


def signature(key, use, data):
    """The checksum of RFC 4757, which this library also takes to make one key of another."""
    return digest(digest(key, b'signaturekey\0'), hashlib.md5(struct.pack('<I', use) + data).digest())


def encrypted(key, use, data):
    return record((0, number(23)), (2, value(4, encrypt(key, use, data))))


# ---- the servers

class Tickets:
    """What the servers for tickets know, and how they answer. accounts: name of the account -> (its number, its key). granted: number of a service ->
    (result, port). errors: name of an account -> what its first requests get in place of a ticket: PREAUTHENTICATION_REQUIRED comes with data that have to
    come again, CLOCK_IS_WRONG sets the clock."""
    address, limits = bytes([192, 0, 2, 88]), 0x00280400               # of the services; how much a console may send
    title = b'Title=0x12345678 TitleVersion=3\0'
    about_users = 0, 1, 2, 3, 4, 5, 6, 7    # the results of the four users, then their flags
    status = 0                              # what the ticket for the services says about all of it: an error ends the logon
    errors_in_full = False                  # whether an error repeats who has asked, and when, which RFC 4120 leaves to the server
    writes = staticmethod(bytes)            # the form of the messages: in_parts, or as they are
    life = None                             # for how many seconds a ticket is good, None = until END. It counts from five minutes before the server's time

    def __init__(self, accounts, granted, now, errors=()):
        self.accounts, self.granted, self.now, self.errors = accounts, granted, now, dict(errors)
        self.serial_numbers = {}            # of consoles that get an account: serial number -> (own key of the console, name of the account)
        self.secret = b'only servers know'  # tickets are encrypted with it
        self.count = 0                      # of the requests so far
        self.refuses = ()                   # (first, last, code): the answers to the requests from `first` to `last` are this error, None = there are none
        self.data_wanted, self.tickets, self.wrong = '', {}, []             # data_wanted: name of the account whose next request has to have data

    def answer(self, message):
        """The answer to a request, or None if something is wrong in it."""
        self.count += 1
        try:
            if self.refuses and self.refuses[0] <= self.count <= self.refuses[1]:
                request = opened(message)
                return None if self.refuses[2] is None else self.writes(self.error(self.refuses[2], self.items(request, members(request[4]))[1]))
            return self.writes({AS_REQ: self.first_ticket, TGS_REQ: self.services_ticket, AP_REQ: self.show_ticket}[message[0] - 0x60](message))
        except (ValueError, KeyError, IndexError, struct.error) as error:
            self.wrong.append(f'{type(error).__name__}: {error}')
            return None

    def expect(self, what, right):
        if not right:
            raise ValueError(what)

    def time(self, more=0):
        """The time of the server as a text, some seconds later or earlier."""
        return (datetime.datetime(1601, 1, 1) + datetime.timedelta(seconds=self.now + more)).strftime('%Y%m%d%H%M%SZ').encode()

    def error(self, code, nonce, data=None):
        more = [(12, value(4, data))] if data else []
        whose = [(7, text(b'TICKETS.EXAMPLE')), (8, self.name_of(1, b'player_one'))] if self.errors_in_full else []
        when = [(2, value(24, self.time(-1))), (3, number(125000))] if self.errors_in_full else []
        return message(ERROR, (0, number(5)), (1, number(ERROR)), *when, (4, value(24, self.time())), (5, number(250000)), (6, number(code)), *whose,
                       (9, text(b'TICKETS.EXAMPLE')), (10, self.name_of(2, b'krbtgt')), (11, text(nonce)), *more)

    def name_of(self, kind, *names):
        return record((0, number(kind)), (1, value(0x30, b''.join(text(name) for name in names))))

    def ticket(self, realm, service, key):
        inside = encrypt(self.secret, 2, key)
        self.tickets[inside] = key
        sealed = record((0, number(23)), (1, number(3)), (2, value(4, inside)))
        return value(0x61, record((0, number(5)), (1, text(realm)), (2, self.name_of(2, *service)), (3, sealed)))

    def items(self, request, body):
        """The items in front of a request, by their numbers, and the nonce of the request as four bytes, the low one first."""
        found = [members(item) for _, item in parts(request[3])]
        return {as_number(item[1]): item[2] for item in found}, struct.pack('<i', as_number(body[7]))

    def key_of(self, ticket):
        """The key that belongs to a ticket. ticket: its contents, a record."""
        return self.tickets[members(members(ticket)[3])[2]]

    def versions(self, items, key, nonce):
        told = items[0xce]
        self.expect('the digest of the versions', digest(signature(key, 0x402, nonce), told[20:], hashlib.sha1) == told[:20])
        self.expect('the text of the versions', self.title in told)

    def reply(self, kind, part_kind, realm, client, ticket, reply_key, nonce, key, item):
        part = message(part_kind, (0, record((0, number(23)), (1, value(4, key)))), (1, value(0x30, record((0, number(0)), (1, value(24, self.time()))))),
                       (2, number(struct.unpack('<i', nonce)[0])), (4, value(3, bytes(5))), (5, value(24, self.time())), (6, value(24, self.time(-300))),
                       (7, value(24, END if self.life is None else self.time(self.life))), (9, text(b'TICKETS.EXAMPLE')),
                       (10, self.name_of(2, b'krbtgt', b'TICKETS.EXAMPLE')))
        front = [(2, value(0x30, record((1, number(item[0])), (2, value(4, item[1])))))] if item else []
        return message(kind, (0, number(5)), (1, number(kind)), *front, (3, text(realm)), (4, client), (5, ticket),
                       (6, encrypted(reply_key, 8, self.writes(part))))

    # ---- the three kinds of requests

    def first_ticket(self, request):
        """Who asks is proved by the time, encrypted with the key of the account, and by digests of the name."""
        request = opened(request)
        body = members(request[4])
        items, nonce = self.items(request, body)
        (_, client), = parts(members(body[1])[1])
        name, _, domain = client.decode().partition('@')
        new_account = None
        if name in self.serial_numbers:
            key, new_account = self.serial_numbers[name]
            self.expect('the domain', domain == '')
        else:
            _, key = self.accounts[name]
            self.expect('the domain', domain == 'names.example')
        # a user's name has a space where the request has a low line
        padded = name.upper().replace('_', ' ').encode().ljust(16, b'\0')
        self.expect('the key proof', items[0xcc][8:28] == digest(key, padded, hashlib.sha1))
        self.expect('the time in the key proof', items[0xcc][28:48] == hashlib.sha1(digest(key, padded * 2, hashlib.sha1)[:8] + items[0xcc][:8]).digest())
        self.versions(items, key, bytes(4))
        for_console = 0x82 in items
        if for_console:                     # the request builds on the ticket of the user
            (_, ticket), = parts(parts(items[0x82])[0][1])      # a list of one ticket
            key = signature(key, 0x400, self.key_of(parts(ticket)[0][1]))
        stamp = opened_record(decrypt(key, 1, opened_record(items[2])[2]))
        self.expect('the time', stamp[0].endswith(b'Z') and 0 <= as_number(stamp[1]) < 1000000)
        if not for_console:
            if self.data_wanted == name:
                self.expect('the data of the error', items[0xcd] == b'data of the server')
            if self.errors.get(name):
                code = self.errors[name].pop(0)
                if code == PREAUTHENTICATION_REQUIRED:
                    self.data_wanted = name
                    return self.error(code, nonce, b'data of the server')
                return self.error(code, nonce)
            self.data_wanted = ''
        realm = b'TICKETS.EXAMPLE'
        new_key = digest(self.secret, name.encode())
        item = None
        if for_console or new_account:      # the console's own account comes along, for its next logon
            number_of_it, its_key = (0x2002, b'its new account!') if for_console else self.accounts[new_account]
            its_name = b'new name' if for_console else new_account.encode()
            plain = struct.pack('<Q16s20s24s16s', number_of_it, its_name, b'names.example', b'TICKETS.EXAMPLE', its_key)
            item = 0xcb, encrypted(signature(key, 0x402, nonce), 0x4b3, plain)
        return self.reply(AS_REP, 25, realm, self.name_of(1, name.encode()), self.ticket(realm, (b'krbtgt', b'TICKETS.EXAMPLE'), new_key), key, nonce, new_key, item)

    def shown(self, request, use):
        """Reads a ticket and the proof that its owner knows the key. Returns the key, and the members of the proof."""
        told = opened(request)
        key = self.key_of(parts(told[3])[0][1])
        return key, opened(decrypt(key, use, members(told[4])[2]))

    def services_ticket(self, request):
        """The ticket for users and console goes with the request, and the numbers of the services, encrypted."""
        request = opened(request)
        body = members(request[4])
        items, nonce = self.items(request, body)
        key, proof = self.shown(items[1], 7)
        checksum = members(proof[3])
        self.expect('the checksum of the body', as_number(checksum[0]) == 7 and checksum[1] == hashlib.md5(value(0x30, request[4])).digest())
        self.versions(items, key, nonce)
        item_key = signature(key, 0x402, nonce)
        wanted = decrypt(item_key, 0x4b1, opened_record(items[0xc9])[2])
        version, size, title, title_version, region, user = struct.unpack_from('<HH8xIIIQ', wanted)
        self.expect('the wanted services', (version, size, title, title_version, region) == (1, 0x6c, 0x12345678, 3, 1))
        self.expect('the user', user in [0, *(number for number, _ in self.accounts.values())])         # 0: the console logs on alone
        count, = struct.unpack_from('<I', wanted, 0x38)
        nothing = 0x80150000 | 0x33, 0      # for a service that nobody has asked for before
        head = struct.pack('<I4I4II32x4s4x', self.status, *self.about_users, self.limits, self.address)
        if count <= 12:
            ids = struct.unpack_from(f'<{count}I', wanted, 0x3c)
            entries = b''.join(struct.pack('<III', i, *self.granted.get(i, nothing)) for i in reversed(ids))
        else:
            short, long = wanted[0x3c:0x3c + 12], struct.unpack_from('<4I', wanted, 0x3c + 32)
            entries = b''.join(struct.pack('<BxHI', i, *self.granted.get(i, nothing)[::-1]) for i in reversed(short))
            entries += b''.join(struct.pack('<III', i, *self.granted.get(i, nothing)) for i in reversed(long))
        granted = (head + entries).ljust(0xe0, b'\0')
        new_key = digest(self.secret, b'services' + nonce)
        return self.reply(TGS_REP, 26, b'TICKETS.EXAMPLE', self.name_of(1, b'player_one'), self.ticket(b'TICKETS.EXAMPLE', (b'sg', b'S6'), new_key), key, nonce,
                          new_key, (0xca, encrypted(item_key, 0x4b2, granted)))

    def show_ticket(self, request):
        """A service gets the ticket. Its answer names the time of the request, and brings data in the place of a key: here a digest of those that came."""
        key, proof = self.shown(request, 11)
        checksum = members(proof[3])
        self.expect('the data for the service', as_number(checksum[0]) == -131 and len(checksum[1]) == 20)
        part = message(27, (0, value(24, proof[5])), (1, value(2, proof[4])), (2, record((0, number(-131)), (1, value(4, hashlib.sha1(checksum[1]).digest())))))
        return message(AP_REP, (0, number(5)), (1, number(AP_REP)), (2, encrypted(key, 12, self.writes(part))))
