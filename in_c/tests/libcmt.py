"""Copies, strings, 64-bit arithmetic and exceptions of the C runtime. For exceptions begin with `frames`."""
import ctypes
import struct
from ctypes import Structure, c_int, c_int32, c_int64, c_size_t, c_ubyte, c_uint32, c_uint64, c_void_p

from compare import generator, memory_of, note, same

LIBRARY = 'libcmt'
STRCHR = 0x3219f0            # its entry; the function begins at 3219e0 with one of its exits


def copying(o, c):
    r = generator('memcpy')
    copy = c.function('crt_memcpy', c_void_p, c_void_p, c_void_p, c_size_t)
    for case in range(6000):
        o.forget()
        count = r.choice((r.randint(0, 40), r.randint(0, 40), r.randint(40, 400)))
        data = r.randbytes(1024)
        area, ours = o.place(data), memory_of(data)
        source = r.randint(0, 400)
        # far apart, or overlapping in either direction
        dest = r.choice((source + r.randint(-20, 20), r.randint(0, 400), source)) % 600
        returned = o.call(0x320890, area + dest, area + source, count)
        start = ctypes.addressof(ours)
        mine = copy(start + dest, start + source, count)
        same(0x320890, 'crt_memcpy', (returned - area, o.read(area, 1024)), (mine - start, bytes(ours)), f'{count} bytes from {source} to {dest}')


def text(r, length, letters):
    return bytes(r.choice(letters) for _ in range(length))


# few letters, so that much is equal; as the highest of four characters 80h and 81h look like 0 and 1 to the test of all four at once
LETTERS = (b'ab', b'aAbB', b'\x01\x7f\x80\x81\xff', b'@AZ[`az{', bytes(range(1, 256)))


def strings(o, c):
    r = generator('strings')
    chr_, rchr = (c.function(n, c_void_p, c_void_p, c_int) for n in ('crt_strchr', 'crt_strrchr'))
    str_, pbrk = (c.function(n, c_void_p, c_void_p, c_void_p) for n in ('crt_strstr', 'crt_strpbrk'))
    span = c.function('crt_strspn', c_size_t, c_void_p, c_void_p)
    comparisons = {n: c.function(n, c_int, c_void_p, c_void_p, *([c_size_t] if n != 'crt_ascii_stricmp' else []))
                   for n in ('crt_ascii_strnicmp', 'crt_ascii_stricmp', 'crt_strncmp')}
    ncpy = c.function('crt_strncpy', c_void_p, c_void_p, c_void_p, c_size_t)

    def place(address):
        """An address as its distance from the text, None for null."""
        return address - theirs if address else None

    def mine(address):
        return address - ctypes.addressof(ours) if address else None
    for case in range(8000):
        o.forget()
        letters = LETTERS[case % len(LETTERS)]
        a = text(r, r.randint(0, 40), letters) + b'\0'
        data = a + text(r, 8, letters) + b'\0'       # what is behind the end must not matter
        theirs, ours = o.place(data, case % 4), memory_of(data)
        wanted = r.choice((0, r.choice(letters), r.choice(letters) | 0x100, r.randrange(256)))
        same(0x3219e0, 'crt_strchr', place(o.call(STRCHR, theirs, wanted)), mine(chr_(ours, wanted)), repr((a, wanted)))
        same(0x321fa0, 'crt_strrchr', place(o.call(0x321fa0, theirs, wanted)), mine(rchr(ours, wanted)), repr((a, wanted)))
        part = r.choice((text(r, r.randint(0, 5), letters), a[r.randint(0, 40):][:r.randint(0, 9)].rstrip(b'\0'))) + b'\0'
        their_part, my_part = o.place(part, r.randrange(4)), memory_of(part)
        same(0x3217c0, 'crt_strstr', place(o.call(0x3217c0, theirs, their_part)), mine(str_(ours, my_part)), repr((a, part)))
        same(0x3218f0, 'crt_strspn', o.call(0x3218f0, theirs, their_part), span(ours, my_part), repr((a, part)))
        same(0x321940, 'crt_strpbrk', place(o.call(0x321940, theirs, their_part)), mine(pbrk(ours, my_part)), repr((a, part)))

        b = r.choice((a, a.swapcase(), a[:r.randint(0, 40)].rstrip(b'\0') + text(r, r.randint(0, 3), letters) + b'\0', part))
        count = r.choice((0, 1, r.randint(0, 50), len(a) - 1, len(a), 0xffffffff))
        other, my_other = o.place(b, r.randrange(4)), memory_of(b)
        for address, name in ((0x3238e0, 'crt_ascii_strnicmp'), (0x321340, 'crt_strncmp')):
            same(address, name, c_int(o.call(address, theirs, other, count)).value, comparisons[name](ours, my_other, count), repr((a, b, count)))
        name = 'crt_ascii_stricmp'
        same(0x323950, name, c_int(o.call(0x323950, theirs, other)).value, comparisons[name](ours, my_other), repr((a, b)))

        count = r.choice((0, 1, 2, 3, r.randint(0, 60), len(a)))
        at = case // 4 % 4
        dest, my_dest = o.place(b'\xcd' * 80, at), memory_of(b'\xcd' * 80)
        same(0x3203e0, 'crt_strncpy', (o.call(0x3203e0, dest, theirs, count) - dest, o.read(dest, 80)),
             (ncpy(my_dest, ours, count) - ctypes.addressof(my_dest), bytes(my_dest)), repr((a, count)))


def number(r):
    """64 bits: any, small ones, and those near a power of two."""
    n = r.choice((r.getrandbits(64), r.getrandbits(r.randint(1, 64)), (1 << r.randint(0, 63)) + r.randint(-2, 2), r.getrandbits(32),
                  0xffffffff00000000 | r.getrandbits(32)))
    return (-n if r.random() < 0.2 else n) & (1 << 64) - 1


def result(o):
    """A result of 64 bits."""
    return o.register('edx') << 32 | o.register('eax')


def halves(n):
    return struct.pack('<Q', n & (1 << 64) - 1)


def signed(n):
    return n - (1 << 64) if n >> 63 else n


LONG_ENDS = [n & (1 << 64) - 1 for n in (0, 1, -1, 2, -2, 3, 0xffffffff, -0xffffffff, 1 << 32, -1 << 32, (1 << 32) + 1, (1 << 63) - 1, -1 << 63,
                                        (-1 << 63) + 1)]


def products_and_quotients(o, c, multiples=False):
    """First each of LONG_ENDS with each, among them the lowest number by -1, then random numbers. Division by 0 stops the original."""
    r = generator(f'products and quotients {multiples}')
    ends = [] if multiples else [(a, b) for a in LONG_ENDS for b in LONG_ENDS]
    multiply = c.function('multiply_64', c_uint64, c_uint64, c_uint64)
    divide = c.function('divide_64', c_uint64, c_uint64, c_uint64, c_void_p)
    divide_signed, remainder_signed = (c.function(n, c_int64, c_int64, c_int64) for n in ('divide_signed_64', 'remainder_signed_64'))
    rest = c_uint64()

    for case in range(len(ends) + 6000):
        a, b = ends[case] if case < len(ends) else (number(r), number(r))
        if multiples and b:
            a = b * r.randint(0, min(1 << 20, ((1 << 64) - 1) // b)) + r.randint(-1, 1) & (1 << 64) - 1
        what = f'{a:x}, {b:x}'
        o.call(0x320bd0, halves(a), halves(b), pops=16)
        same(0x320bd0, 'multiply_64', result(o), multiply(a, b), what)
        if b:
            o.call(0x320d00, halves(a), halves(b), pops=16)
            same(0x320d00, 'divide_64', result(o), divide(a, b, ctypes.byref(rest)), what)
            o.call(0x372c70, halves(a), halves(b), pops=16)
            same(0x372c70, 'divide_64', result(o), rest.value, what)
            # this one gives the remainder in ebx, too, which the others keep
            o.call(0x3281a0, halves(a), halves(b), pops=16, registers={})
            same(0x3281a0, 'divide_64', (result(o), o.register('ebx') << 32 | o.register('ecx')),
                 (divide(a, b, ctypes.byref(rest)), rest.value), what)
            o.call(0x320d70, halves(a), halves(b), pops=16)
            same(0x320d70, 'divide_signed_64', signed(result(o)), divide_signed(signed(a), signed(b)), what)
            o.call(0x373150, halves(a), halves(b), pops=16)
            same(0x373150, 'remainder_signed_64', signed(result(o)), remainder_signed(signed(a), signed(b)), what)


def quotients_of_multiples(o, c):
    """Exact multiples and their neighbors, where an estimate of the quotient goes wrong first."""
    products_and_quotients(o, c, True)


def shifts(o, c):
    r = generator('shifts')
    originals = {0x3732b0: ('shift_left_64', c_uint64), 0x372c50: ('shift_right_64', c_uint64), 0x372cf0: ('shift_right_signed_64', c_int64)}
    shift = {n: c.function(n, kind, kind, c_ubyte) for n, kind in originals.values()}
    for case in range(12000):
        a = number(r)
        bits = case % 256 if case % 3 else case % 70
        for address, (name, kind) in originals.items():
            o.call(address, registers={'eax': a, 'edx': a >> 32, 'ecx': 0x7700 | bits})
            value = shift[name](kind(a).value, bits)
            same(address, name, result(o), value & (1 << 64) - 1, f'{a:x} by {bits}')


def mul_div(o, c):
    r = generator('MulDiv')
    f = c.function('crt_MulDiv', c_int32, c_int32, c_int32, c_int32)
    ends = (0, 1, -1, 2, -2, 3, 0x7fffffff, -0x7fffffff, -0x80000000, 0x40000000)
    cases = [(x, y, z) for x in ends for y in ends for z in ends]
    cases += [tuple(c_int32(r.getrandbits(r.randint(1, 32))).value * r.choice((1, -1)) for _ in range(3)) for _ in range(12000)]
    for a, b, d in cases:
        a, b, d = (c_int32(x).value for x in (a, b, d))
        same(0x373a40, 'crt_MulDiv', c_int32(o.call(0x373a40, a, b, d, pops=12)).value, f(a, b, d), f'{a} * {b} / {d}')


class NotedCall(Structure):
    _fields_ = [('locals', c_void_p), ('code', c_uint32), ('is_of_block', c_int)]


class Notice(Structure):
    _fields_ = [('signature', c_uint32), ('address', c_void_p), ('code', c_uint32), ('locals', c_void_p)]


ABNORMAL_TERMINATION, UNWIND_NOTICE, RTL_UNWIND = 0x320cae, 0x461f80, 0x36d1dc
FILTER, BLOCK, ABNORMAL, UNWIND = range(1, 5)        # the events: a filter is asked, a block runs, what it is told, an unwind of the frames inside
STUB = 32       # bytes for a filter or a block that the test makes


def frames(o, c):
    """Exceptions and unwinds that meet random functions with up to six __try statements: which filters are asked and which blocks run, in which
    order, and what is_abnormal_termination says in a __finally block."""
    r = generator('frames')
    # libcmt_support.c makes the same function for the C versions, and notes the same events.
    run = c.function('run_try_statements', None, c_void_p, c_void_p)
    is_abnormal = c.function('is_abnormal_termination', c_int)
    theirs, now = [], {}
    o.replace(RTL_UNWIND, lambda argument: theirs.append((UNWIND, argument(0) - now['frame'], 0, 0)), pops=16)

    # The code of the filters and blocks: each __finally block asks whether it runs because of an unwind, notes that, and returns. A handler of an
    # __except is only noted, and ends the run.
    code = o.place(bytes(12 * STUB))
    answers = o.place(bytes(4 * 12))

    def hook(uc, address, size, _):
        stub, at = divmod(address - code, STUB)
        which, is_block = divmod(stub, 2)
        if at == 0 and not is_block:
            theirs.append((FILTER, which, o.register('ebp') - now['frame'], 0))
            o.uc.reg_write(o.names['eax'], now['answers'][which] & 0xffffffff)
        elif at == 0:
            theirs.append((BLOCK, which, o.register('ebp') - now['frame'], struct.unpack('<i', o.read(now['frame'] + 12, 4))[0]))
            if now['filters'][which]:
                now['handled'] = True
                uc.emu_stop()                   # the function goes on in there; nothing returns
                return
            now['kept'] = o.read(now['frame'] + 12, 4)
            if which in now['enters']:          # the block has a __try of its own
                o.write(now['frame'] + 12, struct.pack('<i', 7))
        elif at == 10:
            theirs.append((ABNORMAL, which, struct.unpack('<i', o.read(answers + 4 * which, 4))[0], 0))
            o.write(now['frame'] + 12, now['kept'])
    for which in range(6):
        block = code + (2 * which + 1) * STUB
        o.write(code + 2 * which * STUB, b'\xc3')
        o.write(block, b'\xe8' + struct.pack('<i', ABNORMAL_TERMINATION - block - 5) + b'\xa3' + struct.pack('<I', answers + 4 * which) + b'\xc3')
    o.uc.hook_add(o.HOOK_CODE, hook, None, code, code + 12 * STUB)
    after_code = o.next

    for case in range(6000):
        o.next = after_code
        count = r.randint(1, 6)
        outer = [r.randint(-1, i - 1) for i in range(count)]
        filters = [r.random() < 0.5 for _ in range(count)]
        now.update(filters=filters, answers=[r.choice((0, 0, 1, 7, -1)) for _ in range(count)], handled=False,
                   enters={i for i in range(count) if r.random() < 0.1})
        current = r.randint(-1, count - 1)
        level = r.choice([-1] + chain(outer, current))
        flags = r.choice((0, 0, 0, 1, 2, 4, 6))

        # the frame of the original, from the esp in front of it to the ebp of the function
        table = o.place(b''.join(struct.pack('<iII', outer[i], (code + 2 * i * STUB) * filters[i], code + (2 * i + 1) * STUB) for i in range(count)))
        now['frame'] = frame = o.place(struct.pack('<IIIIIi', 0, 0, 0xffffffff, 0, table, current)) + 8
        record = o.place(struct.pack('<II', 0xc0000005, flags) + bytes(72))
        context = o.place(bytes(16))
        o.write(o.THREAD, struct.pack('<I', frame))
        theirs.clear()

        what = f'{list(zip(outer, filters, now["answers"]))}, in block {current}, flags {flags}, to {level}'
        way = 0 if case % 3 else 1 + case % 2
        result = 0
        if way == 0:
            address, name = 0x320638, 'except_handler'
            try:
                result = o.call(address, record, frame, context, 0)
            except o.Fault:
                if not now['handled']:
                    raise
        elif way == 2:
            address, name = 0x320c46, 'run_finally_blocks'
            o.call(address, frame, level, registers={'ebp': frame + 16})
        else:
            address, name = 0x32070a, 'run_finally_blocks'
            o.call(address, o.place(struct.pack('<IIIIIIIi', frame + 16, 0, 0, 0, 0, 0, frame, level)), pops=4)
        six = [(outer[i], filters[i], now['answers'][i], i in now['enters']) if i < count else (0, 0, 0, 0) for i in range(6)]
        found = memory_of(bytes(4 * (3 + 4 * 32)))
        run(struct.pack('<28i', way, current, level, flags, *(x for one in six for x in one)), found)
        events, my_result, my_current, *numbers = struct.unpack('<131i', bytes(found))
        ours = [tuple(numbers[4 * i:4 * i + 4]) for i in range(events)]
        same(address, name, theirs, ours, what)
        if not now['handled']:
            same(address, name, result, my_result, what)
        same(address, name, struct.unpack('<i', o.read(frame + 12, 4))[0], my_current, what + ': the current block at the end')
        note(0x320cae, 'is_abnormal_termination', sum(1 for event in ours if event[0] == ABNORMAL))
        o.write(o.THREAD, struct.pack('<I', frame))
        same(0x320cae, 'is_abnormal_termination', o.call(ABNORMAL_TERMINATION), is_abnormal(), 'outside of any unwind')


def chain(outer, block):
    """The blocks around a block."""
    out = []
    while block != -1:
        block = outer[block]
        out.append(block)
    return out


def notices(o, c):
    """What a debugger is told, the call of a block, and the handler for an unwind that meets another one."""
    r = generator('notices')
    collision = c.function('unwind_collision_handler', c_int, c_void_p, c_void_p, c_void_p)
    notify = c.function('notify_unwind', None, ctypes.c_size_t, c_uint32, c_void_p)
    call_block = c.function('call_noting_block', c_void_p, c_void_p, c_uint32, c_void_p)
    noted = c.variable('g_noted_call', NotedCall)
    notice = c.variable('g_unwind_notice', Notice)
    code = o.place(b'\xc3' + bytes(15))
    seen = []

    def hook(uc, address, size, _):
        seen.extend((o.register('ebp'), *struct.unpack('<2I', o.read(UNWIND_NOTICE + 4, 8))))
        uc.reg_write(o.names['eax'], seen[0])
    for case in range(400):
        flags, dispatcher = r.randrange(128), o.place(bytes(4))
        frame = r.randrange(1, 1 << 31)
        result = o.call(0x320c24, o.place(struct.pack('<II', 1, flags)), frame, 0, dispatcher)
        mine = c_void_p()
        same(0x320c24, 'unwind_collision_handler', (result, struct.unpack('<I', o.read(dispatcher, 4))[0]),
             (collision(struct.pack('<II', 1, flags), frame, ctypes.byref(mine)), mine.value or 0), f'flags {flags:x}')

        address, number = r.getrandbits(31), r.choice((1, 2, 0x100, 0x101, 0x103))
        o.call(0x320cd1, number, registers={'eax': address, 'ecx': number, 'ebp': frame}, pops=4)
        notify(address, number, frame)
        same(0x320cd1, 'notify_unwind', struct.unpack('<3I', o.read(UNWIND_NOTICE + 4, 12)), (notice.address, notice.code, notice.locals),
             'the notice')
    o.uc.hook_add(o.HOOK_CODE, hook, None, code, code)
    for case in range(400):
        go_on, number = r.getrandbits(31), r.choice((0x100, 0x103, 2))
        seen[:] = [go_on]
        node = r.randrange(1 << 20, 1 << 30)
        result = o.call(0x3274c0, code, node, number, pops=12)
        theirs = seen[1], seen[2] == code, seen[3], result, *struct.unpack('<3I', o.read(UNWIND_NOTICE + 4, 12))
        mine = call_block(node + 12, number, go_on)
        same(0x3274c0, 'call_frame_block', theirs,
             (noted.locals, noted.is_of_block, noted.code, mine, notice.address, notice.code, notice.locals), f'code {number:x}')


WITHOUT = {0x3205e4: 'opens the stack frame of a function', 0x32061f: 'closes the stack frame of a function',
           0x320630: 'a mark in the code, which never runs', 0x320560: 'makes room on the stack',
           0x320c04: 'calls the kernel (RtlUnwind)', 0x32203a: 'in C a call of a function with its object',
           0x322093: 'hands over to another function with four more arguments'}
GROUPS = [copying, strings, products_and_quotients, quotients_of_multiples, shifts, mul_div, frames, notices]
