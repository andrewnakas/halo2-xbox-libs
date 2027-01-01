"""Finds the places in a source where native/random_faults.py can put a fault, and the text that stands there with it. Begin with faults_in.

clang reads the source and tells its syntax tree: each expression and statement, with the bytes that it takes in the file. So a fault never gets into a comment,
a declaration or a text, and it is known of which type two arguments are. What a macro stands for has two places: that of its name, where all of it can
be changed, and that in its definition, where a change holds for all who use it. KINDS says which faults there are."""
import collections
import dataclasses
import json
import re
import subprocess

# the kinds of faults, and what each does
KINDS = {
    'comparison': 'a comparison is turned round, or holds for one value more or less',
    'sum': 'something is subtracted and not added, or the other way round',
    'constant': 'a constant is one more or one less',
    'condition': 'a condition is always true, or never',
    'left out': 'a statement is left out',
    'arguments': 'a call has two of its arguments exchanged',
    'shift': 'a shift goes one bit further',
    'sign': 'a number loses its sign',
    'early return': 'a function returns in front of one of its statements',
}
OTHER_COMPARISON = {'<': ('<=', '>='), '<=': ('<', '>'), '>': ('>=', '<='), '>=': ('>', '<'), '==': ('!=',), '!=': ('==',)}
OTHER_SUM = {'+': '-', '-': '+', '+=': '-=', '-=': '+=', '++': '--', '--': '++'}
# the types of numbers with a sign, as clang calls them, their bytes, and the same without a sign
SIGNED = {'char': (1, 'unsigned char'), 'signed char': (1, 'unsigned char'), 'short': (2, 'unsigned short'), 'int': (4, 'unsigned int'),
          'long': (4, 'unsigned long'), 'long long': (8, 'unsigned long long'), '__int64': (8, 'unsigned long long')}
SIZES = {**{name: size for name, (size, _) in SIGNED.items()}, 'wchar_t': 2, 'float': 4, 'double': 8, 'bool': 1, '_Bool': 1, 'unsigned __int64': 8,
         **{other: size for size, other in SIGNED.values()}}
FUNCTIONS = 'FunctionDecl', 'CXXMethodDecl', 'CXXConstructorDecl', 'CXXDestructorDecl', 'CXXConversionDecl'
CALLS = 'CallExpr', 'CXXMemberCallExpr'
# statements that can be left out; a `return` stays, because without one a function has no result
CAN_GO = *CALLS, 'CompoundAssignOperator', 'CXXOperatorCallExpr', 'ExprWithCleanups', 'BreakStmt', 'ContinueStmt', 'GotoStmt', 'CXXDeleteExpr'
# what is not looked into: the size of something is asked without calculating it, and the others hold no code of the function
CLOSED = 'UnaryExprOrTypeTraitExpr', 'OffsetOfExpr', 'ParmVarDecl', 'TypedefDecl', 'CXXRecordDecl', 'RecordDecl', 'EnumDecl', 'StaticAssertDecl', 'GCCAsmStmt'
# in the copies of native/build.py the lines behind such a one are C that stands for assembly, or for a line that a compiler of today must not see
INSTEAD = re.compile(r'^#line \d+ "(?:instead of the assembly of|in front of) ')
NUMBERED = re.compile(r'^#line (\d+) "')


@dataclasses.dataclass(frozen=True)
class Fault:
    """One fault: these bytes of a file get another text."""
    file: str                                          # the path of the file as clang knows it
    start: int
    end: int
    text: str                                          # what stands there instead
    kind: str
    function: str                                      # the function that it is in, or `#define` and the name of the macro
    line: int                                          # in the source; see Source.line_of
    column: int                                        # from 1 on, in the copy
    line_there: int                                    # in the copy


class Source:
    """The text of a file, whose bytes are counted as clang counts them."""

    def __init__(self, path):
        self.path = path
        with open(path, 'rb') as file:
            self.data = file.read()
        self.starts, at = [0], self.data.find(b'\n')
        while at >= 0:
            self.starts.append(at + 1)
            at = self.data.find(b'\n', at + 1)
        self.numbers = []                              # for each line of the copy its number in the source, or 0 where C stands for something else
        number, is_instead = 0, False
        for line in self.data.decode('utf-8', 'replace').split('\n'):
            head = NUMBERED.match(line)
            if head:
                number, is_instead = int(head[1]) - 1, bool(INSTEAD.match(line))
                self.numbers.append(0)
                continue
            number += 1
            self.numbers.append(0 if is_instead else number)

    def text(self, start, end):
        return self.data[start:end].decode('utf-8', 'replace')

    def line_there(self, at):
        """The line of the copy, from 1 on, in which a byte stands."""
        low, high = 0, len(self.starts)
        while high - low > 1:
            middle = (low + high) // 2
            low, high = (middle, high) if self.starts[middle] <= at else (low, middle)
        return low + 1

    def line_of(self, at):
        """The line of the source in which a byte stands, or 0 if the build has put something else there."""
        return self.numbers[self.line_there(at) - 1]

    def macro_at(self, at):
        """The name of the macro in whose definition a byte stands, or an empty string."""
        line = self.line_there(at) - 1
        while line > 0 and self.data[:self.starts[line]].endswith((b'\\\n', b'\\\r\n')):          # the line before goes on in this one
            line -= 1
        found = re.compile(rb'[ \t]*#[ \t]*define[ \t]+(\w+)').match(self.data, self.starts[line])
        return found[1].decode() if found else ''

    def end_of_call(self, at):
        """Behind a name that ends at `at`: the end of the arguments in parentheses, if some follow."""
        found = re.compile(rb'\s*\(').match(self.data, at)
        if not found:
            return at
        depth, place = 0, found.end() - 1
        while place < len(self.data):
            depth += {40: 1, 41: -1}.get(self.data[place], 0)
            place += 1
            if depth == 0:
                return place
        return at


def without_comments(text):
    """The same text with spaces in place of comments."""
    return re.sub(r'/\*.*?\*/|//[^\n]*', lambda found: ' ' * len(found[0]), text, flags=re.S)


def is_whole(text):
    """Whether a piece of a source can be one expression or statement: its parentheses are closed, and no comma stands outside of them."""
    depth = 0
    for letter in without_comments(re.sub(r"'(?:\\.|[^'\\])*'|\"(?:\\.|[^\"\\])*\"", '0', text)):
        depth += (letter in '([{') - (letter in ')]}')
        if depth < 0 or letter == ',' and depth == 0:
            return False
    return depth == 0


def type_of(node):
    """The type of an expression without the names that the sources have for it."""
    kind = node.get('type', {})
    return re.sub(r'\b(const|volatile)\b ?', '', kind.get('desugaredQualType') or kind.get('qualType', '')).strip()


def is_number(node):
    kind = type_of(node)
    return kind in SIZES or bool(node.get('type', {}).get('qualType', '').startswith('e_')) or kind.startswith('enum ')


class Finder:
    """Goes through the syntax tree of one source."""

    def __init__(self, wanted):
        self.wanted, self.sources, self.found = wanted, {}, {}
        self.file = None                               # clang only names a file if it is another one than at the location before
        self.function = self.result = ''

    def source(self, path):
        if path not in self.sources:
            self.sources[path] = Source(path)
        return self.sources[path]

    # ---- locations

    def read_location(self, location):
        """Turns a location into (file, first byte, its length, the place of the name if it comes from a macro, whether it is an argument there). They have
        to be read in the order in which clang has written them."""
        def bare(one):
            self.file = one.get('file', self.file)
            return self.file, one.get('offset'), one.get('tokLen', 0)
        if 'spellingLoc' in location:
            spelled, name = bare(location['spellingLoc']), bare(location['expansionLoc'])
            return *spelled, name, bool(location['expansionLoc'].get('isMacroArgExpansion'))
        return *bare(location), None, False

    def read_locations(self, node):
        """Puts what read_location says into each node, in one walk in the order of the tree."""
        waiting = [node]
        while waiting:
            node = waiting.pop()
            if isinstance(node, list):
                waiting.extend(reversed(node))
                continue
            for key, value in list(node.items()):
                if key == 'loc' and value:
                    self.read_location(value)
                elif key == 'range' and value.get('begin'):
                    node['ends'] = self.read_location(value['begin']), self.read_location(value['end'])
                elif key == 'inner':
                    waiting.append(value)

    def span(self, node, is_outermost=True):
        """The bytes of a node, as (file, start, end), or None if they are no single piece of a file. is_outermost: of what a macro stands for the node is the
        whole, so that its name is meant, and not a part of its definition."""
        if 'ends' not in node:
            return None
        (file, start, _, name, is_argument), (end_file, end, length, end_name, is_end_argument) = node['ends']
        if start is None or end is None:
            return None
        if name and name == end_name and not (is_outermost and not (is_argument and is_end_argument)):
            if file != end_file or is_argument != is_end_argument or end < start or not file.startswith(self.wanted):
                return None
            text = self.source(file).text(start, end + length)
            return (file, start, end + length) if is_whole(text) and not re.search(r'[^\\]\n', text) else None
        if name:
            file, start, _ = name
        if end_name:
            end_file, end, length = end_name
        if file != end_file or end < start or not file or not file.startswith(self.wanted):
            return None
        return file, start, self.source(file).end_of_call(end + length) if end_name else end + length

    # ---- faults

    def put(self, kind, place, text):
        """Notes a fault, unless the text is the same or the build has put something else there."""
        if not place:
            return
        file, start, end = place
        source = self.source(file)
        line = source.line_of(start)
        if line and source.text(start, end) != text:
            there, macro = source.line_there(start), source.macro_at(start)
            fault = Fault(file, start, end, text, kind, f'#define {macro}' if macro else self.function, line, start - source.starts[there - 1] + 1, there)
            self.found.setdefault((file, start, end, text), fault)

    def operator(self, node, words, spans):
        """The place of the operator of an expression with two operands, whose places are `spans`."""
        left, right = spans
        if not left or not right or left[0] != right[0] or left[2] > right[1]:
            return None
        between = without_comments(self.source(left[0]).text(left[2], right[1]))
        if between.count(words) != 1 or between.strip() != words:
            return None
        at = left[2] + len(between[:between.index(words)].encode())
        return left[0], at, at + len(words)

    def look_at_expression(self, node, spans, place, above):
        """The faults of one expression. spans: the places of the nodes in it; place: its own; above: the node that it is in."""
        kind, words, inner = node['kind'], node.get('opcode', ''), node.get('inner', [])

        def text(which):
            return self.source(which[0]).text(which[1], which[2])
        if kind in ('BinaryOperator', 'CompoundAssignOperator') and len(spans) == 2:
            at = self.operator(node, words, spans)
            for other in OTHER_COMPARISON.get(words, ()):
                self.put('comparison', at, other)
            if words in OTHER_SUM:
                self.put('sum', at, OTHER_SUM[words])
            if words in ('<<', '>>', '<<=', '>>=') and spans[1]:
                self.put('shift', spans[1], f'(({text(spans[1])}) + 1)')
            if words in ('&&', '||'):
                for operand in filter(None, spans):
                    self.put_condition(operand)
            without = SIGNED.get(type_of(inner[0]))
            if words in ('<', '<=', '>', '>=', '>>', '/', '%') and spans[0] and without and without[0] >= 4 and type_of(inner[1]) in SIGNED \
                    and inner[0]['kind'] != 'IntegerLiteral':
                self.put('sign', spans[0], f'({without[1]})({text(spans[0])})')
        elif kind == 'UnaryOperator' and place and spans[0]:
            inside = place[0], place[1], spans[0][1]
            if words in ('++', '--') and text(place).startswith(words):
                self.put('sum', (place[0], place[1], place[1] + 2), OTHER_SUM[words])
            elif words in ('++', '--') and text(place).endswith(words):
                self.put('sum', (place[0], place[2] - 2, place[2]), OTHER_SUM[words])
            elif words == '-' and place[0] == spans[0][0] and text(inside).strip() == '-':
                self.put('sign', place, f'({text(spans[0])})')
        elif kind in ('ImplicitCastExpr', 'CStyleCastExpr') and node.get('castKind') in ('IntegralCast', 'IntegralToFloating') and spans[0]:
            before, after = SIGNED.get(type_of(inner[0])), type_of(node)
            if before and (SIZES.get(after, 0) > before[0] or node['castKind'] == 'IntegralToFloating') and 'Literal' not in inner[0]['kind'] \
                    and above['kind'] != 'ArraySubscriptExpr':                   # hardly any place in an array is below 0
                self.put('sign', spans[0], f'({before[1]})({text(spans[0])})')
        elif kind == 'ConditionalOperator' and spans[0]:
            self.put_condition(spans[0])
        elif kind in CALLS:
            arguments = [(one, type_of(node)) for one, node in zip(spans[1:], inner[1:])]
            for i, (one, first) in enumerate(arguments):
                for other, second in arguments[i + 1:]:
                    if one and other and first == second and one[0] == other[0] and one[2] <= other[1]:
                        between = self.source(one[0]).text(one[2], other[1])
                        self.put('arguments', (one[0], one[1], other[2]), text(other) + between + text(one))
        if place and self.is_constant(node):
            for step in ('+ 1', '- 1'):
                changed = f'({text(place)} {step})'
                # a value of an enum keeps its type, which C++ wants
                self.put('constant', place, f'((__typeof__({text(place)})){changed})' if kind == 'DeclRefExpr' else changed)

    def is_constant(self, node):
        """Whether it is a number, or the name of one that never changes."""
        if node['kind'] in ('IntegerLiteral', 'FloatingLiteral', 'CharacterLiteral'):
            return True
        named = node.get('referencedDecl', {})
        return node['kind'] == 'DeclRefExpr' and (named.get('kind') == 'EnumConstantDecl' or named.get('name', '').startswith('k_') and is_number(node))

    def put_condition(self, place):
        text = self.source(place[0]).text(place[1], place[2])
        if text.strip('() ') not in ('0', '1', 'true', 'false'):
            self.put('condition', place, '1')
            self.put('condition', place, '0')

    def look_at_statement(self, node, place, is_in_block):
        """The faults of one statement. is_in_block: it stands among others, so that something can come in front of it."""
        kind = node['kind']
        if not place:
            return
        if kind in CAN_GO or kind == 'BinaryOperator' and node.get('opcode') in ('=', ',') or kind == 'UnaryOperator' and node.get('opcode') in ('++', '--'):
            self.put('left out', place, '')
        if is_in_block and kind not in ('DeclStmt', 'ReturnStmt', 'NullStmt', 'CompoundStmt', 'CaseStmt', 'DefaultStmt', 'LabelStmt'):
            self.put('early return', (place[0], place[1], place[1]), 'return; ' if self.result == 'void' else 'return 0; ')

    # ---- the walk

    def walk(self, node, above=None, place=None):
        """Looks at a node of a function and at all that is in it. above: the node that it is in; place: its own place."""
        kind = node.get('kind')
        if kind is None or kind in CLOSED or kind == 'VarDecl' and node.get('storageClass') in ('static', 'extern'):
            return
        inner = node.get('inner', [])
        names = [one[3] if one[3] == two[3] else None for one, two in [node['ends']]] if 'ends' in node else [None]
        spans = []
        for one in inner:                              # what comes from the same macro as this node is a part of its definition
            ends = one.get('ends')
            spans.append(self.span(one, not (ends and names[0] and ends[0][3] == names[0])) if ends else None)
        if kind == 'CompoundStmt':
            for one, where in zip(inner, spans):
                self.look_at_statement(one, where, True)
        elif kind in ('IfStmt', 'WhileStmt', 'DoStmt', 'ForStmt', 'CaseStmt', 'DefaultStmt', 'LabelStmt'):
            condition = {'IfStmt': 0, 'WhileStmt': 0, 'DoStmt': 1, 'ForStmt': 2}.get(kind)
            if node.get('hasInit') or node.get('hasVar'):
                condition = None
            if condition is not None and inner[condition].get('kind') and spans[condition]:
                self.put_condition(spans[condition])
            bodies = {'IfStmt': range(1, len(inner)), 'DoStmt': [0]}.get(kind, [len(inner) - 1])
            for i in bodies:
                if inner[i].get('kind'):
                    self.look_at_statement(inner[i], spans[i], False)
        elif above:
            self.look_at_expression(node, spans, place, above)
        for one, where in zip(inner, spans):
            self.walk(one, node, where)

    def look_at_functions(self, node, owner=''):
        """Goes through all functions of the source that have a body."""
        for one in node.get('inner', []):
            kind = one.get('kind')
            if kind in FUNCTIONS and any(part.get('kind') == 'CompoundStmt' for part in one.get('inner', [])) and not one.get('isImplicit'):
                self.function = owner + one.get('name', '')
                self.result = one.get('type', {}).get('qualType', '').split(' (')[0].strip()
                for part in one['inner']:
                    self.walk(part)
            elif kind in ('LinkageSpecDecl', 'NamespaceDecl', 'CXXRecordDecl', 'ClassTemplateDecl', 'FunctionTemplateDecl', 'ClassTemplateSpecializationDecl'):
                self.look_at_functions(one, owner + one['name'] + '::' if kind == 'CXXRecordDecl' and one.get('name') else owner)


def faults_in(command, source, wanted):
    """All faults for a source and for the headers that it includes. command: that with which clang compiles it; wanted: only files whose paths begin so."""
    done = subprocess.run([*command, '-fsyntax-only', '-Xclang', '-ast-dump=json', source], capture_output=True)
    if done.returncode:
        raise RuntimeError(f'clang does not read {source}: {done.stderr.decode(errors="replace")[:2000]}')
    tree, finder = json.loads(done.stdout), Finder(wanted)
    finder.read_locations(tree)
    finder.look_at_functions(tree)
    return list(finder.found.values())


def count_kinds(faults):
    return collections.Counter(fault.kind for fault in faults)
