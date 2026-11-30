# Rebuild Midnight94 v0.15

Use the source revision recorded in `manifest.json` in the Field ZIP. The v0.14 comparison uses `083486c8f7fdd142f93a2533e81e22a297b7f0d7`.

- Build Wave, Orbit, Virus and Optic with Open-Field `7470afbcd4f92d82f35278812d1f2b0b89c2a581`. This is the released 0.31/base 49 SDK.
- Build the carried devices with Open-Field SDK `25a8d7f524ec3f46902cbd8a96779df32fa5e9bc`.
- Link each SDK's `open-xy/tooling` to the tooling directory from Open-XY `f10f6bdc397b2766bb02ee68041687fcc478bdd1`. Link `open-xy/local/toolchain` to the Engine Lab Blackfin toolchain root. The manifest records the GCC, assembler and linker hashes.
- Host checks use Python 3, g++, NumPy, svgpathtools, Inkscape and ffmpeg. The manuals use ReportLab, PyMuPDF, python-docx, Liberation Sans and Liberation Mono.

From the editable source snapshot, use empty output directories:

```sh
python3 tools/build_release.py --sdk20 "$SDK20" --sdk49 "$SDK49" --out "$NEW_OUT" --compare packs
python3 tools/validation/host_release.py --sdk "$SDK49" --packs packs --out "$HOST_OUT" --preset-sweep
python3 tools/validation/host_release.py --sdk "$SDK49" --packs packs --out "$ASAN_OUT" --preset-sweep --sanitize
python3 tools/validation/render_pages.py --host "$HOST_OUT" --out "$PREVIEWS"
python3 tools/make_manual.py --previews "$PREVIEWS" --out docs/Midnight94-Field-Manual-v0.15.pdf
python3 tools/make_manual_docx.py --previews "$PREVIEWS" --out docs/Midnight94-Field-Manual-v0.15.docx
```

Add `--device wave` or another pack ID for a one-pack build. `make_pages.py` regenerates Orbit and Virus art and the Optic panel anchors. `make_virus_resonance.py` regenerates the three highest filter coefficient rows. `make_audio_assets.py` regenerates the three Wave starters and the shared sine table. The checked-in assets are ready for the build. Use `python3 tools/make_wave_expansion.py assets/sidecars/wave-expansion` to regenerate the sixteen original WaveEdit files and their hashes.

## SFZ samples

Prism Tines can be generated with `tools/make_optic_demo.py "$OPTIC_DEMO_OUT"`. The source includes three prepared examples under `assets/sidecars/optic-expansion`. To regenerate them, extract the pinned inputs named in `validation/asset-pins.json` and pass the original SFZ file from each to the converter. FFmpeg 7.1.5 was used.

```sh
python3 tools/prepare_optic_examples.py --harp "$HARP_SFZ" --kalimba "$KALIMBA_SFZ" --ocarina "$OCARINA_SFZ" "$OPTIC_EXAMPLES_OUT"
```

The five Optic Auditions maps and their inputs are recorded in `assets/sidecars/optic-auditions/manifest.json`. The preparation and picker audit commands are in its `Source/README.md`.

## Loader and cycle simulation

The host loader replay uses a locally supplied stock LDR and checks its digest before running. It also checks the pinned N2 digest. Keep replay scratch outside the source and release archives. Use released base 49 in the loadout.

```sh
python3 tools/validation/replay_loader.py --sdk "$SDK49" --stock "$OWNED_STOCK" --packs "$LOADOUT" --work "$PRIVATE_SCRATCH"
python3 tools/validation/stress_allocator.py --base42 "$BASE42" --base49 "$SDK49" --out "$MEMORY_OUT"
```

Wave's relative timing fixture uses GNU GDB 10.2's Blackfin simulator. Pin the source archive to SHA-256 `aaa1223d534c9b700a8bec952d9748ee1977513f178727e1bee520ee000b4f29`. Run `tools/validation/prepare_bfin_sim.py "$GDB_SOURCE"` on a fresh copy. It updates the signal-stack constant for modern libc and handles the full signed BF707 product into R1:R0 as one instruction. Configure in an empty build folder with `--target=bfin-elf --disable-gdb --disable-gas --disable-ld --disable-binutils --disable-gprof --disable-gold --disable-readline --disable-nls --disable-werror --disable-tui --with-sysroot`. Build `all-sim` with `CFLAGS='-g -O2 -Wno-error=implicit-function-declaration -Wno-error=int-conversion'`. [GNU GDB 10.2](https://ftp.gnu.org/gnu/gdb/gdb-10.2.tar.xz)

```sh
python3 tools/validation/wave_blackfin.py --sdk "$SDK49" --sim "$SIM_BUILD/sim/bfin/run" --previous "$RC6_CHECKOUT"
python3 tools/validation/wave_blackfin.py --device optic --sdk "$SDK49" --sim "$SIM_BUILD/sim/bfin/run" --previous "$RC6_CHECKOUT"
```

The simulator runs 1,920 voice callbacks per scene. Wave covers factory and user playback, including bends, modulated controls and scheduled bank changes. Optic covers a factory Disc and a looping stereo 44.1 kHz user sample. The simulator compares clean render fingerprints and measures Drive 99. It does not include Field DDR stalls, interrupt service or mixer timing.

## Update the manual

Edit `docs/FIELD-MANUAL.md` to regenerate the PDF and Word copy together. Both follow the published v0.14 spreads. The PDF reuses the corresponding original panel when its copy is unchanged.
