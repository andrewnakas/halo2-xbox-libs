# Halo 2 (Xbox) library code

C, C++ and assembly for the library functions in the retail Halo 2 Xbox executable: the C runtime, XAPI, DirectSound, Direct3D, XNet,
XOnline, the voice library, the WMA decoder and Bink. Built with the period's compiler, all 5,687 functions give retail's bytes. 649 of
them are compiled from sources of [halo2-decompiled](https://github.com/kirklandsig/halo2-decompiled), which holds the game itself.

Private for now. Most functions still have numbers for names. The USB and input library (`src/xpp`) is done and shows what the others
should look like; `docs/GUIDE.md` says how. Start with `docs/GUIDE.md`; `docs/STEERED.md`
lists the places that are worded only for the compiler.

## License

GPL-3.0-or-later, see `LICENSE`. Files from other projects keep their own terms, stated in the files:

- `src/zlib/orig`: zlib 1.1.4 (zlib license)
- `src/bink/orig`: Takuya Ooura's FFT package
- `include/xboxkrnl`, `config/xboxkrnl.def`: nxdk (CC0-1.0)
