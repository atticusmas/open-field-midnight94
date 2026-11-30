# Optic Open-Field pack

Optic 6 uses the supported level-10 engine, picture, memory, file and kept-value APIs in Open-Field 0.31/base 49. The `source` tree builds `packs/optic.pack`. `optic.cpp` owns the key actions, the display and the staged SFZ load from both Optic folders. `sfz.hpp` checks the supported mapping subset. `reader.hpp` renders the factory and SFZ sources through the same Colour, Age, Dust and Bloom stage, and applies Warp to the reader's pitch. Shift + blue applies 00–99 Drive after that stage, with the value kept in the sound.

- `bank/optic-v6-bank.pcm` is the original 786,432-byte V6 bank. It contains eight Discs with three 22.05 kHz source samples apiece. SHA-256 `54bb139a6572aa3fecb2728614c0b6f40affb840c7e2db2e7cc41b365a0f9c18`.
- `optic.svg` adapts the Bright Rim art for native text anchors, Disc names, live Colour, Age, Warp and Bloom, and the SFZ browser. The original bank and art are MIT-licensed. [Optic license](../../LICENSES/Optic-MIT.txt)
- The fixed-point reader retains the factory PCM and interpolation from RC2. Red Bloom now shapes both onset level and brightness. The Time control sets the opening and closing rates. Flutter adjusts Warp rate. Pitch arrives once per block through the released pack API.

See [Optic SFZ](../../OPTIC-SFZ.md) for the supported maps and [Build](../../BUILD.md) for exact toolchain pins and commands.
