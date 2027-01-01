"""The music decoder: made-up sound files (sound_stream.py) are opened and played through the entry that the game uses. Other groups run what no title can
reach, files that end within their header, and single functions."""
import struct

import sound_stream
from beside import AT, MEMORY_OF_THE_GAME, block, cases, number
from compare_values import values_of
from calculating import Calculations, floats_near, samples_near, words_near
from single_calls import NUMBER, Address, Floats, Hidden, Qword, one_is_missing, record_of, single_case

SINGLE_CALL, NO_MEMORY = 0xfffffffe, 0xfffffffd           # instead of a file, as in native/wmadec/program.cpp
TEXT_SIZE, SPARE = 64, 64                                # as in native/wmadec/program.cpp, like the ways and the steps
OF_THE_GAME, FROM_DISK, WITH_A_QUEUE, OF_ANY_NUMBER, INTO_THE_HEADER = range(5)
GOES_ON, STARTS_OVER, OF_THE_THREAD = 0xffffffff, 0xfffffffe, 0xfffffffd
QUEUE_SIZE = 2
DISK, EVENT, NO_FILE = 0x44, 0x48, 0xffffffff            # handles
ERROR_OF_DISK, INVALID_HANDLE, WAITED_TOO_LONG = 23, 6, 0x102
# places in the table of the object's methods
(ADD_REFERENCE, RELEASE, GET_INFO, GET_STATUS, ADD_PACKET, END_AFTER_PACKETS, RESTART, GET_POSITION, GET_SIZE, DO_NOTHING, GET_DESCRIPTION, GET_TEXTS, SEEK,
 IGNORE_NUMBER) = range(14)
# places of fields: of c_audio_file (src/wmadec/audio_file.cpp), and of s_stream, s_decoder and s_codec (include/wmadec_lib.h)
STREAM, BUFFER, FIELD_3C, CALLBACK, PAUSE_EVENT, PAUSED_EVENT, STOP_EVENT, FILE = 0x34, 0x38, 0x3c, 0x48, 0x50, 0x54, 0x5c, 0x60
OVERLAPPED_EVENT, THREAD, BUFFER_SIZE, FREE_PACKETS, QUEUED_PACKETS, KEEP_FILE, IS_ASYNCHRONOUS = 0x74, 0x98, 0xa4, 0xac, 0xb4, 0xbc, 0xc4
DECODER_OF_STREAM, DATA_OF_DECODER, SAMPLES_TO_DROP, WRITE_SAMPLES = 0x158, 0xc, 0x3b8, 0x3f8
# what an s_stream keeps of the header besides: name in s_stream -> its place and its size
KEPT = {'secret': (0x42, 0x22), 'secret_size': (0x64, 4), 'protection': (0x68, 0x10), 'key_id': (0x78, 0x20)}
EXTRA_SIZE = 0xb4                                        # and behind it the address of `extra`
# places of fields of c_memory_reader, by the names in native/wmadec/program.cpp
READER_SIZE, READER_POSITION = 0x8c, 0x38
READER = {'buffer': 0x34, 'flags': 0x40, 'stream_begin': 0x4c, 'buffer_size': 0x50, 'stream_end': 0x5c, 'has_no_spare': 0x88}
KNOWS_SIZE, STREAM_BEGIN = 0x10, 100                     # a flag of it, and where the file begins, counted from the start of the stream
RATES = {8000: (500, 1000, 2000), 11025: (1000, 2000), 16000: (1500, 2500, 5000), 22050: (2000, 4000, 8000), 32000: (4000, 6000, 12000),
         44100: (4000, 8000, 12000, 20000), 48000: (8000, 16000, 24000)}


class Disk:
    """What the program of the test gives in place of the system: one file on the disk, and events that only count."""

    def __init__(self, o, data=b'', bad_read=0):
        self.o, self.data, self.bad_read = o, data, bad_read
        self.position = self.reads = self.closed = self.signals = self.error = 0
        for name, function, pops in (
                ('GetLastError', lambda a: self.error, 0), ('CloseHandle', self.close, 4), ('SetEvent', self.signal, 4),
                ('WaitForSingleObject', lambda a: 0 if self.signals % 3 else WAITED_TOO_LONG, 8), ('SetFilePointer', self.move, 16),
                ('ReadFile', self.read, 20), ('GetOverlappedResult', lambda a: self.reads != self.bad_read, 16), ('GetFileSize', self.size, 8)):
            o.replace(AT[name], function, pops)

    def close(self, a):
        self.closed += 1
        return 1

    def signal(self, a):
        self.signals += 1
        return 1

    def move(self, a):
        self.position = a(1)
        return self.position

    def read(self, a):
        if a(4):
            self.position, = words(self.o, a(4) + 8)
        data = self.data[self.position:self.position + a(2)]
        self.o.write(a(3), number(len(data)))
        self.reads += 1
        if self.reads == self.bad_read:
            self.error = ERROR_OF_DISK
            return 0
        self.o.write(a(1), data)
        self.position += len(data)
        return a(4) == 0

    def size(self, a):
        self.error = INVALID_HANDLE
        return len(self.data) if a(0) == DISK else 0xffffffff


def words(o, address, count=1):
    return struct.unpack(f'<{count}I', o.read(address, 4 * count))


def prepare(o):
    """The kernel's locks and the pause for other threads do nothing: there is one thread."""
    for name in ('RtlInitializeCriticalSection', 'RtlEnterCriticalSection', 'RtlLeaveCriticalSection'):
        o.answer_import(name, lambda a: 0, pops=4)
    o.replace(AT['SwitchToThread'], lambda a: 0)


def open_file(o, data):
    """Opens a file that is in memory with the original. Returns the result, the object and the format that it gives."""
    size, place = len(data), o.place(data + bytes(SPARE))

    def read(a):
        position = min(a(1), size)
        o.write(a(3), struct.pack('<I', place + position))
        return min(a(2), size - position)
    form, out = o.place(bytes(0x14)), o.place(bytes(4))
    result = o.call(AT['WmaCreateInMemoryDecoderEx'], o.callback(read, 16), 0, 0, form, out, pops=20)
    return result, words(o, out)[0], o.read(form, 0x14)


def method(o, file, place, *arguments):
    return o.call(words(o, words(o, file)[0] + 4 * place)[0], file, *arguments, pops=4 + 4 * len(arguments))


class Queue:
    """The two lists of an object: the records that are free and those that wait, and what a thread does with them."""

    def __init__(self, o, file):
        self.o, self.file, self.free, self.queued = o, file, file + FREE_PACKETS, file + QUEUED_PACKETS
        for place in (THREAD, STOP_EVENT, OVERLAPPED_EVENT):
            o.write(file + place, number(EVENT))
        o.write(file + IS_ASYNCHRONOUS, number(1))
        for _ in range(QUEUE_SIZE):
            self.insert_first(self.free, o.place(bytes(0x24)))

    def insert_first(self, ring, entry):
        first, = words(self.o, ring)
        self.o.write(entry, struct.pack('<2I', first, ring))
        self.o.write(first + 4, number(entry))
        self.o.write(ring, number(entry))

    def waits(self):
        return words(self.o, self.queued)[0] != self.queued

    def end_first_packet(self, decodes):
        entry, = words(self.o, self.queued)
        if decodes:
            self.o.call(AT['audio_file_decode'], self.file, entry + 0xc, pops=8)
        after, before = words(self.o, entry, 2)
        self.o.write(before, number(after))
        self.o.write(after + 4, number(before))
        self.insert_first(self.free, entry)

    def drop(self, a=None):
        while self.waits():
            self.end_first_packet(False)


def codec_of(o, file):
    """The decoder of an object and its codec."""
    decoder, = words(o, words(o, words(o, file + STREAM)[0] + DECODER_OF_STREAM)[0])
    return decoder, words(o, decoder)[0]


def what_nothing_calls(o, file, samples, wanted, channels):
    """The function that takes samples away again, the one that hands out data of the decoder's own, and the one that only returns 0."""
    found, size, place = [], 2 * channels, o.place(bytes(8))
    decoder, codec = codec_of(o, file)
    o.write(codec + SAMPLES_TO_DROP, number(wanted // size // 3))
    for turn in range(2):
        o.write(place, struct.pack('<H', words(o, codec + SAMPLES_TO_DROP)[0] // 2 if turn == 0 else wanted // size))
        o.call(AT['drop_samples'], codec, place, size, samples, pops=16)
        found += [('samples left', struct.unpack('<H', o.read(place, 2))[0]), ('samples to drop', words(o, codec + SAMPLES_TO_DROP)[0])]
    found.append(('samples', o.read(samples, wanted)))
    own = o.place(struct.pack('<4I', 1, 2, 3, 4))
    o.write(decoder + DATA_OF_DECODER, struct.pack('<IH', own, 16))
    o.write(place, struct.pack('<2I', 0, 5))
    for turn in range(3):
        found.append(('result', o.call(AT['decoder_read_own_data'], place, place + 4, decoder if turn < 2 else 0, 0, pops=16)))
        data, size = words(o, place, 2)
        found += [('the data are its own', data == own), ('their size', size)]
    return found + [('nothing', o.call(AT['decoder_return_zero']))]


def ask_object(o, file):
    """What the object says of itself while it plays."""
    found, place = [], o.place(bytes(4))

    def ask(name, which, *arguments, gives=True):
        o.write(place, number(7))
        found.append((name, method(o, file, which, *arguments, *([place] if gives else []))))
        if gives:
            found.append(('its answer', words(o, place)[0]))
    ask('one more reference', ADD_REFERENCE, gives=False)
    ask('one less', RELEASE, gives=False)
    ask('state', GET_STATUS)
    ask('state, not wanted', GET_STATUS, 0, gives=False)
    ask('position', GET_POSITION, 3, 1)
    ask('position, not wanted', GET_POSITION, 0, 0, 0, gives=False)
    ask('size', GET_SIZE)
    ask('the end', END_AFTER_PACKETS, gives=False)
    method(o, file, DO_NOTHING)
    method(o, file, IGNORE_NUMBER, 1)
    return found


def play(o, data, wanted, steps, way=OF_THE_GAME, buffer_size=0, bad_read=0, is_kept=0):
    """What native/wmadec/program.cpp does in run_file, with the original."""
    result, file, form = open_file(o, data)
    found, disk, queue = [('result of opening', result)], Disk(o, data, bad_read), None
    if not file:
        return found
    found.append(('format', form))
    if way in (FROM_DISK, WITH_A_QUEUE):
        for place, value in ((CALLBACK, 0), (FILE, DISK), (KEEP_FILE, is_kept), (BUFFER, o.allocate(buffer_size)), (FIELD_3C, o.allocate(1)),
                             (BUFFER_SIZE, buffer_size)):
            o.write(file + place, number(value))
        if way == WITH_A_QUEUE:
            queue = Queue(o, file)
            o.replace(AT['Sleep'], queue.drop, 4)
        found.append(('starting over', method(o, file, RESTART)))

    def write_any_number():
        if way == OF_ANY_NUMBER:
            o.write(codec_of(o, file)[1] + WRITE_SAMPLES, number(AT['write_samples']))
    write_any_number()
    place, texts = o.place(bytes(0x20)), o.place(bytes(5 * TEXT_SIZE))
    method(o, file, GET_INFO, place)
    found.append(('info', o.read(place, 0x10)))
    method(o, file, GET_DESCRIPTION, place)
    found.append(('description', o.read(place, 0x14)))
    o.write(place, struct.pack('<5H5I', *[TEXT_SIZE] * 5, *(texts + i * TEXT_SIZE for i in range(5))))
    found.append(('result of the texts', method(o, file, GET_TEXTS, place)))
    found += [('sizes of the texts', o.read(place, 10)), ('texts', o.read(texts, 5 * TEXT_SIZE))]
    filled = []
    for step in steps:
        buffer, place = o.place(bytes(wanted)), o.place(bytes(12))
        filled.append((buffer, place))
        if step == STARTS_OVER:
            found.append(('starting over', method(o, file, RESTART)))
            write_any_number()
        elif step == OF_THE_THREAD:
            while queue.waits():
                queue.end_first_packet(True)
            o.write(file + PAUSE_EVENT, struct.pack('<2I', EVENT, EVENT))
        elif step != GOES_ON:
            found.append(('result of seeking', method(o, file, SEEK, step, place + 8)))
        found.append(('result of a packet', method(o, file, ADD_PACKET, 0, o.place(struct.pack('<6I', buffer, wanted, place, place + 4, 0, 0)))))
        found.append(('time after seeking', words(o, place + 8)[0]))
    if way != OF_THE_GAME:
        found += ask_object(o, file)
    if queue:
        queue.drop()
    for buffer, place in filled:
        done, status = words(o, place, 2)
        found += [('bytes of sound', done), ('status', status), ('samples', o.read(buffer, wanted))]
    if way == OF_ANY_NUMBER:
        found += what_nothing_calls(o, file, filled[0][0], wanted, form[2])
    found.append(('references left', method(o, file, RELEASE)))
    return found + [('handles that were closed', disk.closed), ('signals', disk.signals)]


TREES = None


def made_up_file(o, r, turn, rates=RATES, options=None, is_tight=False, has_gap=False, fields=sound_stream.Fields(), more_names=()):
    """A sound file. rates: for each number of samples a second the bytes for a channel; options: None = any; is_tight and fields: see sound_stream.py; has_gap:
    a superframe is missing; more_names: names with their values for the header. Returns its description in words, its header, the packets, its format, and how
    many milliseconds it lasts."""
    global TREES
    version = r.choice((1, 2, 2, 2))
    rate = r.choice([rate for rate in (8000, 11025, 16000, 22050, 32000, 44100, 44100, 44100, 48000) if rate in rates])
    channels = r.choice((1, 2, 2))
    byte_rate = r.choice(rates[rate]) * channels
    if options is None:
        options = r.choice((sound_stream.EXPONENTS, sound_stream.EXPONENTS, 0)) | r.choice((sound_stream.HEADERS, sound_stream.HEADERS, 0))
    if version == 2 and options & sound_stream.HEADERS and r.random() < 0.7:         # the decoder has no bands for smaller blocks in version 1
        options |= sound_stream.BLOCK_SIZES | r.randrange(4) << sound_stream.DOUBLINGS_SHIFT
    if r.random() < 0.3:
        options |= sound_stream.WEIGHTS_BY_BLOCK
    form = sound_stream.Format(version, channels, rate, byte_rate, options, 0)
    frame = 512 if rate <= 16000 else 1024 if rate <= 22050 or rate == 32000 and version == 1 else 2048
    size = frame * byte_rate // rate                                      # bytes of a frame
    form.superframe_size = max(size, 40) if not options & sound_stream.HEADERS else max(size * r.randrange(2, 6), 100 * channels)
    # a file without packets, for what the original calculates from the format
    _, probe, _ = open_file(o, sound_stream.file_header(form, 1000, 1, 1000, 0) + bytes(1000))
    if not probe:
        raise ValueError(f'the original does not open a file with {form}')
    shape = sound_stream.Shape(o, probe)
    if TREES is None:
        TREES = sound_stream.Trees(o)
    frames = r.randrange(3, 20) + 15 * has_gap
    pieces = sound_stream.superframes(r, form, shape, TREES, frames, is_tight)
    duration, preroll = frames * frame * 1000 // rate, r.choice((0, 1500, 3000))
    time = duration / len(pieces)
    if has_gap:
        del pieces[len(pieces) // 2]
    kind, packet_size, packets = sound_stream.packets(r, form, pieces, preroll, time, fields)
    texts = ['Lied', 'someone', '\u00a9', 'made of random numbers ' * 3, ''][:r.randrange(6)]
    names = [('WM/Track', bytes(4))] * r.randrange(3) + list(more_names)
    head = sound_stream.file_header(form, packet_size, len(packets), max(len(packets), duration), preroll, texts, names)
    return f'{form}, {kind}', head, packets, form, duration


def steps_for(r, form, duration, wanted, others=()):
    """Buffers up to the end of the sound and one more. Some of them begin with one of the `others`, where 0 stands for a jump to any time."""
    count = duration * form.rate * form.channels * 2 // 1000 // wanted + 2
    return [r.choice(others) or r.randrange(duration + 100) if others and r.random() < 0.2 else GOES_ON for _ in range(count)]


def run(o, name, data, wanted, steps, *way):
    """way: like the last arguments of play."""
    way = way or (OF_THE_GAME, 0, 0, 0)
    message = number(len(data)) + data + struct.pack('<5I', way[0], wanted, *way[1:]) + block(struct.pack(f'<{len(steps)}I', *steps))
    return name, message, play(o, data, wanted, steps, *way)


@cases(60)
def whole(o, r, turn):
    """Files as an encoder makes them."""
    prepare(o)
    name, head, packets, form, duration = made_up_file(o, r, turn)
    wanted = 2 * form.channels * r.choice((2048, 2048, 512, 1024, 4096))
    return run(o, name, head + b''.join(packets), wanted, steps_for(r, form, duration, wanted, (0,) if turn % 4 == 3 else ()))


# bytes a second for a channel that are so few that the decoder takes other tables
LOW_RATES = {32000: (1000, 1500, 2000), 44100: (1500, 2000, 2500), 48000: (2000, 3000)}
FIELDS = (dict(length=2), dict(sequence=1), dict(sequence=2, offset=1), dict(sequence=4, offset=2), dict(correction=False), dict(padding=0),
          dict(correction=False, length=2, sequence=1, offset=1), dict(payload_length=1))


@cases(32)
def odd_files(o, r, turn):
    """Files that an encoder can make, but not that of the game: fields of other lengths in the packets, a superframe that got lost, superframes that are full
    to the end, and very few bytes a second."""
    prepare(o)
    headers, fields = sound_stream.HEADERS, FIELDS[turn // 4]
    small = {16000: (500, 750)} if fields.get('payload_length') == 1 else RATES           # a payload then has 255 bytes at most
    odd = (dict(fields=sound_stream.Fields(**fields), rates=small), dict(options=headers | r.randrange(2), has_gap=True),
           dict(options=r.randrange(2), is_tight=True), dict(rates=LOW_RATES))[turn % 4]
    lyrics = ('WM/Lyrics', r.randbytes(r.randrange(0x81, 1000))), ('WM/Mood', b''), ('WM/Year', b'2004')          # the first is longer than one read
    name, head, packets, form, duration = made_up_file(o, r, turn, more_names=lyrics, **odd)
    wanted = 2 * form.channels * 2048
    return run(o, name + ', ' + (str(odd['fields']) if 'fields' in odd else ('', 'a gap', 'tight', 'few bytes')[turn % 4]), head + b''.join(packets), wanted,
               steps_for(r, form, duration, wanted))


@cases(32)
def ways_that_no_title_has(o, r, turn):
    """A file on the disk, a queue of buffers, and the functions that the decoder has but does not choose."""
    prepare(o)
    name, head, packets, form, duration = made_up_file(o, r, turn)
    data, way = head + b''.join(packets), (FROM_DISK, WITH_A_QUEUE, OF_ANY_NUMBER)[turn % 3]
    if way == OF_ANY_NUMBER:
        wanted = 2 * form.channels * r.randrange(100, 3000)
        return run(o, name + ', any number of samples', data, wanted, steps_for(r, form, duration, wanted, (0, STARTS_OVER)), way, 0, 0, 0)
    # the first read is that of the beginning; if it fails nothing plays
    buffer_size, bad_read = max(2 * len(head), r.choice((0x1000, 0x1000, 0x4000))), (0, 2, 3, 2, 1, 2)[turn // 3 % 6]
    wanted = 2 * form.channels * r.choice((512, 2048, 2048, 16384))
    others = (0, STARTS_OVER) if way == FROM_DISK else (0, STARTS_OVER, *[OF_THE_THREAD] * 6)
    name += f', {buffer_size} bytes at once' + (f', read {bad_read} fails' if bad_read else '')
    steps = steps_for(r, form, duration, wanted, others)
    if way == WITH_A_QUEUE:
        steps = [step if r.random() < 0.3 else OF_THE_THREAD for step in steps]
        for at in range(2, len(steps), 5):                # a jump while the thread is at work; not each time does the thread answer
            steps[at - 1:at + 1] = OF_THE_THREAD, r.randrange(duration + 100)
    return run(o, name, data, wanted, steps, way, buffer_size, bad_read, turn % 2)


@cases(16)
def headers(o, r, turn):
    """What the parser keeps of a header with objects that no file of a game has: about protection, and one whose purpose is not known. It reads them from a
    ring in memory."""
    prepare(o)
    form = sound_stream.Format(2, 2, 44100, 8000, sound_stream.EXPONENTS, 1024)
    secret, name_of_key = r.randbytes(r.randrange(1, 0x22)), r.randbytes(r.randrange(1, 0x20))
    kind, address = r.choice((b'DRM', b'DRM', b'ABC')) + b'\0', r.randbytes(30 * r.randrange(2))
    more = [sound_stream.asf_object('content encryption', b''.join(block(part) for part in (secret, kind, name_of_key, address)))] if turn % 3 else []
    if turn % 2:
        more.append(sound_stream.asf_object('extra', bytes(4) + block(r.randbytes(r.randrange(1, 100)))))
    data = sound_stream.file_header(form, 1100, 1, 1000, 0, more=more, stream=('stream properties', 'other stream properties')[turn // 2 % 2]) + bytes(1100)
    size, flags, has_no_spare = len(data) - 32 * (turn % 2), KNOWS_SIZE * (turn // 4 % 2), turn // 2 % 2
    # single reads: anywhere, and at the end of the ring
    reads = [(r.randrange(2 * len(data)), r.randrange(1, 200)) for _ in range(20)] + [(size - r.randrange(1, 60), r.randrange(1, 100)) for _ in range(20)]
    reads = [n for pair in reads for n in pair]
    message = number(len(data)) + data + struct.pack('<4I', INTO_THE_HEADER, size, flags, has_no_spare) + block(struct.pack(f'<{len(reads)}I', *reads))
    ring, reader = o.place(data + bytes(SPARE)), o.place(bytes(READER_SIZE))
    for field, value in {'buffer': ring, 'flags': flags, 'stream_begin': STREAM_BEGIN, 'buffer_size': size, 'stream_end': STREAM_BEGIN + len(data),
                         'has_no_spare': has_no_spare}.items():
        o.write(reader + READER[field], number(value))
    out, info = o.place(bytes(4)), o.place(bytes(0x28))
    found = [('a new parser', o.call(AT['asf_create'], out, reader, pops=8))]
    stream, = words(o, out)
    found += [('the header', o.call(AT['asf_open'], stream, pops=4)), ('information', o.call(AT['asf_get_info'], stream, info, pops=8))]
    extra_size, extra = words(o, stream + EXTRA_SIZE, 2)
    kept = {field: o.read(stream + place, count) for field, (place, count) in KEPT.items()}
    found += [('information', o.read(info, 0x28)), ('secret', kept['secret']), ('its size', struct.unpack('<I', kept['secret_size'])[0]),
              ('kind of protection', kept['protection']), ('name of the key', kept['key_id']), ('extra', o.read(extra, extra_size) if extra else b''),
              ('a block', o.call(AT['asf_decode_block'], stream, pops=4)), ('closing', o.call(AT['asf_close'], out, pops=4))]
    for position, count in zip(reads[::2], reads[1::2]):
        o.write(out, number(ring))
        found += [('bytes that are there', o.call(AT['asf_read'], 0, reader, position, count, out, pops=20)), ('where', words(o, out)[0] - ring),
                  ('position', words(o, reader + READER_POSITION)[0])]
    return f'a header with {len(more)} more objects', message, found


@cases(16)
def cut_off(o, r, turn):
    """Files that end within their header: four times in the objects that every file has, or in the texts behind them, and twice in the description of the
    format."""
    prepare(o)
    name, head, packets, form, _ = made_up_file(o, r, turn)
    form_begins, names_begin = (head.find(sound_stream.GUIDS[one]) for one in ('stream properties', 'extended description'))
    ends = [r.randrange(names_begin if names_begin > 0 else len(head)) for _ in range(4)] + [form_begins + r.randrange(24, 110) for _ in range(2)]
    _, messages, found = zip(*(run(o, name, head[:end], 2 * form.channels * 2048, [GOES_ON]) for end in ends))
    return f'{name}, {ends} bytes', b''.join(messages), sum(found, [])


REQUESTS = 30                                            # for memory at most, while a file is opened


@cases(2 * REQUESTS)
def without_memory(o, r, turn):
    """A file is opened while one of the requests for memory is refused, each time another one; at 0 none is. What comes of it, and how many blocks stay behind."""
    prepare(o)
    refused, blocks = turn // 2, set()
    form = sound_stream.Format(2, 2, 44100, 8000, sound_stream.EXPONENTS * (turn % 2) | sound_stream.HEADERS, 1100)
    data, left = sound_stream.file_header(form, 1100, 1, 1000, 0) + bytes(1100 + SPARE), refused

    def allocate(a):
        nonlocal left
        left -= 1
        if left == 0:
            return 0
        blocks.add(o.allocate(a(0), clear=a(1) >> 30 & 1))
        return max(blocks)                             # the emulator gives out one behind the other
    o.replace(MEMORY_OF_THE_GAME['XMemAlloc'], allocate, pops=8)
    o.replace(MEMORY_OF_THE_GAME['XMemFree'], lambda a: blocks.discard(a(0)), pops=8)
    result, file, _ = open_file(o, data[:-SPARE])
    left = 0
    found = [('result of opening', result), ('there is an object', int(file != 0))]
    if file:
        found.append(('references left', method(o, file, RELEASE)))
    found.append(('blocks left behind', len(blocks)))
    o.replace(MEMORY_OF_THE_GAME['XMemAlloc'], lambda a: o.allocate(a(0), clear=a(1) >> 30 & 1), pops=8)
    o.replace(MEMORY_OF_THE_GAME['XMemFree'], lambda a: 0, pops=8)
    return f'request {refused}', number(NO_MEMORY) + number(refused) + block(data), found


def whole_numbers(values):
    return struct.pack(f'<{len(values)}i', *values)


def noise_bands(r):
    """What channel_noise_levels takes: a block of 256 lines, and exponents that came with a block of another size, whose bands lie elsewhere."""
    log, lines, sound = r.choice((4, 5, 6, 7, 8, 9)), 256, r.choice((32000, 44100))
    old_lines = (lines << log) >> 6
    codec = {0x44: r.choice((1, 2)), 0x54: sound, 0x60: lines, 0x31c: 2048, 0x328: 225, 0x330: 1800, 0x3c0: 2, 0x3c4: r.randrange(50, 90)}
    edges = [25 * i + r.randrange(-9, 9) for i in range(10)] + [10000]
    old_edges = [0] + [old_lines * i // 12 + r.randrange(old_lines // 40 + 1) for i in range(1, 13)] + [100000]
    return [record_of(0x430, codec), record_of(0x70, {}), Hidden((whole_numbers([r.randrange(-80, 60) for _ in range(14)]),)),
            Hidden((bytes(r.choice((1, 1, 0)) for _ in range(12)),)), Hidden((Floats([0] * 10),)), Address((1, 4, 2)), Address((1, 8, 3)), Address((1, 12, 4)),
            whole_numbers(edges), whole_numbers(old_edges), old_lines * 64 // lines, log, 12]


def polynomials(r, first):
    """Two of them, the second one mirrored, and the place for their product. first: the number of values of the first one, less 1, at least."""
    count, more = first + 2 * r.randrange(4), 2
    return [0, some_floats(r, 20), count, some_floats(r, 20), more, some_floats(r, 40), whole_numbers([0])]


def some_floats(r, count, size=1.0):
    return Floats([r.uniform(-size, size) for _ in range(count)])


# functions that can be called by themselves: what they return, their arguments, and the bytes of these on the stack
SINGLE = {
    'decoder_gain_factor': (float, lambda r: [r.randrange(-50, 200)], 4),
    'decoder_frame_samples': (NUMBER, lambda r: [r.choice((8000, 11025, 16000, 22050, 32000, 44100, 48000, 96000)), r.choice((0, 1, 9, 100, 8000, 128000)),
                                                 r.randrange(1, 3), r.randrange(1, 4)], 16),
    'fourier_transform': (None, lambda r: [some_floats(r, 2 << 9), r.randrange(1, 10)], 8),
    'fourier_transform_sse': (None, lambda r: [some_floats(r, 2 << 9), r.randrange(2, 10)], 8),
    'filter_from_polynomials': (None, lambda r: [0, some_floats(r, 11), some_floats(r, 11), some_floats(r, 10), 10], 20),
    'asf_time_to_ms': (NUMBER, lambda r: [Qword(r.randrange(1 << r.randrange(1, 45)))], 8),
    # without a file or a decoder, or without the place for what they find
    'decoder_read_own_data': (NUMBER, lambda r: one_is_missing(r, [bytes(8), whole_numbers([5]), 0, bytes(4)], (0, 1)), 16),
    'asf_close': (NUMBER, lambda r: [bytes(8)], 4),
    'asf_get_info': (NUMBER, lambda r: one_is_missing(r, [bytes(0x400), bytes(0x28)], (0, 1)), 8),
    'asf_seek': (NUMBER, lambda r: one_is_missing(r, [bytes(0x400), 5], (0,)), 8),
    'asf_decode_block': (NUMBER, lambda r: one_is_missing(r, [bytes(0x400)], (0,)), 4),
    'asf_take_samples': (NUMBER, lambda r: one_is_missing(r, [bytes(0x400), bytes(8), bytes(8), 2], (0, 1, 2)), 16),
    'asf_feed_decoder': (NUMBER, lambda r: one_is_missing(r, [bytes(8), whole_numbers([5]), 0, bytes(4)], (0, 1)), 16),
    'asf_get_texts': (NUMBER, lambda r: one_is_missing(r, [bytes(0x400), bytes(0x40)], (0, 1)), 8),
    'asf_copy_from_header': (NUMBER, lambda r: [bytes(0x400), 0, r.randrange(2), 0], 16),
    'asf_read_header': (NUMBER, lambda r: [0, r.randrange(2)], 8),
    'asf_read_packet_header': (NUMBER, lambda r: [0], 4),
    'asf_read_payload_header': (NUMBER, lambda r: [0], 4),
    'decoder_close': (NUMBER, lambda r: [bytes(8)], 4),
    'decoder_reset': (NUMBER, lambda r: one_is_missing(r, [bytes(8)], (0,)), 4),
    'decoder_begin_superframe': (NUMBER, lambda r: one_is_missing(r, [bytes(8)], (0,)), 4),
    'decoder_decode_block': (NUMBER, lambda r: one_is_missing(r, [bytes(8)], (0,)), 4),
    'decoder_take_samples': (NUMBER, lambda r: one_is_missing(r, [bytes(8), whole_numbers([3]), bytes(8), 6], (0,)), 16),
}
# those that take records with addresses
RECORDS = {
    'channel_noise_levels': (None, noise_bands, 28),
    'channel_band_factor': (float, lambda r: [record_of(0x430, {0: r.uniform(0.1, 9)}), record_of(0x70, {0x34: r.randrange(40, 60)}),
                                              Hidden((whole_numbers([r.randrange(-90, 40) for _ in range(12)]),)), Address((1, 4, 2)), r.randrange(12)], 12),
}


@cases(len(SINGLE))
def single_functions(o, r, turn):
    """Functions of the decoder one by one: see native/tests/single_calls.py."""
    prepare(o)
    return single_case(o, r, SINGLE, turn, SINGLE_CALL, times=24)


@cases(len(RECORDS), not_with_64_bits='these records hold addresses, and are longer there')
def functions_with_records(o, r, turn):
    """Functions that get a record with addresses."""
    prepare(o)
    return single_case(o, r, RECORDS, turn, SINGLE_CALL, times=40)


TESTS = Calculations('wmadec', [whole, odd_files, ways_that_no_title_has, headers, cut_off, without_memory, single_functions, functions_with_records, values_of('wmadec')], {
    'samples': samples_near(1, 0.001), 'floats of single functions': floats_near(1e-5), 'records of single functions': words_near(1e-5)})
# source file, a text in it, what stands there instead, and what that does
FAULTS = [
    ('block_header.c', '\t\tif (values[i] > largest)', '\t\tif (values[i] >= largest + 2)',
     'the largest weight of a block is not always found'),
    ('asf_stream.c', 'stream->payload.object_time - stream->preroll', 'stream->payload.object_time',
     'the time that is reached by a jump counts from the wrong start'),
    ('audio_file.cpp', 'wanted_position - old >= buffer_size >> 1', 'wanted_position - old >= buffer_size >> 2',
     'the object reads ahead on the disk when a quarter of its buffer is done, not a half'),
    ('audio_file.cpp', 'buffer_size + (has_no_spare ? 0 : k_spare_bytes)', 'buffer_size', 'a read never uses the spare bytes after the ring'),
    ('output.c', '\t\t\tvalue = TIMES(-sine, *output++) + (*overlap | high);', '\t\t\tvalue = TIMES(sine, *output++) + (*overlap | high);',
     'the slower writer adds the start of a block with the wrong sign'),
    ('block_header.c', '/ ((float)codec->sample_rate) + 0.5f)', '/ ((float)codec->sample_rate) + 1.5f)',
     'the noise begins one line too high'),
    ('bit_reader.c', 'if (distance != 1 && distance + 16 != 1)', 'if (0)', 'the decoder does not see that a superframe is missing'),
    ('decoder.c', 'if (decoder->bits.header - decoder->codec->superframe_number != 0)', 'if (0)',
     'where superframes have no head the next one begins at the wrong place'),
    ('codec_setup.c', 'if (codec->bits_per_sample <= 0.625f)', 'if (0)', 'at the lowest rates the noise begins at the same line as at others'),
    ('audio_file.cpp', 'if (WaitForSingleObject(paused_event, k_pause_timeout) != 0)', 'if (0)', 'a jump does not mind that the thread goes on decoding'),
    ('wmadec/from_executable.c', 'g_levels_high, 474, 0x39bc50', 'g_levels_high, 474, 0x39bc52', 'each size of a value is that of the next code'),
    ('wmadec/from_executable.c', 'g_exponents_up, 50,', 'g_exponents_up, 40,', 'the largest weights are missing'),
    ('wmadec/from_executable.c', 'NUMBERS(float, g_line_spectrum,', 'NUMBERS(uint16_t, g_line_spectrum,', 'half of a table is read: its numbers are taken for short ones'),
    ('wmadec/variables.c', '(i + 0.5) * k_pi', 'i * k_pi', 'the curve with which blocks overlap is half a sample off'),
]
