# Provenance

The rules are those of [halo2-decompiled](https://github.com/kirklandsig/halo2-decompiled/blob/main/PROVENANCE.md). Everything here can be
checked by anyone with a retail copy of the game: each function is compared with the executable, byte for byte, and with every address it
refers to.

## Where things come from

| What | How |
|---|---|
| The code | Written from the machine code of the retail executable, nearly all of it by Claude (Anthropic's AI) in sessions run by andrewnakas. The sessions were told not to copy or recall source code or headers of Microsoft or RAD, and had no development kit, leaked source or symbol file to look at |
| Function boundaries | halo2-decompiled's table (`config/functions_upstream.csv`), refined from the machine code (`config/bounds.csv`) |
| Names such as `RtlAllocateHeap`, `XapiThreadStartup` or `?...@XHVNamespace@@...`: about 1,190 library functions | halo2-decompiled's table. That project derived them from the libraries' signatures, see its own provenance notes. Class and structure names inside such decorated names come with them |
| Kernel imports | nxdk's public headers (CC0) |
| The data: tables and first values of variables | Most are not here: the source declares them, and `native/` has lists of their names, addresses and sizes, by which a program reads them from your own executable. A number that stands in `native/` in place of one is calculated by a formula, belongs to a public standard that is named there, or is a choice of ours. Keys, first values of ciphers, a secret number and the programs of the signal processors are on no list: the source declares them and says `left out on purpose` |
| zlib, the FFT of Bink | The public originals, in the `orig` folders |
| All other names | Chosen from what the code does. `g_<address>` and `field_<offset>` stand where nobody has chosen yet |

## What may not come in

Code, symbols, names, strings or comments from leaked source code, leaked program databases or linker maps, internal builds, confidential
documents, or files of the Xbox development kit.

## If you see something

A name or a passage that you recognize from such a source is a mistake, even if someone arrived at it by themselves. Please open an issue
with file and line; it will be renamed or rewritten.
