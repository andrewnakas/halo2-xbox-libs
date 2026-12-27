# Contributing

Thank you for helping. Everything matches, so the work now is to make it readable: names, comments, files by subject. The conventions are
those of [halo2-decompiled](https://github.com/kirklandsig/halo2-decompiled), so that the two read as one.

## Who does what

One [issue](https://github.com/andrewnakas/halo2-xbox-libs/issues) for each library. Write in it that you take it, or which address range
of it; one owner for each folder at a time. An issue without news for five days is free again. Pick any that nobody has.

## What a readable library looks like

[src/xpp](src/xpp) is the example, and [docs/GUIDE.md](docs/GUIDE.md#names-comments-files-by-subject) says how to get there.

- **Functions** say what they do, with the subject in front: `usb_hub_attach`, `ohci_open_endpoint`. Methods need no subject.
  `// @retail 0x40e92b` stands above each one. The checker takes the address from there. Constructors, destructors, operators and
  tables of virtual functions have a line `// @symbol ??1c_stream@@UAE@XZ 0x3a1234` instead, with the compiler's own name.
- **Types and variables:** `s_name`, `c_name`, `u_name`; globals `g_name`, listed in `config/globals.csv`.
- **Constants:** `k_name`. The values of an enum are `_name`, and the enum is `e_name` if its values begin alike:
  `enum e_pause { _pause_over, _pause_now }`. Names of public documents keep their capitals (`STATUS_PENDING`, `NV097_CLEAR_SURFACE`); they
  are listed in [docs/words/public_names.txt](docs/words/public_names.txt). `python tools/style.py list` shows what does not have this form.
- **Records** have their size behind them, `CHECK_SIZE(s_name, 0x1c);`, and the compiler stops if it is wrong. `python tools/layout.py write`
  puts it there and compares the offsets in the comments with the real ones.
- **Unknown stays unknown:** `function_3b065b`, `g_48480c`, `field_1c`. Better no name than a guess.
- **Comments:** a sentence or two above each function that say what it does, and what happens when it fails, in
  plain words. Give the unit of a time or a size. Nothing about failed attempts.
- **Files** by subject. The first lines say what is in them and where to begin reading.
- **Worded only for the compiler?** Say so in the source, and in [docs/STEERED.md](docs/STEERED.md).
- **A name holds for every use,** not only for the case one had in mind.
- **Numbers with a meaning** become constants; look in the header first, the constant may be there already.

Read the names once more against the code at the end. That finds mistakes that the checker cannot see: a wrong name matches too.

## Pull requests

- **Nothing may be lost:** `./xl all` must say `lost 0` and 5,687. Paste its last lines into the pull request.
- Small ones are easier to read: a file or a subject is a good size.
- Changes in `include/` are shared; keep them to your library where you can.
- Leave `config/status.csv` out; it is written again when the pull request is merged.
- Commit with your GitHub no-reply address, and no paths of your own computer.
- Tick the boxes on provenance. See [PROVENANCE.md](PROVENANCE.md) for what may not come in.

By contributing you agree that your work is under GPL-3.0-or-later with the additional permission in the [README](README.md#license).
