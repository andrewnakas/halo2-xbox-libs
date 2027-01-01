"""Measures which pieces of a library's sources each run of its test reaches. Begin with counts_of. Reached.runs_at lists runs covering a location.

clang builds the library with a counter in each piece (-fprofile-instr-generate -fcoverage-mapping), a piece being what always runs as a whole: from the start
of a branch to the next one. After a run the tools llvm-profdata and llvm-cov, which come with clang, say how often each piece has run. This is finer than
`run_tests.py --reach`, which knows the functions of the original, but neither the branches in them nor which run it was."""
import collections
import glob
import json
import os
import shutil
import subprocess
import tempfile

import build

OPTIONS = ['-Dk_write_counts', '-fprofile-instr-generate', '-fcoverage-mapping', '-Wl,--wrap=_exit', '-Wl,--wrap=__llvm_write_binary_ids']
END = os.path.join(build.HERE, 'tests', 'write_counts.c')
CODE = 0                                               # only count code regions


def tool(name):
    """The path of a tool of the clang that builds here, or None."""
    said = subprocess.run([build.compiler_name('clang'), '--print-prog-name=' + name], capture_output=True, text=True).stdout.strip()
    return shutil.which(said) or shutil.which(name)


def missing():
    """What this computer lacks to measure, or an empty string."""
    for name in ('llvm-profdata', 'llvm-cov'):
        if not tool(name):
            return f'{name} is not installed (on Debian or Ubuntu the package llvm, in the version of clang)'
    return ''


def build_to_measure(library, pool):
    """Builds the programs of a library with the counters. Returns the path of the one that the tests run."""
    return build.build(library, options=OPTIONS, pool=pool, own_files=[END])


def functions_of(programs, run):
    """Run the programs and return their function counts and regions from llvm-cov."""
    with tempfile.TemporaryDirectory(dir=build.OUT) as folder:
        os.environ['LLVM_PROFILE_FILE'] = os.path.join(folder, '%p.profraw')          # where each program writes its counts
        try:
            run()
        finally:
            del os.environ['LLVM_PROFILE_FILE']
        written = [path for path in glob.glob(os.path.join(folder, '*.profraw')) if os.path.getsize(path)]
        if not written:
            return []
        lines, merged = os.path.join(folder, 'written'), os.path.join(folder, 'merged')
        with open(lines, 'w') as file:
            file.write('\n'.join(written))
        subprocess.run([tool('llvm-profdata'), 'merge', '-sparse', '-f', lines, '-o', merged], check=True, capture_output=True)
        others = [word for program in programs[1:] for word in ('-object', program)]
        said = subprocess.run([tool('llvm-cov'), 'export', '-format=text', '-skip-expansions', '-instr-profile=' + merged, programs[0], *others],
                              check=True, capture_output=True).stdout
    return json.loads(said)['data'][0]['functions']


def counts_of(programs, run):
    """Calls run(), which starts some of these programs. Returns file -> {region: whether it has run}, where a region is (first line, column, last line,
    column); an empty dictionary if no nonempty profile was written."""
    found = collections.defaultdict(dict)
    for function in functions_of(programs, run):
        for first, column, last, end, count, file, _, kind in function['regions']:
            if kind == CODE:                           # one function can be in several objects: it counts if any of them has run
                regions, region = found[os.path.relpath(function['filenames'][file], build.ROOT)], (first, column, last, end)
                regions[region] = regions.get(region, False) or count > 0
    return found


class Reached:
    """What the runs of one library reach. by_run: run -> what counts_of gives."""

    def __init__(self, by_run):
        self.by_run = by_run
        self.regions = collections.defaultdict(set)
        for counts in by_run.values():
            for file, regions in counts.items():
                self.regions[file].update(regions)

    def runs_at(self, file, line, column):
        """The runs that come to a place. file: its path from the top folder of the repository."""
        around = [region for region in self.regions.get(file, ()) if region[:2] <= (line, column) < region[2:]]
        if not around:
            return []
        inmost = max(around, key=lambda region: (region[:2], [-n for n in region[2:]]))
        return [run for run, counts in self.by_run.items() if counts.get(file, {}).get(inmost)]

    def packed(self):
        """The same as text for a file."""
        files = {file: sorted(regions) for file, regions in self.regions.items()}
        runs = {run: {file: [i for i, region in enumerate(files[file]) if regions.get(region)] for file, regions in counts.items()}
                for run, counts in self.by_run.items()}
        return json.dumps({'files': files, 'runs': runs})

    @classmethod
    def unpacked(cls, text):
        said = json.loads(text)
        files = {file: [tuple(region) for region in regions] for file, regions in said['files'].items()}
        found = cls({run: {file: {files[file][i]: True for i in numbers} for file, numbers in by_file.items()} for run, by_file in said['runs'].items()})
        for file, regions in files.items():
            found.regions[file].update(regions)
        return found
