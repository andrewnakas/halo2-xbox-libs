#!/usr/bin/env python3
"""check_pages: compares the pages of the libraries (src/*/README.md), their index (docs/README.md) and the pages on native/ with the sources.
  python docs/check_pages.py     prints what is wrong, and ends with 1 if anything is

What has to hold:
  - Each file of a folder stands exactly once in the first column of the table of its page; those of a folder without a page stand in the
    table of another one.
  - A row of these tables has one file, or a source with the header of the same name.
  - What a link leads to exists: the file, and the heading behind a '#'. If the text of a link is the name of a file, the link leads to
    that file.
  - What stands between backticks and looks like a name is a word of the sources, and what looks like a source file is one.
  - `name` (37d797), `name`, 37d797 and `name` at 37d797: the function with this name has this address in docs/RENAMES.tsv. For a function of
    the game, which is not in that list, a comment of the sources has to say the same.
  - `name` ([file](file)) and `name` in [file](file): the function stands in this file. So do all of several names in front of it:
    `name`, `name` and `name` ([file](file)).
  - Above the table of a page are at most 60 lines, and each question of the index has a function and its file.
Whether a sentence is right this cannot tell."""
import collections, glob, os, re, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
rd = lambda p: open(p, encoding='utf-8', errors='replace').read().replace('\r', '')

NAME = r'(?:~?[A-Za-z_]\w*::)*~?[A-Za-z_]\w*'
LINK = r'\[[^\]]*\]\(([^)\s]+)\)'
SOURCE = r'[\w./]*\w\.(?:cpp|c|h|asm|inc|py|md|tsv|csv)'
k_most_lines = 60                       # above the table of a page
# the pages on native/, which have no table of files
NATIVE = ['docs/NATIVE.md', 'docs/NATIVE_NETWORK.md', 'docs/NATIVE_ONLINE.md', 'docs/NATIVE_SOUND.md', 'docs/NATIVE_GRAPHICS.md', 'docs/NATIVE_SYSTEM.md',
          'docs/NATIVE_TITLE.md', 'docs/NATIVE_PC.md', 'docs/NATIVE_GAME.md', 'docs/NATIVE_WINDOWS.md', 'docs/NATIVE_64_BITS.md',
          'docs/NATIVE_TESTS.md', 'docs/NATIVE_FAULTS.md', 'native/instead/README.md']


def plain(name):
    """the name that a page writes: without what the compiler puts around it"""
    return re.sub(r'^_(\w+)@\d+$', r'\1', name)


def functions():
    """name -> {(address, file)}; a method also stands under its name without the class"""
    out = collections.defaultdict(set)
    for l in rd(ROOT + '/docs/RENAMES.tsv').splitlines()[1:]:
        address, name, file = l.split('\t')[:3]
        for n in {name, plain(name), name.split('::')[-1]}:
            out[n].add((address[2:], 'src/' + file))
    return out


def headings(path):
    """the anchors of a page, as GitHub makes them"""
    titles = re.findall(r'^#+ +(.*?) *$', rd(path), re.M)
    return {re.sub(r'[^\w\- ]', '', t.lower()).replace(' ', '-') for t in titles}


def check(page, known, words, game, files):
    """what is wrong in a page. `game` has the pairs of name and address that comments give for the game, `files` the names of all files"""
    text, here, wrong = rd(page), os.path.dirname(page), []
    for link in re.findall(LINK, text):
        if re.match(r'\w+:', link):
            continue
        file, _, anchor = link.partition('#')
        target = os.path.normpath(os.path.join(here, file)) if file else page
        if not os.path.exists(target):
            wrong.append(f'the link {link} leads nowhere')
        elif anchor and anchor not in headings(target):
            wrong.append(f'the link {link}: no such heading')
    for shown, link in re.findall(rf'\[`?({SOURCE})`?\]\(([^)\s#]+)', text):
        if os.path.basename(shown) != os.path.basename(link):
            wrong.append(f'the link with the text {shown} leads to {link}')

    flat = re.sub(r'\s+', ' ', text)
    for name in sorted(set(re.findall(rf'`({NAME})(?:\(\))?`', flat))):
        if name not in known and any(part not in words for part in name.replace('~', '').split('::')):
            wrong.append(f'the sources have no {name}')
    for file in sorted(set(re.findall(rf'`({SOURCE})`', flat))):
        if os.path.basename(file) not in files:
            wrong.append(f'there is no file {file}')
    for name, address in re.findall(rf'`({NAME})`(?: \(|, | at )([0-9a-f]{{5,6}})\b', flat):
        if address not in {a for a, _ in known.get(name, ())} and (name in known or (name, address) not in game):
            wrong.append(f'{name} is not at {address}')
    for names, link in re.findall(rf'((?:`{NAME}`(?:,| and|, and| or|, then) )*`{NAME}`) (?:\(|in ){LINK}', flat):
        target = os.path.relpath(os.path.join(here, link), ROOT)
        for name in re.findall(rf'`({NAME})`', names):
            if name in known and '/orig/' not in target:
                stands = target in {f for _, f in known[name]}
            else:                               # a helper, a type or a constant; or public source, which the list has under our file
                full = os.path.join(ROOT, target)
                stands = os.path.isfile(full) and name.split('::')[-1] in re.findall(r'\w+', rd(full))
            if not stands:
                wrong.append(f'{name} does not stand in {target}')
    return wrong


def form(page):
    """what is wrong in the form of a page: its length above the table, and the rows of the index"""
    lines, wrong = rd(page).splitlines(), []
    if page == ROOT + '/docs/README.md':
        for l in lines:
            if re.match(r'\| (?!\*\*|---|Question )', l) and not re.search(rf'`{NAME}`.*{LINK}\) \|$', l):
                wrong.append(f'no function and file for the question: {l.split("|")[1].strip()}')
    elif '## The files' not in lines:
        wrong.append('no heading "The files"')
    elif lines.index('## The files') > k_most_lines:
        wrong.append(f'{lines.index("## The files")} lines above the table, more than {k_most_lines}')
    return wrong


def tables(pages):
    """(page, what is wrong) for the tables: a file of src/ belongs into one row, on the page of its folder; the files of a folder without
    a page belong onto the page of another library"""
    wrong, rows = [], collections.defaultdict(list)
    for page in pages:
        for row in re.findall(r'^\|([^|]*)\|', rd(page), re.M):
            links = re.findall(LINK, row)
            if len({os.path.splitext(l)[0] for l in links}) > 1:
                wrong.append((page, f'several files in one row: {", ".join(links)}'))
            for link in links:
                rows[os.path.normpath(os.path.join(os.path.dirname(page), link))].append(page)
    for file in sorted(p for p in glob.glob(ROOT + '/src/*/**/*', recursive=True) if os.path.isfile(p) and p not in pages):
        name = os.path.relpath(file, ROOT)
        own = os.path.join(ROOT, *name.split('/')[:2], 'README.md')
        on = rows.pop(file, [])
        if own in pages and own not in on or not on:
            wrong.append((own, f'no table has {name}' if not on else f'the table lacks {name}'))
        elif len(on) > 1:
            wrong.append((on[1], f'{name} stands in {len(on)} rows'))
    return wrong + [(on[0], f'the table has {os.path.relpath(f, ROOT)}, which is no file of a library') for f, on in rows.items()]


def main():
    known = functions()
    words, game = set(), set()
    for p in (p for d in ('src', 'include', 'in_c', 'config', 'native') for p in glob.glob(f'{ROOT}/{d}/**/*', recursive=True)):
        if os.path.isfile(p) and (p.endswith(('.c', '.cpp', '.h', '.asm', '.inc', '.csv')) or f'{ROOT}/native/' in p):
            source = rd(p)
            words.update(re.findall(r'\w+', source))
            game.update(re.findall(r'(\w+) at (?:0x)?([0-9a-f]{5,6})\b', source))
    files = {os.path.basename(p) for d in ('src', 'include', 'in_c', 'config', 'docs', 'tools', 'native')
             for p in glob.glob(f'{ROOT}/{d}/**/*', recursive=True)}
    pages = sorted(glob.glob(ROOT + '/src/*/README.md'))
    wrong = tables(pages)
    for page in pages + [ROOT + '/docs/README.md']:
        if not os.path.exists(page):
            wrong.append((page, 'does not exist'))
            continue
        wrong += [(page, w) for w in form(page) + check(page, known, words, game, files)]
    for page in (os.path.join(ROOT, page) for page in NATIVE):
        wrong += [(page, w) for w in check(page, known, words, game, files)]
    for place, what in wrong:
        print(f'{os.path.relpath(place, ROOT)}: {what}')
    print(f'{len(pages)} pages of libraries, {len(wrong)} faults')
    return 1 if wrong else 0


if __name__ == '__main__':
    sys.exit(main())
