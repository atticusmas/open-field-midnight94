# Install and roll back Midnight94 v0.15

Use a Field already on **1.7.3+0 with Open-Field 0.31, released base 49 and N2**. Check the boot screen for `open-field 0.31` and the installer room panel for N2 and 16 MiB. Base 49 has SHA-256 `848f9ec47769dea7dbf250efb5c3fb093f9b634cfbb5b2755e32873cc6a6fa04`. [Pinned Open-Field release](https://github.com/LaP0573/open-field/tree/7470afbcd4f92d82f35278812d1f2b0b89c2a581) · [Open-Field installer](https://lap0573.github.io/open-field/)

## Install

If RC6 is already installed, replace `wave.pack`, `optic.pack` and `virus.pack` in **packs**, then restart. Your existing Wave and Optic libraries are ready to browse.

If you already installed the 16-pack trial with Wave 16, replace `wave.pack` in **packs** and restart to get Wave 17's display repair. Wave 17 uses your existing sounds and Wave Banks folder.

1. Unzip the Field archive. Back up your existing `packs` folder and saves. If available, run `sha256sum -c SHA256SUMS` inside the extracted ZIP.
2. In Disk mode, copy the 16 individual `packs/*.pack` files to the Field's **packs** folder and replace their same-named files. The full-drive MTP path is `user/pk/`. Keep the matching `base.pack`. If you installed `pulsar.pack` or `culture.pack` from an earlier trial, move those files to your backup. You can also use the Open-Field installer's **+** button to install the packs.
3. Exit Disk mode and restart. Use **Shift + T1** to pick a synth and **Shift + T3** to pick an effect on the synth, drum or Master. Open their pages with T1 or T3. Eight sounds per synth are seeded after the first start when the unit has space, and their folders appear after the next restart.
4. Re-enter Disk mode after that first start. Open-Field creates **Wave Banks**, **Optic Samples** and **Optic Auditions**. Copy the files from each `folders/` directory directly into its matching Field folder. **Optic Samples** holds the first four SFZs in 52 files and **Optic Auditions** holds the five auditions in 59 files. All nine appear in the same blue-click picker. **Wave Banks** holds 19 supplied WAVs. Factory Discs and wavetables play without copying any files.
5. Optic's blue click opens its picker. Turn to **Prism Tines** and click again. Play after **SFZ ready** appears. Use the same blue gesture on Wave to select a factory bank or WaveEdit WAV. [Optic and SFZ guide](OPTIC-SFZ.md)

**Slow Colony** is corrected under its original name. If an earlier test already seeded its invalid file, copy `replacements/virus/slow colony.json` over that factory file at `user/synth_presets/virus/slow colony.json`. A clean install seeds the corrected file automatically.

## Remove or roll back

Remove a pack's exact file from **packs**, then restart. Use the help key while powering on for an Open-Field safe start if you need to remove a pack after a boot issue. The sample and sound folders can be backed up separately.

To roll back to RC6, restore the three matching pack files from your backup and restart. For RC5, restore its pack files. To hear an Optic audition in RC5, copy its map and all its WAVs into **Optic Samples** and select it again. To return to v0.14, use that release's host requirements and its 13 pack files. Remove `optic.pack`, `orbit.pack` and `virus.pack` when restoring v0.14. [v0.14 packs and compatibility](https://github.com/midnightops94/open-field-midnight94/tree/midnight94-v0.14)

If a pack is left out or switches off, capture the boot line and Open-Field log with the slot, pack and preset before restarting. [Open-Field owner guide](https://github.com/LaP0573/open-field/blob/7470afbcd4f92d82f35278812d1f2b0b89c2a581/docs/guide.md)
