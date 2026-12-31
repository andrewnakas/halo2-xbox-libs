"""Runs in which encrypted packages are installed that a list of servers names (native/xonline/programs/listed_packages.cpp)."""
import hashlib

from online_world import TROUBLE, Runs, sound
from package_server import ListedPackages
from plain_web import WebRouter
from runs_storage import BROKEN_OFF, DATA, DONE, TITLE_FILE, note_of, with_storage

NO_PACKAGE, DISK_FULL, NO_CABINET = '80070490', '80070070', '8007000d'
BROKEN = 'the package: 0', 'it ends: ' + BROKEN_OFF
MAPS, CHANGED = '$c\\0000000500000003\\', '$c\\0000000500000004\\'
run = Runs()


def with_packages(t):
    """The online service with the servers for files, and with those for packages."""
    tickets, services, storage = with_storage(t, home_router=WebRouter)
    return tickets, services, storage, ListedPackages(services, storage, TITLE_FILE)


def installed(place, *names):
    files = {'one.map': DATA, 'two.txt': b'a text'}
    return ['the package: 0', 'it ends: ' + DONE, *(line for name in names for line in note_of(place + name, files[name]))]


@run
def listed_packages(t):
    """One package that no server has, one for which the disk has too little room, and one that takes the place of an older version. For that the first two
    servers of the list have nothing. The third one breaks off in the last folder of the package; the next attempt goes on from the beginning of that folder. Then the
    package is there, and a further attempt asks for nothing but the list. The connection for the last package breaks off as well, and when the console asks
    for the rest it gets all of it, as from a server on which the package has changed since: the console gives up what it has, and this attempt ends with an
    error. The one after it installs the package."""
    tickets, services, storage, listed = with_packages(t)
    listed.breaks.update(maps=[2], changed=[2])
    t.run(300)
    sound(tickets, services)
    maps, changed = (listed.packages[name].starts[2] for name in ('maps', 'changed'))
    listed.expect(('list', 'maps'), ('list', 'maps'), ('package', 'maps', 0), ('list', 'maps'), ('package', 'maps', maps), ('list', 'maps'),
                  ('list', 'changed'), ('package', 'changed', 0), ('list', 'changed'), ('package', 'changed', changed),
                  ('list', 'changed'), ('package', 'changed', 0))
    t.expect('a', 'the package: 0', 'it ends: ' + NO_PACKAGE, 'it ends: ' + DISK_FULL, 'room for 100000 clusters is needed', 'of them are missing',
             *BROKEN, *installed(MAPS, 'one.map', 'two.txt'), 'the package: 0', 'it ends: ' + DONE,
             *BROKEN, 'the package: 0', 'it ends: ' + NO_CABINET, *installed(CHANGED, 'two.txt', 'one.map'))


# as in test_xonline.py
FAULTS = [
    ('package.cpp', 'range_start = package->folders[package->folder].offset;', 'range_start = 0;', 'the rest of a package is asked for from its beginning'),
    ('package.cpp', 'package->next_mirror = i + 1;', 'package->next_mirror = i + 2;', 'a server of the list is left out'),
    ('folder_tasks.cpp', 'if (task->length + 1 == task->size)', 'if (task->length == task->size)', 'an older version is taken away with the folder around it'),
]
