"""DES, and the keys and packets of a channel, for the servers of online_service.py. This is a second version of what the library and
native/xnet/console/ciphers.cpp do, written from the comments in src/xnet, so an error in one of them shows. Only the tables of DES are read from
ciphers.cpp; they are those of FIPS 46."""
import hashlib
import hmac
import os
import re
import struct

SOURCE = open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'console', 'ciphers.cpp'), encoding='utf-8').read()
TABLES = {name: list(map(int, re.findall(r'\d+', body))) for name, body in re.findall(r'static const byte (g_\w+)\[[^=]*= \{(.*?)\};', SOURCE, re.S)}
BOXES = [TABLES['g_boxes'][i:i + 64] for i in range(0, 512, 64)]
PRIME = 2 ** 768 - 2 ** 704 - 1 + 2 ** 64 * (int((
    '3.14159265358979323846264338327950288419716939937510582097494459230781640628620899862803482534211706798214808651328230664709384460955058'
    '22317253594081284811174502841027019385211055596446229489549303819644288109756659').replace('.', '')) * 2 ** 638 // 10 ** 214 + 149686)


def reorder(value, width, order):
    result = 0
    for place in order:
        result = result << 1 | value >> (width - place) & 1
    return result


def round_keys(key):
    bits = reorder(int.from_bytes(key, 'big'), 64, TABLES['g_key_order'])
    c, d, keys = bits >> 28, bits & 0xfffffff, []
    for step in TABLES['g_key_steps']:
        c, d = ((half << step | half >> 28 - step) & 0xfffffff for half in (c, d))
        keys.append(reorder(c << 28 | d, 56, TABLES['g_round_key_order']))
    return keys


def des(block, keys):
    block = reorder(block, 64, TABLES['g_first_order'])
    left, right = block >> 32, block & 0xffffffff
    for key in keys:
        spread, boxes = reorder(right, 32, TABLES['g_spread']) ^ key, 0
        for i in range(8):
            six = spread >> 42 - 6 * i & 0x3f
            boxes = boxes << 4 | BOXES[i][(six & 0x20) | (six & 1) << 4 | six >> 1 & 0xf]
        left, right = right, left ^ reorder(boxes, 32, TABLES['g_mix'])
    return reorder(right << 32 | left, 64, TABLES['g_last_order'])


def cipher(encrypt, key, vector, data):
    """DES with a key of 8 bytes, triple DES with 24, each block mixed with the one before it."""
    parts = [round_keys(key[i:i + 8]) for i in range(0, len(key), 8)]
    if len(parts) == 3:
        parts[1].reverse()                  # the middle one the other way round
    if not encrypt:
        parts = [part[::-1] for part in parts[::-1]]
    last, out = int.from_bytes(vector, 'big'), b''
    for i in range(0, len(data), 8):
        block = int.from_bytes(data[i:i + 8], 'big')
        value = block ^ last if encrypt else block
        for part in parts:
            value = des(value, part)
        last, value = (value, value) if encrypt else (block, value ^ last)
        out += value.to_bytes(8, 'big')
    return out


def digest(key, *data):
    return hmac.new(key, b''.join(data), hashlib.sha1).digest()


class ChannelKeys:
    """What protects a channel: made from the key that both sides know, a seed, and the random numbers of both. The server is the side that was asked."""

    def __init__(self, key, seed, numbers, key_size):
        made = [digest(key, bytes([seed[0] + i & 0xff]) + seed[1:], numbers) for i in range(5)]
        theirs, ours, vectors = made[0] + made[1], made[2] + made[3], made[4]
        self.receive = theirs[:16], theirs[16:16 + key_size], vectors[:8]
        self.send = ours[:16], ours[16:16 + key_size], vectors[8:16]
        self.whole_send_key = ours[16:40]


def packet_vector(vector, number):
    low, high = struct.unpack('<II', vector)
    first, second = low * number, high * number
    return struct.pack('<II', second >> 32 ^ first & 0xffffffff, second & 0xffffffff ^ first >> 32)


def protect(keys, index, number, message):
    """A packet of a channel with a message of the stack itself: everything after the UDP header."""
    hash_key, key, vector = keys.send
    padding = -len(message) % 8
    head = bytes([padding << 5]) + index[1:]
    secret = cipher(True, key, packet_vector(vector, number), message + bytes(padding))
    signed = struct.pack('<HH', number & 0xffff, number >> 16) + head
    return head + secret + struct.pack('<H', number & 0xffff) + digest(hash_key, signed, secret)[:10]


def unprotect(keys, data):
    """The other way round: the number of the packet and the message in it, or None if the digest is wrong."""
    hash_key, key, vector = keys.receive
    head, secret, (number,) = data[:4], data[4:-12], struct.unpack('<H', data[-12:-10])
    if digest(hash_key, struct.pack('<HH', number, 0) + head, secret)[:10] != data[-10:]:
        return None
    message = cipher(False, key, packet_vector(vector, number), secret)
    return number, message[:len(message) - (head[0] >> 5)]
