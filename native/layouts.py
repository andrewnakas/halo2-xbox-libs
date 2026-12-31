"""How the records of a library lie in memory in a build with addresses of 64 bits, beside the same records with 32: there every address in a record is
longer, and what stands behind it comes later. Nobody writes these places down by hand. Both are asked of the compiler, which leaves a description of all
types, variables and functions in a program (the option -g, read with objdump, which knows programs for Linux and for Windows).

build.py calls write() for a library that runs on native/system. The test reads the file with read(), see native/system/tests/whole_addresses.py:

    types       a list; each is (name, size on the console, size here, fields). A field is (place on the console, place here, size on the console, target).
                target: None for plain bytes; for an address the number of the type that it leads to, or NOTHING, or ADDRESS_OR_NUMBER
    variables   name -> number of its type
    functions   name -> (number of the type of its result or None, [number of the type of each parameter])"""
import marshal
import re
import subprocess

NOTHING = -1                                           # an address leads to something of which nothing has to be known: bytes, a text, a function
ADDRESS_OR_NUMBER = -2                                 # an address in one form of a union, and a number in another
THROUGH = {'typedef', 'const_type', 'volatile_type', 'restrict_type', 'atomic_type'}       # say nothing about the place in memory
RECORDS = {'structure_type', 'class_type', 'union_type'}
HEAD = re.compile(r' <(\d+)><(\w+)>: Abbrev Number: \d+(?: \(DW_TAG_(\w+)\))?')
DETAIL = re.compile(r'\s+<\w+>\s+DW_AT_(\w+)\s*: ?(.*)')
SAID = re.compile(r'(?:\([^()]*(?:\([^()]*\))?[^()]*\):? )?<?([^\t>]*)')           # without the form in which it is written, and the brackets of a place
WANTED = {'name', 'type', 'byte_size', 'data_member_location', 'data_bit_offset', 'count', 'upper_bound', 'declaration', 'specification', 'artificial'}


class Entry:
    """One entry of the compiler's description: its kind, what it says, and the entries that belong to it."""

    def __init__(self, tag):
        self.tag, self.says, self.parts = tag, {}, []

    def number(self, name, usual=0):
        return int(self.says.get(name, usual), 0) if isinstance(self.says.get(name, usual), str) else usual


class Description:
    """What the compiler says about one program."""

    def __init__(self, program):
        self.entries, open_ones, entry = {}, {}, None
        self.variables, self.functions, self.records = {}, {}, {}
        said = subprocess.Popen(['objdump', '--dwarf=info', program], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
        for line in said.stdout:
            head = HEAD.match(line)
            if head:
                depth, entry = int(head[1]), Entry(head[3]) if head[3] else None
                if entry:
                    self.entries[int(head[2], 16)] = open_ones[depth] = entry
                    if depth:
                        open_ones[depth - 1].parts.append(entry)
                continue
            detail = DETAIL.match(line) if entry else None
            if detail and detail[1] in WANTED:
                entry.says[detail[1]] = SAID.match(detail[2])[1].strip()
        if said.wait():
            raise RuntimeError(f'objdump cannot read {program}')
        for entry in self.entries.values():
            whole = self.entries.get(entry.number('specification'), entry)
            name = whole.says.get('name')
            if entry.tag == 'variable' and name and 'type' in whole.says:
                # its definition counts more than a declaration in a header, which does not say how long an array is
                if name not in self.variables or 'declaration' in self.variables[name].says and 'declaration' not in whole.says:
                    self.variables[name] = whole
            elif entry.tag == 'subprogram' and name and not any(part.says.get('artificial') for part in entry.parts if part.tag == 'formal_parameter'):
                # a function, and no method. How the library declares one counts more than how the console around it defines it: that one takes any value
                if name not in self.functions or 'declaration' in whole.says:
                    self.functions[name] = whole
            elif entry.tag in RECORDS and name and 'declaration' not in entry.says:
                self.records.setdefault(name, entry)

    def type_of(self, entry):
        """The type of a variable, a member, a parameter, or of what an address leads to; None for `void`."""
        while 'type' in entry.says:
            entry = self.entries[entry.number('type')]
            if entry.tag not in THROUGH:
                return self.records.get(entry.says.get('name'), entry) if 'declaration' in entry.says else entry
        return None


class Different(Exception):
    """A record has other members in each of the two: one of the system, with which no library has to do."""


class Pairs:
    """Goes through the descriptions of two programs that were made of the same sources, and puts the types side by side."""

    def __init__(self, console, here):
        self.console, self.here, self.types, self.known = console, here, [], {}

    def number_of(self, one, other):
        """The number of a type, given as the entry of it in each of the two. Makes it if it is new."""
        if one is None or other is None:
            return None
        key = id(one)
        if key not in self.known:
            self.known[key] = len(self.types)
            self.types.append(None)                    # a record can have the address of one of its own kind
            try:
                size, longer, fields = self.look(one, other)
            except Different:
                size, longer = one.number('byte_size'), other.number('byte_size')
                fields = [(0, 0, size, None)]
            self.types[self.known[key]] = one.says.get('name', ''), size, longer, self.joined(fields)
        return self.known[key]

    def look(self, one, other):
        """The two sizes of a type, and its fields."""
        if one is None or other is None or one.tag != other.tag:
            raise Different
        if one.tag in ('pointer_type', 'reference_type', 'rvalue_reference_type'):
            below, there = self.console.type_of(one), self.here.type_of(other)
            size, longer = one.number('byte_size', 4), other.number('byte_size', 8)
            is_record = below is not None and there is not None and (below.tag == 'pointer_type' or below.tag in RECORDS and below.parts)
            return size, longer, [(0, 0, size, target if is_record and (target := self.number_of(below, there)) is not None else NOTHING)]
        if one.tag == 'array_type':
            size, longer, fields = self.look(self.console.type_of(one), self.here.type_of(other))
            count, own = 1, 1
            for a, b in zip((p for p in one.parts if p.tag == 'subrange_type'), (p for p in other.parts if p.tag == 'subrange_type')):
                count *= a.number('count', a.number('upper_bound', -1) + 1)
                own *= b.number('count', b.number('upper_bound', -1) + 1)
            if self.joined(fields) == [(0, 0, size, None)] and size == longer:         # plain bytes: one field, however many there are
                return size * count, longer * own, [(0, 0, size * min(count, own), None)]
            return size * count, longer * own, [(i * size + at, i * longer + there, length, target)
                                                for i in range(min(count, own)) for at, there, length, target in fields]
        if one.tag in RECORDS:
            fields, forms = [], []
            members = [[part for part in entry.parts if part.tag in ('member', 'inheritance') and 'type' in part.says and 'declaration' not in part.says]
                       for entry in (one, other)]
            if [part.says.get('name') for part in members[0]] != [part.says.get('name') for part in members[1]]:
                raise Different
            for a, b in zip(*members):
                places = [part.number('data_member_location', part.number('data_bit_offset') // 8) for part in (a, b)]
                size, _, inside = self.look(self.console.type_of(a), self.here.type_of(b))
                forms.append((size, [(places[0] + at, places[1] + there, length, target) for at, there, length, target in inside]))
            if one.tag == 'union_type':                # the longest form counts, and of two that are as long the one with more addresses
                size, counts = max(forms, key=lambda form: (form[0], sum(target is not None for _, _, _, target in form[1])))
                plain = [(there, there + length) for _, form in forms for _, there, length, target in form if target is None]
                forms = [(size, [(at, there, length, ADDRESS_OR_NUMBER if target is not None and any(first <= there < end for first, end in plain) else target)
                                 for at, there, length, target in counts])]
            for _, form in forms:
                fields += form
            return one.number('byte_size'), other.number('byte_size'), fields
        size = one.number('byte_size', 4)
        return size, other.number('byte_size', size), [(0, 0, size, None)]

    @staticmethod
    def joined(fields):
        """Fields of plain bytes in one: those that follow each other in the same way in both."""
        found = []
        for at, there, size, target in sorted(fields, key=lambda field: field[:3]):
            if found and target is None and found[-1][3] is None and at - found[-1][0] == there - found[-1][1]:
                before = found.pop()
                at, there, size = before[0], before[1], max(before[2], at + size - before[0])
            found.append((at, there, size, target))
        return found


def write(program, console_program, path, wanted):
    """Writes the file for a program with 64 bits. console_program: the same library with 32 bits, where the records are those of the console. wanted: the names
    of the variables that the original has, too."""
    console, here = Description(console_program), Description(program)
    pairs, variables, functions = Pairs(console, here), {}, {}
    for name, entry in here.variables.items():
        if name in console.variables and name in wanted:
            variables[name] = pairs.number_of(console.type_of(console.variables[name]), here.type_of(entry))
    for name, entry in here.functions.items():
        if name in console.functions:
            parameters = [[part for part in one.parts if part.tag == 'formal_parameter'] for one in (console.functions[name], entry)]
            functions[name] = (pairs.number_of(console.type_of(console.functions[name]), here.type_of(entry)),
                               [pairs.number_of(console.type_of(a), here.type_of(b)) for a, b in zip(*parameters)])
    with open(path, 'wb') as f:
        marshal.dump((pairs.types, variables, functions), f)


def read(path):
    """What write() has written: the types, the variables and the functions."""
    with open(path, 'rb') as f:
        return marshal.load(f)
