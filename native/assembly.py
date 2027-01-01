"""Puts C in place of the assembly in a source: native/build.py does so in its copies of src/. Begin with `replaced`. The C comes from
files in the folders `instead`, which `pieces` reads."""
import os
import re
import sys


def pieces(path):
    """The C that stands for assembly in one source: (function or macro, number of the piece) -> its lines. Number 0 stands for the whole body of a
    function, for a macro, and for one line of the source. The form of these files is explained in native/instead/README.md."""
    found, key = {}, None
    if os.path.exists(path):
        for line in open(path, encoding='utf-8').read().split('\n'):
            head = re.fullmatch(r'//== (?:#define (\w+)|(in front|in struct \w+)|line: (.+)|([\w:]+)(?:, (?:piece (\d+)|(all of it)))?)', line)
            if head:
                whole = head[1] or head[2] or head[3]
                key = (whole, 0) if whole else (head[4], 0 if head[6] else int(head[5] or 1))
                if key in found:
                    sys.exit(f'{path}: {line[5:]} stands there twice')
                found[key] = []
            elif line.startswith('//=='):
                sys.exit(f'{path}: a head that build.py does not know: {line}')
            elif key:
                found[key].append(line)
    return {key: '\n'.join(lines).strip('\n').split('\n') for key, lines in found.items()}


def without_comment(line):
    return line.split('//')[0]


def is_assembly(line):
    return re.match(r'\s*__asm\b', without_comment(line))


def end_of_assembly(lines, at):
    """The line behind a piece of assembly that begins at `at`. Only consecutive __asm statements belong to the same piece."""
    while at < len(lines) and is_assembly(lines[at]):
        if re.match(r'\s*__asm\s*(\{.*)?$', without_comment(lines[at]).rstrip()):              # a block in braces
            while '}' not in without_comment(re.sub(r';.*', '', lines[at])):
                at += 1
        at += 1
    return at


def end_of_function(lines, at):
    """The line with the brace that ends the function whose body begins at `at`."""
    while not lines[at].startswith('}'):
        at += 1
    return at


def head_of_function(lines, at):
    """Of the function whose body begins at `at`: the line in which its head begins, and its name, which stands in front of the first parenthesis there.
    The name is None if this is no function."""
    head = at - 1
    while head > 0 and lines[head] and not lines[head].startswith(('//', '}', '#')) and not lines[head - 1].endswith((';', '}')):
        head -= 1
    called = re.search(r'([\w:~]+)\s*\(', re.sub(r'__declspec\([^()]*\)', '', ' '.join(without_comment(line) for line in lines[head:at])))
    return head, called[1] if called else None


def replaced(text, instead, name, elsewhere=()):
    """A source whose assembly is replaced. instead: what pieces() gives for it. For an @asm function supplied by in_c/ or native/, keep only the declaration
    unless instead supplies the whole body. The lines keep their numbers for the messages of the compiler."""
    lines, out, used = text.split('\n'), [], set()
    function, number, at = None, 0, 0
    if ('in front', 0) in instead:
        used.add(('in front', 0))
        out.append(f'#line 1 "in front of {name}"')
        out.extend(instead['in front', 0])
    out.append(f'#line 1 "{name}"')

    def put(key, end):
        """replaces the lines from `at` up to `end`"""
        if key not in instead:
            sys.exit(f'{name}:{at + 1}: there is no C for this assembly ({key[0]}, {"piece " + str(key[1]) if key[1] else "all of it"})')
        used.add(key)
        out.extend([f'#line 1 "instead of the assembly of {key[0]}"', *instead[key], f'#line {end + 1} "{name}"'])
        return end

    while at < len(lines):
        line = lines[at]
        if (line, 0) in instead:
            at = put((line, 0), at + 1)
            continue
        macro = re.match(r'\s*#\s*define\s+(\w+)', line)
        if macro:
            end = at
            while lines[end].endswith('\\'):
                end += 1
            end += 1
            if (macro[1], 0) in instead:
                at = put((macro[1], 0), end)
                continue            # any other macro stays: with assembly in it only a source that uses it is refused, by the compiler
            out.extend(lines[at:end])
            at = end
            continue
        record = f'in {without_comment(line).rstrip()}'
        if (record, 0) in instead:                    # more members in front of the first one
            out.extend([line, '{'])
            at = put((record, 0), at + 2)
            continue
        # a function in one line
        short = re.match(r'([^\s/#].*?\b(\w+)\([^{}]*\)\s*)\{.*\}$', without_comment(line).rstrip())
        if short and (short[2], 0) in instead:
            out.append(short[1] + '{')
            at = put((short[2], 0), at + 1)
            out.insert(-1, '}')
            continue
        if line.startswith('{'):
            (head, function), number = head_of_function(lines, at), 0
            in_c = function in elsewhere or f'crt_{function}' in elsewhere           # those of the C library have this prefix there
            if in_c and (function, 0) not in instead and any(above.startswith(('// @asm', '//@asm')) for above in lines[max(0, head - 3):at]):
                at = end_of_function(lines, at) + 1
                out.extend([';', f'#line {at + 1} "{name}"'])
                function = None
                continue
            if function and (function, 0) in instead:
                out.append('{')
                at = put((function, 0), end_of_function(lines, at))
                continue
        elif line.startswith('}'):
            function = None
        if is_assembly(line):
            number += 1
            at = put((function, number), end_of_assembly(lines, at))
            continue
        if '__asm' in without_comment(line):
            sys.exit(f'{name}:{at + 1}: assembly in a form that build.py does not know: {line.strip()}')
        out.append(line)
        at += 1
    if set(instead) - used:
        sys.exit(f'{name} has no assembly for: ' + ', '.join(f'{f}, {n}' for f, n in sorted(set(instead) - used)))
    return '\n'.join(out)
