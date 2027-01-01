"""The world around the consoles: a clock and a cable. Everything happens in the order of its time, and each run is the same every time.

All machines with the same number of a cable are one local network. A packet arrives at all others there a short time after it was sent, unless the
row of its sender says something else about it: such a row is a text like '..L...D.' with a letter for each packet, from its start again at its end:

    .   it arrives
    L   it is lost
    D   it arrives twice, the second time 3 ms later
    S   it is slow: it arrives 40 ms later than usual, so that others overtake it

A machine is a console, or a server of machines.py. World.log has what has happened, in words that never change: tests compare it."""
import heapq

from native_console import MILLISECOND, NEVER

SHORTEST = 60                               # bytes: whoever sends a shorter packet fills it up with zeros, as network chips do
DELAY = MILLISECOND // 5                    # from the start of a packet's arrival to its end, somewhere else on the cable
SECOND = 1000 * MILLISECOND


class Machine:
    """What World needs of a machine that is no console: receive() gets a packet and returns those that it answers, each as (machine that sends it,
    packet). wake() does the same without a packet, at the time that is in `due`."""
    name, cable, due = 'machine', 0, NEVER

    def receive(self, frame, time):
        return []

    def wake(self, time):
        return []


class World:
    def __init__(self):
        self.time = 0
        self.consoles = []                  # [name, console, when it wants to go on, number of its cable]
        self.machines = []
        self.on_the_way = []                # packets: (time of arrival, number, name of the sender, number of the cable, bytes)
        self.number = 0
        self.fates = {}                     # name of a sender -> its row
        self.sent = {}                      # how many packets it has sent
        self.log = []                       # (time, name, what, bytes or text): what is F, a packet, with its fate; N, a note; C, the cable; and for a
                                            # title G and S, what its graphics chip and its sound chip were told; M, see kept_memory.py
        self.stopped = None

    # ---- what a test sets up

    def add_console(self, name, console, record, cable=0):
        entry = [name, console, 0, cable]
        self.consoles.append(entry)
        self.take(entry, console.start(record))

    def add_machine(self, machine):
        self.machines.append(machine)

    def fate(self, name, row):
        """Sets the row of a sender, which begins with its next packet."""
        self.fates[name], self.sent[name] = row, 0

    def cable(self, name, connected):
        """Pulls the cable of a console out, or puts it in again."""
        for entry in self.consoles:
            if entry[0] == name:
                self.log.append((self.time, name, 'C', 'in' if connected else 'out'))
                self.take(entry, entry[1].cable(connected))

    def switch_off(self, name):
        """The power of a console goes: it says nothing anymore, not even that it leaves."""
        for entry in [entry for entry in self.consoles if entry[0] == name]:
            self.log.append((self.time, name, 'N', 'the power is off'))
            entry[1].close()
            self.consoles.remove(entry)

    def give(self, name, piece):
        """Gives the program of a console a piece of data, see take_from_test in native/xnet/console/console.h."""
        for entry in self.consoles:
            if entry[0] == name:
                self.take(entry, entry[1].data(piece))

    # ---- the clock

    def run(self, seconds=None, until=None):
        """Moves the clock on: by a number of seconds, or until the test says that it has seen enough (`until` gets this object)."""
        end = self.time + int(seconds * SECOND) if seconds is not None else NEVER
        while not (until and until(self)):
            arrival = self.on_the_way[0][0] if self.on_the_way else NEVER
            awake = min((machine.due for machine in self.machines), default=NEVER)
            due = min([arrival, awake, *(entry[2] for entry in self.consoles)])
            if due > end or self.stopped or due == NEVER:
                break
            self.time = max(self.time, due)
            if due == arrival:
                _, _, sender, cable, frame = heapq.heappop(self.on_the_way)
                self.arrive(sender, cable, frame)
            elif due == awake:
                for machine in self.machines:
                    if machine.due <= self.time:
                        for who, answer in machine.wake(self.time):
                            self.send(who.name, who.cable, answer, self.time)
            else:
                entry = min(self.consoles, key=lambda e: e[2])
                self.take(entry, entry[1].run(self.time))
        if end != NEVER and not self.stopped:
            self.time = max(self.time, end)
        return self

    def arrive(self, sender, cable, frame):
        """Gives a packet to all machines at the cable but the one that has sent it."""
        for entry in self.consoles:
            if entry[0] != sender and entry[3] == cable:
                self.take(entry, entry[1].run(self.time))     # its clock has to show this moment
                self.take(entry, entry[1].receive(frame))
        for machine in self.machines:
            if machine.name != sender and machine.cable == cable:
                for who, answer in machine.receive(frame, self.time):
                    self.send(who.name, who.cable, answer, self.time)

    def take(self, entry, answer):
        """Notes what a console has told, and sends its packets on their way."""
        entry[2], told = answer
        for kind, time, data in told:
            if kind == 'F':
                self.send(entry[0], entry[3], data, time)
            else:
                self.log.append((time, entry[0], kind, data if kind in 'GSM' else data.decode()))
                if kind == 'X':
                    self.stopped = f'{entry[0]}: {data.decode()}'

    def send(self, name, cable, frame, time):
        frame = frame.ljust(SHORTEST, b'\0')
        row, count = self.fates.get(name, '.'), self.sent.get(name, 0)
        fate = row[count % len(row)]
        self.sent[name] = count + 1
        self.log.append((time, name, 'F' + fate, frame))
        for late in {'.': [0], 'L': [], 'D': [0, 3 * MILLISECOND], 'S': [40 * MILLISECOND]}[fate]:
            self.number += 1
            heapq.heappush(self.on_the_way, (time + DELAY + late, self.number, name, cable, frame))

    def notes(self, name=None):
        return [text for _, who, kind, text in self.log if kind == 'N' and name in (None, who)]

    def close(self):
        for entry in self.consoles:
            entry[1].close()
