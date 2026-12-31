"""The film decoder: made-up films (film_stream.py) are opened, decoded and copied to surfaces of all formats, as the game does it, and the sound is
taken. The helper threads of the player take turns with it: such a turn is a call of the thread's function, see native/bink/program.c."""
import collections
import struct

import unicorn
from unicorn import x86_const as x86

import film_stream
from beside import AT, block, cases, number, original
from compare_values import values_of
from calculating import Calculations, floats_near, instructions, samples_near

# the steps of native/bink/program.c
(DECODE, COPY, NEXT, WAIT, COPY_WHOLE, PAUSE, TURN_SOUND_ON, SET_BINS, SET_VOLUMES, RUNS_DRY, HELPER, OPEN, CHOOSE, CLOSE, WORK, UNTIL_DUE, DISC,
 SOUND_SYSTEM) = range(18)
READER, FEEDER = 1, 0                              # the numbers of the helper threads: the feeder is made first. In a film without sound the reader is number 0
# what the player asks for, as the program there writes it down
(ASKED_THREAD, ASKED_PRIORITY, ASKED_RESUME, ASKED_MUTEX, ASKED_RELEASE, ASKED_EVENT, ASKED_SET, ASKED_WAIT, ASKED_WAIT_FOR_TWO, ASKED_SLEEP, ASKED_CLOSE,
 ASKED_BINS, ASKED_VOLUMES, ASKED_PAUSE, ASKED_SOUND, ASKED_FILE) = range(16)
FIRST_HANDLE, FILE = 0x200, 0x100
INVALID_HANDLE = 0xffffffff
WAIT_TIMEOUT = 0x102
IN_MEMORY, NO_READER, COPY_ALL, NO_SKIP, SHOW_ALPHA = 0x4000000, 0x8000000, 0x80000000, 0x80000, 0x800       # k_movie_
PRELOAD, NO_FILL, SWAP_RED_BLUE, IS_OPEN = 0x2000, 0x200000, 0x10000, 0x800000              # the same; the last one is k_movie_name_is_handle
SURFACES = 3, 5, 7, 8, 9, 10, 11, 12, 13          # k_surface_
SIZES = ((1, 1), (1, 2), (1, 2), (2, 1), (2, 2), (2, 2), (1, 1), (1, 1))      # for each k_movie_size: how much wider and higher the picture is
BYTES_AT_ONCE = 0x1000
TICKS_PER_SECOND, MILLISECOND = 1000000, 1000      # as the clock of the made-up console counts
BINS, VOLUMES = (0, 1, 4, 5, 10, 11), (0x8000, 0x8000, 0x3000, 0x3000, 0x1000, 0)            # as in play there
MOVIE = {'frame': 0xc, 'shown': 0xb8, 'pictures': 0xbc, 'alphas': 0xc4, 'plane_width': 0xcc, 'plane_height': 0xd0, 'color_width': 0xd4,
         'color_height': 0xd8, 'mask': 0xdc, 'mask_size': 0xe4, 'used': 0x158, 'unchanged_blocks': 0x2f8, 'playing_count': 0x300, 'dry_count': 0x304,
         'tracks': 0x308}                          # places in s_movie
RAN_DRY = 0x5c                                     # s_track::ran_dry


class Player:
    """The original player with what native/bink/program.c gives: the file, the clock, the time stamps, the helper threads, and an output that collects the
    sound, or with ring_time one that also plays it."""

    def __init__(self, o, data, ticks_each, seed, sound_room, settings):
        self.o, self.data, self.settings = o, data, settings
        self.positions = [settings.start]                  # one for each time that the file was opened; the first one is the game's own
        self.ticks, self.ticks_each = 0, ticks_each
        self.stamp, self.stamps, self.seed = 0, 0, seed
        self.plays_nothing = 0
        self.sound, self.sound_room = b'', sound_room
        self.ring_time = settings.ring_time
        self.sound_buffer = o.place(bytes(BYTES_AT_ONCE))
        self.asked, self.objects, self.rounds, self.blocks = [], [], 0, 0
        self.refusals, self.others = settings.refusals, settings.others
        for name, function, pops in (
                ('CreateThread', self.create_thread, 24), ('CreateMutexA', self.create_mutex, 12), ('CreateEventA', self.create_event, 16),
                ('SetEvent', self.set_event, 4), ('WaitForSingleObject', self.wait_for_one, 8), ('WaitForMultipleObjects', self.wait_for_several, 16),
                ('SetThreadPriority', lambda a: self.note(ASKED_PRIORITY, a(0) - FIRST_HANDLE, a(1)), 8),
                ('ResumeThread', lambda a: self.note(ASKED_RESUME, a(0) - FIRST_HANDLE), 4),
                ('ReleaseMutex', lambda a: self.note(ASKED_RELEASE, a(0) - FIRST_HANDLE), 4), ('Sleep', lambda a: self.note(ASKED_SLEEP, a(0)), 4),
                ('CloseHandle', self.close, 4)):
            o.replace(AT[name], function, pops=pops)
        o.call(AT['movie_set_memory_functions'], o.callback(self.give_memory, 4), o.callback(lambda a: 0, 4), pops=8)
        o.replace(AT['QueryPerformanceFrequency'], self.frequency, pops=4)
        o.replace(AT['QueryPerformanceCounter'], self.counter, pops=4)
        o.replace(AT['GetTickCount'], self.tick_count)
        o.replace(AT['CreateFileA'], self.open, pops=28)
        o.replace(AT['SetFilePointer'], self.move, pops=16)
        o.replace(AT['ReadFile'], self.read, pops=20)
        self.answer_time_stamps()
        self.track_functions = [o.callback(*f) for f in (
            (self.ready, 4), (self.lock, 12), (self.unlock, 8), (lambda a: 0, 8), (lambda a: 0, 8), (self.pause, 8), (self.turn_on, 8), (lambda a: 0, 4),
            (self.set_bins, 12), (self.set_volumes, 16))]
        self.open_track_address = o.callback(self.open_track, 24)
        self.sound_systems = [0, *(o.callback(lambda a, opens=opens: self.open_track_address * opens, 4) for opens in (1, 1, 0))]
        self.set_sound_system(1)

    # the clock
    def frequency(self, a):
        self.o.write(a(0), struct.pack('<Q', TICKS_PER_SECOND))
        return int(not self.settings.has_no_counter)

    def counter(self, a):
        self.ticks += self.ticks_each
        self.o.write(a(0), struct.pack('<Q', self.ticks))
        return 1

    def tick_count(self, a):
        if self.settings.has_no_counter:
            self.ticks += self.ticks_each
        return self.ticks // 1000

    def answer_time_stamps(self):
        for address in instructions()['rdtsc']:
            if address in self.o.replaced:
                self.o.uc.hook_del(self.o.replaced[address])
            self.o.replaced[address] = self.o.uc.hook_add(unicorn.UC_HOOK_CODE, self.time_stamp, None, address, address)

    def time_stamp(self, uc, address, size, _):
        self.stamps += 1
        self.seed = (self.seed * 69069 + 1) & 0xffffffff
        self.stamp += (1 + (self.seed >> 26), self.stamps, 1000000 // self.stamps + 1)[self.settings.stamps]
        uc.reg_write(x86.UC_X86_REG_EAX, self.stamp)
        uc.reg_write(x86.UC_X86_REG_EDX, 0)
        uc.reg_write(x86.UC_X86_REG_EIP, address + size)

    # the file
    def open(self, a):
        self.note(ASKED_FILE, a(1), a(2), a(5))
        self.refusals -= 1
        if self.refusals >= 0:
            return INVALID_HANDLE
        self.positions.append(0)
        return FILE + len(self.positions) - 1

    def move(self, a):
        if a(3) == 0:
            self.positions[a(0) - FILE] = a(1)
        return self.positions[a(0) - FILE]

    def read(self, a):
        position = self.positions[a(0) - FILE]
        data = self.data[position:position + a(2)]
        self.o.write(a(1), data)
        self.o.write(a(3), struct.pack('<I', len(data)))
        self.positions[a(0) - FILE] += len(data)
        return 1

    # memory, the helper threads, and what the player waits for: as in the program
    def note(self, what, *numbers):
        self.asked += (*(number & 0xffffffff for number in (what, *numbers)), *[0] * (3 - len(numbers)))
        return 1

    def give_memory(self, a):
        self.blocks += 1
        if self.settings.memory == 1 and self.blocks % 3 == 0:
            return 0
        return 0xffffffff if 2 <= self.settings.memory < self.blocks + 2 else self.o.allocate(a(0))

    def others_choose(self, count):
        if not self.others:
            return 0
        self.others = (self.others * 69069 + 1) & 0xffffffff
        return (self.others >> 16) % count

    def new_object(self, what, *numbers, **own):
        self.objects.append({'start': 0, 'is_event': False, 'is_set': False, 'has_ended': False, **own})
        self.note(what, len(self.objects) - 1, *numbers)
        return FIRST_HANDLE + len(self.objects) - 1

    def create_thread(self, a):
        self.o.write(a(5), struct.pack('<I', len(self.objects)))
        return self.new_object(ASKED_THREAD, a(1), a(4), start=a(2), parameter=a(3))

    def create_mutex(self, a):
        return self.new_object(ASKED_MUTEX, a(1))

    def create_event(self, a):
        return self.new_object(ASKED_EVENT, a(1), a(2), is_event=True)

    def close(self, a):
        if a(0) >= FIRST_HANDLE:
            self.objects[a(0) - FIRST_HANDLE]['has_ended'] = True
        return self.note(ASKED_CLOSE, 0 if a(0) < FIRST_HANDLE else a(0) - FIRST_HANDLE + 1)

    def set_event(self, a):
        self.objects[a(0) - FIRST_HANDLE]['is_set'] = True
        return self.note(ASKED_SET, a(0) - FIRST_HANDLE)

    def wait_for_one(self, a):
        waits_for, milliseconds = self.objects[a(0) - FIRST_HANDLE], a(1)
        self.note(ASKED_WAIT, a(0) - FIRST_HANDLE, milliseconds)
        if waits_for['is_event']:
            if self.others_choose(2) == 0 if waits_for['is_set'] else self.rounds == 0:
                return 0
            self.rounds -= self.rounds != 0
            self.ticks += milliseconds * 1000
            return WAIT_TIMEOUT
        if waits_for['start'] and not waits_for['has_ended']:
            waits_for['has_ended'] = True
            return original.Instead(waits_for['start'], waits_for['parameter'])
        return WAIT_TIMEOUT if milliseconds == 0 and self.others_choose(2) else 0

    def wait_for_several(self, a):
        count, wait_for_all, milliseconds = a(0), a(2), a(3)
        handles = struct.unpack(f'<{count}I', self.o.read(a(1), 4 * count))
        chosen = self.others_choose(count + 1 if milliseconds == 0 else count)
        self.note(ASKED_WAIT_FOR_TWO, count, wait_for_all, milliseconds)
        self.note(ASKED_WAIT_FOR_TWO, handles[0] - FIRST_HANDLE, handles[-1] - FIRST_HANDLE, chosen)
        return chosen if chosen < count else WAIT_TIMEOUT

    def let_helper_run(self, which, rounds):
        threads = [one for one in self.objects if one['start'] and not one['has_ended']]
        if which < len(threads):
            self.rounds = rounds
            self.o.call(threads[which]['start'], threads[which]['parameter'], pops=4)

    # the sound output
    def set_sound_system(self, which):
        """The player gets no sound system, this one, another one, or one that cannot open tracks."""
        return self.o.call(AT['movie_set_sound_system'], self.sound_systems[which], 0, pops=8)

    def open_track(self, a):
        if self.plays_nothing:
            return 0
        self.bytes_per_second = a(1) * a(3) * (a(2) // 8)
        self.ring_size = self.bytes_per_second // 1000 * self.ring_time & ~3
        self.chunk_size = self.ring_size // 12 & ~3
        self.written, self.start = 0, None                    # the bytes that have come, and the tick at which the output has begun to play them, if it has
        # wanted_size, no_feeder, on, rate, bits, channels
        fields = {0x54: self.chunk_size if self.ring_time else 256, 0x60: int(not self.settings.wants_feeder), 0x64: 1, 0x70: a(1), 0x74: a(2), 0x78: a(3)}
        track = bytearray(0x17c)
        struct.pack_into('<10I', track, 0, *self.track_functions)
        for place, value in fields.items():
            struct.pack_into('<I', track, place, value)
        self.o.write(a(0), track)
        return 1

    def ready(self, a):
        if self.o.read(a(0) + 0x64, 4) == bytes(4):
            return 0
        if not self.ring_time:
            return int(self.sound_room != 0)
        played = 0
        if self.start is not None:
            played = (self.ticks - self.start) * self.bytes_per_second // TICKS_PER_SECOND & ~3
            if played > self.written:
                self.o.write(a(0) + RAN_DRY, struct.pack('<I', 1))
                self.written = played + 2 * self.chunk_size
        self.sound_room = self.ring_size - (self.written - played)
        return int(self.sound_room >= (4 if self.start is None else self.chunk_size))

    def lock(self, a):
        self.o.write(a(1), struct.pack('<I', self.sound_buffer))
        self.o.write(a(2), struct.pack('<I', min(self.sound_room, BYTES_AT_ONCE)))
        return 1

    def unlock(self, a):
        self.sound += self.o.read(self.sound_buffer, a(1))
        self.sound_room -= a(1)
        self.written += a(1)
        if self.start is None and self.written >= self.ring_size:
            self.start = self.ticks
        return 1

    def set_bins(self, a):
        for i, mixbin in enumerate(struct.unpack(f'<{a(2)}I', self.o.read(a(1), 4 * a(2)))):
            self.note(ASKED_BINS, a(2), i, mixbin)

    def set_volumes(self, a):
        for mixbin, volume in zip(*(struct.unpack(f'<{a(3)}I', self.o.read(a(place), 4 * a(3))) for place in (1, 2))):
            self.note(ASKED_VOLUMES, a(3), mixbin, volume)

    def pause(self, a):
        self.note(ASKED_PAUSE, a(1))
        return a(1)

    def turn_on(self, a):
        self.note(ASKED_SOUND, a(1))
        if a(1) and self.o.read(a(0) + 0x64, 4) == bytes(4):
            self.written, self.start = 0, None
        self.o.write(a(0) + 0x64, struct.pack('<I', a(1)))
        return a(1)

    def take_sound(self):
        """The sound, and what the player has asked for, since the last answer."""
        sound, self.sound, asked, self.asked = self.sound, b'', self.asked, []
        return [('sound', sound), ('what it has asked for', struct.pack(f'<{len(asked)}I', *asked))]


# s_settings of the program
Settings = collections.namedtuple('Settings', 'start refusals memory has_no_counter wants_feeder others ring_time stamps', defaults=[0] * 8)


def play(o, film, ticks_each, seed, sound_room, pitch, rows, flags, steps, settings):
    """What native/bink/program.c does with a case, with the original."""
    player = Player(o, film, ticks_each, seed, sound_room, settings)
    name = o.allocate(len(film) + 4) if flags & IN_MEMORY else FILE if flags & IS_OPEN else o.place(b'film\0')      # as in the program: a word after the film
    if flags & IN_MEMORY:                          # can be read
        o.write(name, film)
    movies = [o.call(AT['movie_open'], name, flags, pops=8), 0]
    found, movie = [('the film is open', int(movies[0] != 0)), *player.take_sound()], movies[0]
    surface = o.place(b'\xcd' * (abs(pitch) * rows))

    def value(name, index=0):
        return struct.unpack('<I', o.read(movie + MOVIE[name] + 4 * index, 4))[0]
    for action, *parameters in steps if movie else ():
        player.sound_room = sound_room
        if action == DECODE:
            found.append(('result of decoding', o.call(AT['movie_decode_frame'], movie, pops=4)))
            found.append(('unchanged blocks', value('unchanged_blocks')))
            size, shown = value('plane_width') * value('plane_height'), value('shown')
            found.append(('picture', o.read(value('pictures', shown), size + value('color_width') * value('color_height') * 2)))
            found.append(('transparency', o.read(value('alphas', shown), size) if value('alphas') else b''))
            found.append(('mask', o.read(value('mask'), value('mask_size'))))
        elif action == COPY:
            copy_flags, x, y, *part = parameters
            found.append(('result of copying', o.call(AT['movie_copy_part'], movie, surface, pitch, rows, x, y, *part, copy_flags, pops=44)))
            found.append(('surface', o.read(surface, abs(pitch) * rows)))
        elif action == NEXT:
            o.call(AT['movie_next_frame'], movie, pops=4)
            found.append(('number of the frame', value('frame')))
        elif action == WAIT:
            found.append(('result of waiting', o.call(AT['movie_wait'], movie, pops=4)))
        elif action == COPY_WHOLE:
            copy_flags, x, y = parameters
            found.append(('result of copying', o.call(AT['movie_copy'], movie, surface, pitch, rows, x, y, copy_flags, pops=28)))
            found.append(('surface', o.read(surface, abs(pitch) * rows)))
        elif action == PAUSE:
            found.append(('result of a pause', o.call(AT['movie_pause'], movie, *parameters, pops=8)))
        elif action == TURN_SOUND_ON:
            found.append(('whether it sounds', o.call(AT['movie_turn_sound_on'], movie, *parameters, pops=8)))
        elif action in (SET_BINS, SET_VOLUMES):
            track, count = parameters
            bins, volumes = o.place(struct.pack('<6I', *BINS)), o.place(struct.pack('<6i', *VOLUMES))
            if action == SET_BINS:
                o.call(AT['movie_set_mixbins'], movie, track, bins, count, pops=16)
            else:
                o.call(AT['movie_set_mixbin_volumes'], movie, track, bins, volumes, count, pops=20)
        elif action == RUNS_DRY:
            if value('playing_count'):
                o.write(value('tracks') + RAN_DRY, struct.pack('<I', 1))
        elif action == HELPER:
            player.let_helper_run(*parameters)
            found.append(('bytes that were read ahead', value('used')))
        elif action == OPEN:
            more_flags, player.plays_nothing = parameters
            movies[1] = o.call(AT['movie_open'], name, flags | more_flags, pops=8)
            player.plays_nothing = 0
            found.append(('the film is open twice', int(movies[1] != 0)))
        elif action == CHOOSE:
            movie = movies[parameters[0]]
        elif action == CLOSE:
            o.call(AT['movie_close'], movies[parameters[0]], pops=4)
            movies[parameters[0]] = 0
        elif action == WORK:
            player.ticks += parameters[0]
        elif action == UNTIL_DUE:
            looks = 1
            while o.call(AT['movie_wait'], movie, pops=4):
                looks += 1
            found += [('looks at the clock', looks), ('time', player.ticks // MILLISECOND), ('times that the sound ran dry', value('dry_count'))]
        elif action == DISC:
            player.data = film[:parameters[0]]
        elif action == SOUND_SYSTEM:
            found.append(('whether it can open tracks', player.set_sound_system(*parameters)))
        found += player.take_sound()
    for movie in movies:
        o.call(AT['movie_close'], movie, pops=4)
    return found + player.take_sound()


def run(o, name, film, ticks_each, seed, sound_room, pitch, rows, flags, steps, settings=Settings()):
    message = struct.pack('<3IiII', ticks_each, seed, sound_room, pitch, rows, flags) + block(struct.pack(f'<{len(settings)}I', *settings)) + block(film)
    message += block(b''.join(struct.pack('<8I', *step, *[0] * (8 - len(step))) for step in steps))
    return name, message, play(o, film, ticks_each, seed, sound_room, pitch, rows, flags, steps, settings)


def new_film(o, *settings, **more):
    """A film_stream.Film. The codes in which a film is written are those of the original."""
    if not film_stream.CODES:
        film_stream.read_codes(o)
    return film_stream.Film(*settings, **more)


def made_up_film(o, r, turn):
    version = r.choice('iiihgf')
    width, height = r.choice(((64, 48), (80, 32), (96, 64))) if r.random() < 0.6 else (r.randrange(8, 100), r.randrange(8, 80))
    flags = (film_stream.ALPHA if r.random() < 0.4 else 0) | (film_stream.GRAY if r.random() < 0.15 else 0)
    tracks = [film_stream.Track(r, r.choice((11025, 22050, 32000, 44100, 48000)), r.choice((1, 2)), r.random() < 0.8, r.random() < 0.5,
                                r.choice((8000, 40000, 100000)), number) for number in range(r.choice((0, 1, 1, 2)))]
    return new_film(o, r, version, width, height, r.randrange(2, 6), flags, tracks, r.choice(((30, 1), (2997, 100), (15, 1))))


def steps_for(r, film, copies, waits=False):
    """Decodes all frames and one more, which is the first again. copies: flags for the copies to a surface; each picture gets the next ones."""
    steps = []
    for i in range(len(film.frames) + 1):
        steps.append((DECODE,))
        steps += copies[i % len(copies)] if copies else []
        if waits:
            steps.append((WAIT,))
        steps.append((NEXT,))
    return steps


@cases(60)
def whole(o, r, turn):
    """Films as an encoder makes them: pictures, transparency and sound."""
    film = made_up_film(o, r, turn)
    flags = film_stream.ALPHA | (IN_MEMORY if turn % 2 else NO_READER)
    name = f'version {film.version}, {film.width}x{film.height}, {len(film.frames)} frames, {len(film.tracks)} tracks'
    return run(o, name, film.packed(), 100, r.getrandbits(32), r.choice((0x8000, 0x3000)), 16, 1, flags, steps_for(r, film, [], turn % 3 == 0))


@cases(120)
def copies(o, r, turn):
    """Pictures on surfaces: every pixel format and every size, parts of a picture, surfaces that are upside down, and pictures that come too late."""
    film = made_up_film(o, r, turn)
    size = turn % 8
    wider, higher = SIZES[size]
    width, height = film.width * wider, film.height * higher
    space = r.choice((0, 0, 0, 1, 2, 5, 16))
    pitch = ((width + 2 * space) * 4 + 15) // 16 * 16
    rows = height + 2 * space
    sound = bool(film.tracks)
    choices = []
    for _ in film.frames:
        now = []
        for _ in range(r.choice((1, 1, 2))):
            flags = SURFACES[(turn // 8 + len(choices)) % 9] | r.choice((0, 0, COPY_ALL)) | r.choice((0, 0, NO_SKIP)) | r.choice((0, 0, 0, SHOW_ALPHA))
            x, y = (r.randrange(space + 1), r.randrange(space + 1)) if space else (0, 0)
            part = 0, 0, width, height
            if r.random() < 0.3:
                begin = r.randrange(width // 2) // 16 * 16, r.randrange(height // 2) // 16 * 16
                if flags & COPY_ALL:
                    begin = r.randrange(width // 2), r.randrange(height // 2)
                part = *begin, r.randrange(1, width - begin[0] + 1), r.randrange(1, height - begin[1] + 1)
            now.append((COPY, flags, x, y, *part))
        choices.append(now)
    ticks_each = r.choice((100, 100, 4000, 20000)) if sound else 100
    open_flags = (film_stream.ALPHA if r.random() < 0.8 else 0) | size << 28 | IN_MEMORY
    name = (f'version {film.version}, {film.width}x{film.height}, size {size}, formats {[c[0][1] & 15 for c in choices]}'
            + (', upside down' if turn % 7 == 0 else ''))
    return run(o, name, film.packed(), ticks_each, r.getrandbits(32), 0x8000, -pitch if turn % 7 == 0 else pitch, rows, open_flags,
               steps_for(r, film, choices, turn % 2 == 0))


@cases(24)
def to_the_end(o, r, turn):
    """Films as the game plays them: four speakers, the sound starts when the output is full, each picture waits until it is due, and the last one stays as
    long as the others. In every second film the sound in the file comes too late, or the computer is too slow for some pictures or for all."""
    trouble = ('none', 'late sound', 'none', 'slow for some pictures', 'none', 'too slow')[turn % 6]
    track = film_stream.Track(r, r.choice((22050, 44100)), r.choice((1, 2)), True, r.random() < 0.7, 0x20000, 0)
    film = new_film(o, r, r.choice('ih'), 48, 32, r.randrange(35, 60), 0, [track], r.choice(((30, 1), (2997, 100))),
                    r.uniform(0.05, 0.25) if trouble == 'late sound' else 0.75)
    period = TICKS_PER_SECOND * film.rate[1] // film.rate[0]          # from one picture to the next
    steps = [(SET_BINS, 0, 4), (SET_VOLUMES, 0, 4)]
    for i in range(len(film.frames)):
        if i:
            steps.append((UNTIL_DUE,))
        slow = trouble == 'too slow' or trouble == 'slow for some pictures' and r.random() < 0.2
        steps += (DECODE,), (WORK, period * r.randrange(3, 7) if slow else r.randrange(period // 2)), (NEXT,), (COPY_WHOLE, SURFACES[0] | COPY_ALL, 0, 0)
    steps.append((UNTIL_DUE,))
    name = f'version {film.version}, {len(film.frames)} frames, rate {track.rate}, {track.channels} channels, trouble: {trouble}'
    return run(o, name, film.packed(), r.randrange(300, 1500), r.getrandbits(32), 0, 48 * 4, 32, NO_READER, steps,
               Settings(ring_time=r.choice((300, 450, 600))))


@cases(144)
def converters(o, r, turn):
    """Each pixel format in each size, with colors and without, all blocks and only those that have changed. By the time stamps now one of
    two ways is quicker, now the other."""
    surface, size, gray, still = SURFACES[turn % 9], (0, 3, 1, 4)[turn // 9 % 4], turn // 36 % 2, turn // 72
    wider, higher = SIZES[size]
    rows = 160 if higher == 2 and not still else 32         # so many that within one picture one of two ways to double the height wins, see choose_height
    film = new_film(o, r, 'i', 48, rows, 3, film_stream.ALPHA | film_stream.GRAY * gray, [], still=still)
    width, height = film.width * wider, film.height * higher
    flags = surface | COPY_ALL * (turn % 2)
    # whole pictures, and a part that begins and ends inside of a block, for which the player needs the slow converters
    part = (COPY, flags, 1, 1, wider * 3, higher * 3, width - wider * 7, height - higher * 8)
    copies = [[(COPY_WHOLE, flags, 0, 0), part, (COPY_WHOLE, flags, 0, 0)], [(COPY_WHOLE, flags, 1, 1)] * 4]
    return run(o, f'format {surface}, size {size}' + ', gray' * gray + ', little changes' * still, film.packed(), 100, r.getrandbits(32), 0,
               ((width + 2) * 4 + 15) // 16 * 16, height + 2, film_stream.ALPHA | size << 28 | IN_MEMORY, steps_for(r, film, copies),
               Settings(stamps=(turn // 36 + turn) % 3))


WIDTHS = 8, 24, 160, 320, 640, 1280, 1920, 2560


@cases(len(WIDTHS))
def widths(o, r, turn):
    """Films from one block of pixels to the widest pictures of their time. A film says how much of each kind of data a row of blocks has, and
    these numbers have more bits the wider its picture is."""
    film = new_film(o, r, 'i', WIDTHS[turn], 16, 3, film_stream.ALPHA, [])
    return run(o, f'{WIDTHS[turn]} pixels', film.packed(), 100, r.getrandbits(32), 0, 16, 1, film_stream.ALPHA | IN_MEMORY, steps_for(r, film, []))


@cases(len(SURFACES))
def two_kinds(o, r, turn):
    """Two films are open at the same time, and one of them has red and blue in each other's places. Pictures of both go to a surface in turns, whole
    and in parts."""
    film = new_film(o, r, 'i', 48, 32, 4, 0, [])
    copy = (COPY_WHOLE, SURFACES[turn] | COPY_ALL, 0, 0), (COPY, SURFACES[turn] | COPY_ALL, 1, 1, 3, 3, 41, 25)
    steps = [(DECODE,), *copy, (OPEN, SWAP_RED_BLUE, 0), (CHOOSE, 1), (DECODE,), *copy, (CHOOSE, 0), (NEXT,), (DECODE,), *copy, (CHOOSE, 1), *copy]
    return run(o, f'format {SURFACES[turn]}', film.packed(), 100, r.getrandbits(32), 0, 48 * 4, 32, IN_MEMORY, steps)


@cases(24)
def helper_threads(o, r, turn):
    """Films that are read ahead, with sound that a helper thread hands over. Between two calls of the player each helper goes on for some rounds, and in every
    second case it finds now and then that somebody else is at work. In others the sound runs dry, stops, or a second film is open, too."""
    tracks = [film_stream.Track(r, r.choice((11025, 22050)), 1, True, True, 40000, 0)] * (turn % 6 != 5)
    film = new_film(o, r, 'i', 80, 64, 14, 0, tracks, (3, 1))
    helpers, steps = (FEEDER, READER) if tracks and turn % 4 != 3 else (0,), []
    for frame in range(len(film.frames) + 2):
        steps += [(HELPER, which, r.randrange(3)) for which in r.sample(helpers, len(helpers))]
        steps += [(DECODE,), (WAIT,)]
        if turn % 3 == 0 and frame % 4 == 2:
            steps += [(RUNS_DRY,)]
        if turn % 3 == 1 and frame % 5 == 3:
            steps += [(TURN_SOUND_ON, 0), (WAIT,), (TURN_SOUND_ON, 1), (PAUSE, 1), (WAIT,), (HELPER, 0, 1), (PAUSE, 0)]
        if turn % 3 == 2 and frame in (2, 9):
            steps += [(OPEN, 0, 0), (HELPER, 0, 2), (CHOOSE, 1), (DECODE,), (NEXT,), (CHOOSE, 0), (HELPER, 0, 1), (CLOSE, 1)]
        steps += [(SET_BINS, 0, 1 + frame % 6), (SET_VOLUMES, frame % 2, 1 + frame % 6), (NEXT,)]
    if turn % 3 == 2:                              # the first film goes, and the second one keeps both helpers, or only one of them
        steps += [(OPEN, *((0, 0), (NO_READER, 0), (0, 1))[turn // 3 % 3]), (CLOSE, 0), (CHOOSE, 1), (HELPER, 0, 1), (DECODE,)]
    settings = Settings(wants_feeder=int(turn % 4 != 3), others=r.getrandbits(32) | 1 if turn % 2 else 0)
    return run(o, f'{len(film.packed())} bytes, {len(tracks)} tracks', film.packed(), 100, r.getrandbits(32), 0x3000, 16, 1, 0, steps, settings)


OPENINGS = (
    ('a file that is open, with the film in its middle', IS_OPEN, Settings(start=36)),
    ('a file that somebody writes', 0, Settings(refusals=1)),
    ('no such file', 0, Settings(refusals=2)),
    ('memory of the game and of the C library', 0, Settings(memory=1)),
    ('no memory for the film', 0, Settings(memory=2)),
    ('no memory for its pictures', 0, Settings(memory=3)),
    ('no memory for the whole file', PRELOAD, Settings(memory=4)),
    ('no memory, with a film that is in memory', IN_MEMORY, Settings(memory=3)),
    ('no counter for the clock', NO_READER, Settings(has_no_counter=1)),
    ('nothing is read ahead at first', NO_FILL, Settings()))


@cases(3 * len(OPENINGS))
def openings(o, r, turn):
    """Files that are open already or cannot be opened, memory that is short, films of another kind, and one that shows a picture for three seconds."""
    what, flags, settings = OPENINGS[turn % len(OPENINGS)]
    film = new_film(o, r, 'i', 64, 48, 12, 0, [], ((3, 1), (1, 3), (30, 1))[turn // len(OPENINGS)])
    data = bytearray(film.packed())
    if settings == Settings() and turn >= len(OPENINGS):
        # the first four bytes are the letters of the format, and behind the size comes the number of frames
        what, place, value = ((), ('a film of another kind', 0, 0x42494b), ('a film without pictures', 8, 0))[turn // len(OPENINGS)]
        struct.pack_into('<I', data, place, value)
    steps = [step for _ in range(6) for step in ((DECODE,), (DECODE,), (WAIT,), (NEXT,), (HELPER, 0, 1))]
    return run(o, what, bytes(settings.start) + data, 100, r.getrandbits(32), 0, 16, 1, flags, steps, settings)


# What goes wrong in the run in_trouble, the width, the height and the frames of the film. A short film is in memory as a whole; of a longer one only the next
# second is, in a ring of parts that are read ahead.
TROUBLES = (('a late game', 64, 48, 6), ('many minutes', 64, 48, 6), ('a bad disc', 80, 64, 18), ('another sound system', 64, 48, 6),
            ('no sound for a moment', 128, 96, 45))


@cases(30)
def in_trouble(o, r, turn):
    """The game or the drive is late: seconds go by between two frames, or minutes before a film begins again. The drive gives less than the player wants from
    some place on, or the game changes the sound system while a film is open. Parts of the picture that are copied go over its edges."""
    kind, has_sound = turn % 5, turn // 5 % 2 == 0
    what, *picture = TROUBLES[kind]
    tracks = [film_stream.Track(r, r.choice((11025, 22050)), 1, True, True, 40000, 0)] * has_sound
    frames_a_second = 30 if what == 'no sound for a moment' else (10, 30, 3)[turn // 10]
    film = new_film(o, r, 'i', *picture, 0, tracks, (frames_a_second, 1))
    size, steps = len(film.packed()), []
    for frame in range(20):
        if what == 'a late game':                      # once, or now and then
            steps += [(WORK, MILLISECOND * ((400 if frame == 2 else 110) if turn == 0 else r.choice((0, 30, 90, 90, 400, 2000))))]
        elif what == 'many minutes':                   # so many that the sound begins again with the film
            steps += [(WORK, 60 * TICKS_PER_SECOND)]
        elif what == 'a bad disc' and frame == 3:      # the end of the file cannot be read any more, or half of it
            steps += [(DISC, size - 100 if has_sound else r.randrange(size // 2, size))]
        elif what == 'another sound system' and frame in (1, 5):
            steps += [(SOUND_SYSTEM, which) for which in (0, 3, 1, 2)]
        elif what == 'no sound for a moment' and frame > 2:
            steps += [(RUNS_DRY,)]
        steps += [(DECODE,), (WAIT,), (COPY, 3 | COPY_ALL * (frame % 2), 0, 0, 0, 0, 64, 48)]
        if frame % 4 == 1:
            steps += [(COPY, 3, 0, 0, 80, 0, 16, 16), (COPY, 3, 0, 0, 0, 50, 16, 16), (COPY, 3, 0, 0, 32, 32, 64, 48), (WAIT,)]
        steps += [(NEXT,)]
    settings = Settings(wants_feeder=int(turn % 2), others=r.getrandbits(32) | 1 if turn // 10 == 1 else 0)
    return run(o, f'{what}, {len(tracks)} tracks', film.packed(), 100, r.getrandbits(32), 0x1000, 512, 96, 0, steps, settings)


TRANSFORM = 0x371d60                               # rdft of Ooura's package, which the decoder of the sound calls


@cases(22)
def transforms(o, r, turn):
    """The Fourier transform of the sound, for all lengths up to that of the longest block. The decoder itself has none below 512."""
    count, sign = 2 << turn // 2, 1 - turn % 2 * 2
    data = struct.pack(f'<{count}f', *(r.uniform(-1000, 1000) for _ in range(count)))
    place, work, table = o.place(data), o.place(bytes(4 * 64)), o.place(bytes(4 * count + 4))
    o.call(TRANSFORM, count, sign, place, work, table, pops=20)
    return f'{count} numbers, direction {sign}', number(0) + number(sign) + block(data), [('the transform', o.read(place, 4 * count))]


# each case gets a program of its own, because the player keeps tables and choices for the next film
TESTS = Calculations('bink', [whole, copies, to_the_end, converters, widths, two_kinds, helper_threads, openings, in_trouble, transforms, values_of('bink')],
                     {'sound': samples_near(1, 0.001), 'the transform': floats_near(1e-3)}, alone=True)
# source file, a text in it, what stands there instead, and what that does
FAULTS = [
    ('convert_tables.c', '#define LEVEL(i) (((i) - 16) * 32173 / 32768)', '#define LEVEL(i) (((i) - 16) * 32172 / 32768)',
     'a few levels of brightness on the surface are one too low'),
    ('lists.c', '(color & 0x7f)) + 0x80));', '(color & 0x7f)) + 0x7f));',
     'colors in films of the older versions are one too dark'),
    ('track_decoder.c', '(sign ? minus_level : level)', '(sign ? level : minus_level)',
     'the sound has its waves upside down'),
    ('movie.c', 'if (movie->tracks[i].ran_dry)', 'if (movie->tracks[i].ran_dry && movie->sync_time == 0)',
     'a film whose sound has run dry goes on without waiting for more'),
    ('movie.c', 'end_showing(movie, now);\n\tmovie_read_frame(', 'if (movie->frame >= movie->frame_count)\n\t\tmovie_reset_clock(movie);\n\tmovie_read_frame(',
     'the last picture of a film does not stay as long as the others'),
    ('convert_rgba4444.c', '(u16)(g_gray_16[*from++]', '(u16)(g_gray_16[(u8)~*from++]', 'pictures without colors are negatives in one format'),
    ('worker.c', 'else if (urgency >= sorted->urgency)', 'else if (urgency <= sorted->urgency)', 'the least urgent job of a helper thread comes first'),
    ('movie_file.c', 'add_to(&io->used, got);', 'add_to(&io->used, got - 4);', 'four bytes that were read ahead do not count'),
    ('movie_file.c', 'FILE_SHARE_READ | FILE_SHARE_WRITE', 'FILE_SHARE_READ', 'a film that somebody still writes cannot be opened'),
    ('convert.c', '\t\tg_red_blue_swapped = 0;\n\t\tSWAP_SLOW_TABLES\n', '\t\tg_red_blue_swapped = 0;\n',
     'after a film with red and blue exchanged the ends of rows have wrong colors in the next one'),
    ('plane_decoder.c', 'start_list(&patterns, width, 8, 8, 0, lists[_list_patterns]);', 'start_list(&patterns, width, 4, 8, 0, lists[_list_patterns]);',
     'in a wide film the length of a list is read with a bit too few'),
    ('movie.c', 'if (time - movie->begin_time > k_sound_restart_time)', 'if (0)', 'the sound does not begin again with a film that has run for minutes'),
    ('movie.c', 'movie->sync_time = now;\n\t\t\t\t\tmovie->sync_frame = movie->decoded_count - 1;',
     'movie->sync_time = now;\n\t\t\t\t\tmovie->sync_frame = movie->decoded_count;', 'after a long pause of the game the next frame comes too late'),
    ('movie_file.c', '\t\tif (bytes < size)\n\t\t\tio->error = 1;\n', '', 'nobody notices that the last frames of a film cannot be read'),
    ('fftsg.c', 'void cftx020(double *a)\n{\n    double x0r, x0i;\n    \n    x0r = a[0] - a[2];', 'void cftx020(double *a)\n{\n    double x0r, x0i;\n    \n'
     '    x0r = a[2] - a[0];', 'the shortest transform has the wrong sign'),
    ('bink/from_executable.c', 'g_codes_9, 64, 0x43bbf0', 'g_codes_9, 64, 0x43bbb0', 'one of the sixteen codes comes from the address of another one'),
    ('bink/from_executable.c', 'g_transform_factors, 16 * 64,', 'g_transform_factors, 15 * 64,', 'the factors for the last step of quality are missing'),
    ('bink/from_executable.c', 'NUMBERS(int32_t, g_transform_factors_moved,', 'NUMBERS(int16_t, g_transform_factors_moved,',
     'half of a table is read: its numbers are taken for short ones'),
    ('bink/variables.c', 'writable_g_second_color_masks_wide, 2);', 'writable_g_second_color_masks_wide, 1);', 'two pixels of two colors have a mask for one'),
]
