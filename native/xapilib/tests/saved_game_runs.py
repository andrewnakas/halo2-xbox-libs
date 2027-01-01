"""Runs of the base library: saved games, added content and signatures. The keys of the console are made up, see BaseKernel."""
import hashlib
import hmac
import random
import struct

from base_console import (ACCESS_DENIED, CREATE_NEW, EXISTS, FOLDER, INVALID, NO_MORE_FILES, NO_SUCH_PATH, OPEN_ALWAYS, OPEN_EXISTING, last_error, open_file,
                          run, text_at, wide, wide_at, write)
from base_kernel import LANGUAGE, OTHER_TITLES, TITLE, made_up_key, number

NO_MATCH, CANNOT_MAKE, NOT_SUPPORTED = 1169, 82, 50    # errors of Win32
NO_COPY = 1                                            # a flag of XCreateSaveGame
NAME, FOLDER_OF, OFFERING, FILE_NAME = 0x244, 0x140, 0x140, 0x2c    # places in the records of a search
ROAMABLE, LOCAL, PLAIN = 0, 1, 2                       # kinds of signatures


def saved_games(g, root='U:\\'):
    """Lists the saved games. Returns name -> folder."""
    record, found = g.place(bytes(0x344)), {}
    handle = g.call('XFindFirstSaveGame', root, record)
    more = handle != INVALID
    while more:
        found[wide_at(g, record + NAME, 128)] = text_at(g, record + FOLDER_OF)
        more = g.call('XFindNextSaveGame', handle, record)
    if handle != INVALID:
        g.expect('the search has failed', last_error(g) == NO_MORE_FILES)
        g.expect('the search does not end', g.call('XFindClose', handle) == 1)
    return found


@run
def saved_games_made(g):
    """The game saves, lists what it has saved, writes a file into the folder of a saved game, and deletes one."""
    folder, names = g.place(bytes(260)), ('Chapter 1', 'Der große Krieg', '第三章', 'x' * 127)
    g.expect('there are saved games', saved_games(g) == {})
    folders = {}
    for name in names:
        g.expect(f'{name} cannot be made', g.call('XCreateSaveGame', 'U:\\', wide(name), OPEN_ALWAYS, NO_COPY if name == names[1] else 0, folder, 260) == 0)
        folders[name] = text_at(g, folder)
        file = open_file(g, folders[name] + 'game.sav')
        g.expect('it cannot be written', write(g, file, name.encode()) == len(name.encode()))
        g.call('CloseHandle', file)
    found = saved_games(g)
    g.expect(f'the list has {found}', found == folders and len(set(folders.values())) == len(names))
    g.expect('it can be copied', 'NoCopy=1' in g.kernel.file('\\??\\' + folders[names[1]] + 'SaveMeta.xbx').decode('utf-16'))
    # the same name again
    g.wait(5000)
    g.expect('it is gone', g.call('XCreateSaveGame', 'U:\\', wide(names[0]), OPEN_EXISTING, 0, folder, 260) == 0)
    g.expect('it is another one', text_at(g, folder) == folders[names[0]])
    g.expect('it is new', g.call('XCreateSaveGame', 'U:\\', wide(names[0]), CREATE_NEW, 0, folder, 260) == EXISTS)
    g.expect('there is one', g.call('XCreateSaveGame', 'U:\\', wide('Chapter 2'), OPEN_EXISTING, 0, 0, 0) == NO_SUCH_PATH)
    g.expect('it cannot be deleted', g.call('XDeleteSaveGame', 'U:\\', wide(names[0])) == 0)
    g.expect('it is deleted twice', g.call('XDeleteSaveGame', 'U:\\', wide(names[0])) != 0)
    del folders[names[0]]
    g.expect('it is still in the list', saved_games(g) == folders)


@run
def saved_games_in_the_way(g):
    """Folders that are no saved games stand among them, and one belongs to another name."""
    folder = g.place(bytes(260))
    g.call('XCreateSaveGame', 'U:\\', wide('First'), OPEN_ALWAYS, 0, folder, 260)
    first = text_at(g, folder)
    g.kernel.file('\\??\\U:\\000000000000\\other.txt', b'a folder without a name')
    g.kernel.file('\\??\\U:\\FFFFFFFFFFFF\\SaveMeta.xbx', 'Title=no name\r\n'.encode('utf-16'))
    g.kernel.file('\\??\\U:\\not a folder', b'')
    g.expect('one is found', saved_games(g) == {'First': first})
    g.kernel.file('\\??\\' + first + 'SaveMeta.xbx', 'NoCopy=1\r\nName=Second\r\n'.encode('utf-16'))
    g.expect('it has the old name', list(saved_games(g)) == ['Second'])
    # the library reads 140 characters at once, and skips a line that does not end in them: so the name is missing when it is cut there
    for more in range(0, 140, 5):
        g.kernel.file('\\??\\' + first + 'SaveMeta.xbx', f'Remark={"x" * more}\r\nNoCopy=1\r\nName=Second\r\nMore=nothing\r\n'.encode('utf-16'))
        g.expect('it has another name', list(saved_games(g)) in (['Second'], []))
    # and lines of any length, some of which are longer than that
    r = random.Random(3)
    for _ in range(60):
        lines = [r.choice('abc') * r.choice((r.randrange(20), r.randrange(135, 145), r.randrange(300))) for _ in range(r.randrange(1, 6))]
        g.kernel.file('\\??\\' + first + 'SaveMeta.xbx', '\r\n'.join([*lines, 'NoCopy=1', 'Name=Second', 'More=nothing', '']).encode('utf-16'))
        g.expect('it has another name', list(saved_games(g)) in (['Second'], []))
    for how, answer in ((OPEN_ALWAYS, CANNOT_MAKE), (OPEN_EXISTING, NO_MATCH)):
        found = g.call('XCreateSaveGame', 'U:\\', wide('First'), how, 0, folder, 260)
        g.expect(f'the answer is {found}', found == answer)
    g.expect('it can be deleted', g.call('XDeleteSaveGame', 'U:\\', wide('First')) == NO_MATCH)


def signature(g, kind, title, *parts):
    """Has the library sign some pieces of data. Returns the signature."""
    handle = g.call('XCalculateSignatureBeginEx', kind, title) if title else g.call('XCalculateSignatureBegin', kind)
    g.expect('there is no signature', handle != INVALID)
    for part in parts:
        g.expect('a piece does not count', g.call('XCalculateSignatureUpdate', handle, part, len(part)) == 0)
    out = g.place(bytes(20))
    g.expect('it has no end', g.call('XCalculateSignatureEnd', handle, out) == 0)
    return g.memory.read(out, 20)


@run
def signatures(g):
    """The game signs what it has saved, in one piece or in several, for all consoles or for this one."""
    data = bytes(range(256)) * 3
    digest = hmac.new(made_up_key('XboxSignatureKey'), data, hashlib.sha1).digest()
    g.expect('for all consoles', signature(g, ROAMABLE, 0, data) == digest)
    g.expect('in pieces', signature(g, ROAMABLE, TITLE, data[:1], data[1:64], data[64:700], data[700:]) == digest)
    local = hmac.new(made_up_key('XboxHDKey'), digest, hashlib.sha1).digest()
    g.expect('for this console', signature(g, LOCAL, 0, data) == local)
    g.expect('without a key', signature(g, PLAIN, 0, data) == hashlib.sha1(data).digest())
    # one of the other titles that the certificate names
    other = hmac.new(made_up_key('XboxAlternateSignatureKeys', 32)[16:], b'shared', hashlib.sha1).digest()
    g.expect('for another title', signature(g, ROAMABLE, OTHER_TITLES[1], b'shared') == other)
    g.expect('for a title that has nothing to do with it',
             g.call('XCalculateSignatureBeginEx', ROAMABLE, 0x12345678) == INVALID and last_error(g) == ACCESS_DENIED)
    g.expect('of no kind', g.call('XCalculateSignatureBegin', 3) == INVALID and last_error(g) == NOT_SUPPORTED)
    sizes = [g.call('XCalculateSignatureGetSize', kind) for kind in (0, 1, 2, 4, 8, 3)]
    g.expect(f'the sizes {sizes}', sizes == [20, 20, 20, 20, 100, 0])


@run
def signatures_at_once(g):
    """Two saved games are signed at the same time, each with its head first and then the rest in large pieces, as the game reads them. A third one is given up
    in the middle, because its file cannot be read to the end."""
    heads, rests = (b'first' * 60, b'second' * 11), (bytes(range(1, 252)) * 300, bytes(range(7, 251)) * 500)
    kinds, piece = (ROAMABLE, LOCAL), 0x8000
    handles = [g.call('XCalculateSignatureBegin', kind) for kind in (*kinds, ROAMABLE)]
    g.expect('there is no signature', INVALID not in handles and len(set(handles)) == 3)
    *games, given_up = handles
    for handle, head in zip((*games, given_up), (*heads, heads[0])):
        g.expect('a head does not count', g.call('XCalculateSignatureUpdate', handle, head, len(head)) == 0)
    for start in range(0, max(map(len, rests)), piece):
        for handle, rest in zip(games, rests):
            part = rest[start:start + piece]
            if part:
                g.expect('a piece does not count', g.call('XCalculateSignatureUpdate', handle, part, len(part)) == 0)
        if start == piece:
            g.expect('it cannot be given up', g.call('XCalculateSignatureEnd', given_up, 0) == 0)
    for handle, kind, head, rest in zip(games, kinds, heads, rests):
        digest = hmac.new(made_up_key('XboxSignatureKey'), head + rest, hashlib.sha1).digest()
        if kind == LOCAL:
            digest = hmac.new(made_up_key('XboxHDKey'), digest, hashlib.sha1).digest()
        out = g.place(bytes(20))
        g.expect('it has no end', g.call('XCalculateSignatureEnd', handle, out) == 0)
        g.expect('it is another signature', g.memory.read(out, 20) == digest)


OFFER = 0x1234006400000001                             # the number of an offer: that of the title and one more
NAMES = ('[Default]\r\nName=Two maps\r\n[DE]\r\nName=Zwei Karten\r\n[FR]\r\nName=Deux cartes\r\n').encode('utf-16')


def signed(content, title):
    """Puts the signature in front of such a file: of its head, with a key that this console makes for the title."""
    key_of_title = hmac.new(made_up_key('XboxHDKey'), struct.pack('<I', title), hashlib.sha1).digest()
    return hmac.new(key_of_title, content[:0x88 - 20], hashlib.sha1).digest() + content


def content_file(offer=OFFER, kinds=1, names=NAMES, files=b'', title=TITLE, flags=1, options=b''):
    """The signed file of a piece of content, as the library itself makes it for this console: a head with a signature, the names, the digests of the files,
    and what the online library puts at the end."""
    def section(place, data):
        return struct.pack('<II', place, len(data)) + hashlib.sha1(data).digest()
    head = (struct.pack('<4sIIIIQI', b'XCSF', 0x88, 1, flags | (0x80000000 if options else 0), title, offer, kinds) + section(0x88, names)
            + section(0x88 + len(names), files) + (section(0x88 + len(names + files), options) if options else bytes(0x1c)))
    return signed(head + names + files + options, title)


def found_content(g, root='T:\\', kinds=0):
    """Lists the content. Returns name -> number of the offer."""
    record, found = g.place(bytes(0x350)), {}
    handle = g.call('XFindFirstContent', root, kinds, record)
    more = handle != INVALID
    while more:
        found[wide_at(g, record + 0x250, 128)] = struct.unpack('<Q', g.memory.read(record + OFFERING, 8))[0]
        more = g.call('XFindNextContent', handle, record)
    if handle != INVALID:
        g.expect('the search does not end', g.call('XFindClose', handle) == 1)
    return found


@run
def content(g):
    """Content that was loaded for the title is put into its folder, listed in the owner's language, loaded and deleted."""
    path, digests = g.place(bytes(260)), struct.pack('<III', 1, 0, 32) + bytes(range(60))
    g.expect('there is content', found_content(g) == {})
    for which, kinds in ((1, 1), (2, 6)):
        offer = OFFER + which
        g.expect('it has no place', g.call('XGetContentInstallLocationFromIDs', 0, offer & 0xffffffff, offer >> 32, path) == 1)
        folder = text_at(g, path)
        g.expect(f'its place is {folder}', folder == f'T:\\$C\\{offer:016X}')
        g.kernel.file(f'\\??\\T:\\new{which}.xbx', content_file(offer, kinds, files=digests, flags=0))
        g.kernel.file(f'\\??\\{folder}\\maps.dat', b'the content itself')
        g.expect('it is ready before the end', len(found_content(g)) == which - 1)
        g.expect('it cannot be signed', g.call('XInstallContentSignaturesEx', 0, f'T:\\new{which}.xbx', folder, 2) == 1)
    for language, name in ((1, 'Two maps'), (3, 'Zwei Karten'), (4, 'Deux cartes'), (2, 'Two maps')):
        g.kernel.settings[LANGUAGE] = number(language)
        found = found_content(g)
        g.expect(f'in the language {language} there is {found}', set(found) == {name})
    g.expect('of one kind', list(found_content(g, kinds=4).values()) == [OFFER + 2])
    loaded = g.call('XLoadContentSignaturesEx', 0, folder)
    g.expect('it is not good', loaded != 0 and g.memory.read(g.memory.read32(loaded + 0xc), len(digests)) == digests)
    g.call('XCloseContentSignatures', loaded)
    g.expect('it stays', g.call('XRemoveContent', folder) == 1 and list(found_content(g).values()) == [OFFER + 1])
    # with what the online library puts at the end: the title gets a digest of that and of the head
    options = struct.pack('<HHII', 0x70, 1, 0, 0) + b'\x11' * 100
    file = content_file(OFFER + 2, files=digests, options=options)
    g.kernel.file(f'\\??\\{folder}\\ContentMeta.xbx', file)
    loaded = g.call('XLoadContentSignaturesEx', TITLE, folder)
    g.expect('another digest', loaded != 0 and g.memory.read(loaded + 0x14, 20) == hashlib.sha1(file[0x24:0x88] + options[:12]).digest())
    g.expect('other options', g.memory.read(g.memory.read32(loaded + 0x10), 0x70) == options)
    # drive W: shows the data of another title, if the game has connected it
    g.kernel.links['\\??\\w:'] = '\\Device\\Harddisk0\\partition1\\TDATA\\12340077'
    g.expect('that is on T:', g.call('XGetContentInstallLocationFromIDs', 0x12340077, 1, 0, path) == 1 and text_at(g, path) == 'W:\\$C\\0000000000000001')
    del g.kernel.links['\\??\\w:']
    g.expect('another title has a place here', g.call('XGetContentInstallLocationFromIDs', 0x12340077, 1, 0, path) == 0 and last_error(g) == ACCESS_DENIED)


@run
def content_in_many_languages(g):
    """The list of names is longer than what the library reads at once, 140 characters, and is cut there at another place each time. A piece of content that is
    not ready yet is not listed."""
    g.kernel.settings[LANGUAGE] = number(3)
    for more in range(0, 140, 5):
        names = '[Default]\r\nName=Maps\r\n[FR]\r\nName=' + 'x' * more + '\r\n[IT]\r\nName=Mappe\r\n[DE]\r\nName=Karten\r\n[ES]\r\nName=Mapas\r\n'
        for offer, flags in ((OFFER - 2, 0), (OFFER - 1, 0), (OFFER, 1), (OFFER + 1, 0)):
            data = content_file(offer, names=names.encode('utf-16'), files=b'digests of the files', flags=flags)
            g.kernel.file(f'\\??\\T:\\$C\\{offer:016X}\\ContentMeta.xbx', data)
        found = found_content(g)
        g.expect(f'with {more} letters more there is {found}', found == {'Karten': OFFER})
    for length in range(125, 131):                         # there is room for 127 characters: the rest of a longer name is left out
        name = ''.join(chr(ord('a') + i % 26) for i in range(length))
        g.kernel.file(f'\\??\\T:\\$C\\{OFFER:016X}\\ContentMeta.xbx', content_file(names=f'[Default]\r\nName={name}\r\n'.encode('utf-16')))
        found = found_content(g)
        g.expect(f'a name of {length} characters is {found}', found == {name[:127]: OFFER})


@run
def content_in_long_paths(g):
    """The folder of a piece of content in ever longer ones, up to the path that is too long for the signed file in it."""
    name = f'{OFFER:016X}'
    for length in (10, 100, 200, 225, 226, 227, 228, 229, 230, 240):
        record, directory = bytearray(0x350), ('T:' + ('\\' + 'folder' * 5) * 9)[:length - 1] + '\\'
        struct.pack_into('<I', record, 0, FOLDER)
        record[FILE_NAME:FILE_NAME + 16] = name.encode()
        g.kernel.file(f'\\??\\{directory}{name}\\ContentMeta.xbx', content_file())
        g.expect(f'with {length} characters', bool(g.call('XapiFillInContentData', g.place(bytes(record)), 0, directory, length)) == (length < 228))


@run
def searches_that_nothing_begins(g):
    """The record of a search begins with a mark, and XFindClose knows two marks more than this library sets. A record with the first has only itself to give
    back; one with the second has a handle, which is closed. A record with any other mark is left alone."""
    for mark, closes in (b'KCIN', False), (struct.pack('<I', 0xbe4bea00), True), (b'none', False):
        search = g.call('LocalAlloc', 0, 0x114)
        handle = g.call('CreateEventA', 0, 1, 0, 0)
        g.memory.write(search, mark + number(0) * 2 + number(handle))
        g.expect('it is the other way with the mark', g.call('XFindClose', search) == (mark != b'none'))
        g.expect('it is the other way with the handle', g.call('CloseHandle', handle) == (not closes))


@run
def content_that_was_changed(g):
    """The library refuses content that was changed after it was signed, or signed for another title."""
    folder = f'T:\\$C\\{OFFER:016X}'
    good = content_file(files=b'digests of the files')
    for what, data in (('changed digests', good[:-1] + b'S'),
                       ('another number', good[:0x28] + b'\x07' + good[0x29:]),
                       ('another title', content_file(title=0x12340077, files=b'digests of the files')), ('no digests', content_file()),
                       ('not complete', content_file(files=b'digests of the files', flags=0))):
        g.kernel.file(f'\\??\\{folder}\\ContentMeta.xbx', data)
        g.expect(f'{what}: it is taken', g.call('XLoadContentSignaturesEx', 0, folder) == 0)
        last_error(g)
    g.kernel.file('\\??\\T:\\new.xbx', b'something else' * 20)
    g.expect('no such file is signed', g.call('XInstallContentSignaturesEx', 0, 'T:\\new.xbx', folder, 2) == 0)
    g.expect('it was not deleted', g.kernel.file(f'\\??\\{folder}') == [])

