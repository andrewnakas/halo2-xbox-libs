# Halo 2 (Xbox) library code

C, C++ and assembly for the library functions in the retail Halo 2 Xbox executable: the C runtime, XAPI, DirectSound, Direct3D, XNet,
XOnline, the voice library, USB and input, the WMA decoder and Bink. Built with the period's compiler, all **5,687 functions (929,424
bytes) give retail's bytes**. The game itself is in [halo2-decompiled](https://github.com/kirklandsig/halo2-decompiled); 649 of the
functions counted here are compiled from its sources.

The code is written from the retail executable, for preservation, research and interoperability. No game files, no development kit and no
leaked material are in here or were used: see [LEGAL.md](LEGAL.md) and [PROVENANCE.md](PROVENANCE.md).

## How it reads today

Nearly every function has a name, a sentence that says what it does, and its address in the executable; the files are sorted by subject.
Start with [docs/READING_THE_SOURCE.md](docs/READING_THE_SOURCE.md). Names and forms follow
[halo2-decompiled](https://github.com/kirklandsig/halo2-decompiled). `python tools/words.py stat` counts what is left. Help is very
welcome: [CONTRIBUTING.md](CONTRIBUTING.md), and the [issues](https://github.com/andrewnakas/halo2-xbox-libs/issues) say who works on
what.

310 functions are assembly: 241 were hand-written in retail, 69 came from Intel's compiler. [docs/STEERED.md](docs/STEERED.md) lists the
places in the C and C++ sources that are worded only for the compiler.

## Build and check

You need your own copy of the game's `default.xbe` (SHA-256
`03215919bb7163259257d361f4c7bf802a7ab12aa85e2689436369b5c427935d`), Visual C++ 7.1 (compiler 13.10.3077, `ml.exe`, and its standard C
headers), Python 3, and Wine if this is not Windows. No header or library of the Xbox development kit is needed.

```
pip install -r requirements.txt
export RETAIL_XBE=/path/to/default.xbe
export VC71_BIN=/path/to/vc71/bin           # cl.exe, link.exe, ml.exe
export VC71_INCLUDE=/path/to/vc71/include   # string.h and the others
./xl all                                    # everything; on Windows: python tools/xl.py all
./xl lib src/xpp                            # one library
./xl check src/xpp/usb_hub.cpp 40ddd7       # one function, side by side
```

The 649 functions from halo2-decompiled are not compiled here; `./xl all` carries their result over from there.
Some tools for hard matches (`trace`, `whatif`, `gamelink.py`, `havok_eh.py`, `tools/lane`) need parts of the author's workbench that
are not in this repository.

## Documents

- [docs/READING_THE_SOURCE.md](docs/READING_THE_SOURCE.md): where things are, and what the names say
- [docs/RENAMES.tsv](docs/RENAMES.tsv): each function's address, name and file, and the file it was in before
- [docs/GUIDE.md](docs/GUIDE.md): the tools, the flags of each library, how a library is made readable
- [docs/IDIOMS.md](docs/IDIOMS.md): what the compiler does with which spelling, measured
- [docs/STEERED.md](docs/STEERED.md): spellings that exist only for the compiler
- [docs/AS_IN_THE_ORIGINAL.md](docs/AS_IN_THE_ORIGINAL.md): what the libraries do and nobody would expect, probably mistakes; for ports

## License

GPL-3.0-or-later, see [LICENSE](LICENSE), the same as halo2-decompiled and with the same additional permission under section 7:

> If you modify this program, or any covered work, by linking or combining it with the libraries of the Microsoft Xbox Development Kit
> (or modified versions of those libraries), containing parts covered by the terms of their licenses, the licensors of this program grant
> you additional permission to convey the resulting work.

Files from other projects keep their own terms, stated in the files:

- `src/zlib/orig`: zlib 1.1.4 (zlib license)
- `src/bink/orig`: Takuya Ooura's FFT package
- `include/xboxkrnl`, `config/xboxkrnl.def`: nxdk (CC0-1.0)
- `config/functions_upstream.csv`: halo2-decompiled (GPL-3.0-or-later)

## Thanks

To kirklandsig and everyone at halo2-decompiled, whose sources, function table and tools this work stands on.
