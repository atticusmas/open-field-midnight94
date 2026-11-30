# Optic · Discs and SFZ

Optic opens on Choir, the first of eight factory Discs. All eight use the approved Optic V6 PCM. Blue click opens the browser, blue turn scrolls, blue click selects, and red or T1 goes back. The active Disc or SFZ name appears above the rim. The native corner readouts show Colour, Age, Warp and Bloom as they are heard, including LFO movement.

The picker shows **Optic Samples** or **Optic Auditions** beneath each SFZ name. The selected folder is kept with the sound. Older sounds with a filename alone still look in **Optic Samples**. If you move a bank to the other folder, select it there and save the sound again.

| Encoder | Control | Sound and display |
| --- | --- | --- |
| Blue | Colour | Tilts the sample from soft to bright and emphasizes a different groove band |
| Ochre | Age | Adds filtering and wear, which appears along the grooves |
| Gray | Warp | Adds pitch drift and tilts the disc around the fixed pickup |
| Red | Bloom | Changes the onset and closing of the brighter tone. The red rim follows the voice's opening and signal |

Hold **Shift** for **Drive** on blue, **Dust** on ochre, **Flutter** on gray, and **Bloom Time** on red. Drive works on Discs and SFZs, from clean at 00 to thick breakup at 99. It's saved with the sound. Age darkens and softens the sample, with a little wear noise. Dust adds independent surface grit and occasional ticks. Warp sets pitch-wobble depth and Flutter sets its speed. At Warp 00, Flutter leaves the pitch steady. Bloom sets how far the aperture opens and closes. Bloom Time sets how quickly it moves. At Bloom 00 the aperture leaves the attack open.

On T4, **Tremolo** varies level on the selected Disc or SFZ. The sound stays the same pitch and source. An RC3 sound that used Disc as an LFO destination uses Tremolo when opened in this version.

## Included instruments

The archive contains nine SFZ instruments in two named Field folders. The four instruments in `folders/Optic Samples/` use 52 slots. The five instruments below are in `folders/Optic Auditions/` and use 59 slots. Copy each collection into the matching folder after the first pack boot. The two collections fit on the Field together, with a limit of 64 files in each folder.

| Instrument | WAVs | What to try |
| --- | ---: | --- |
| Prism Tines | 6 | Three pitches with soft and firm layers. Start around C3, C4 or C5 |
| Concert Harp | 22 | Broad key range and long plucked tails. Try a wide arpeggio with low Bloom |
| Kalimba | 8 | Compact pluck with fixed key zones. Use Dust sparingly and keep the attack quick |
| Ocarina | 12 | Looped wind sample with its original key map, C4 through G♯6. Hold C5 and open Bloom |

Concert Harp, Kalimba and Ocarina use CC0 FreePats recordings. The harp tuning corrections are in the PCM. Kalimba uses the first take in each round-robin group and keeps its original pitch corrections. Ocarina uses the original loop points. All four use the Field envelope. [Harp](https://freepats.zenvoid.org/OrchestralStrings/harp.html#ConcertHarp) · [Kalimba](https://freepats.zenvoid.org/Ethnic/kalimba.html) · [Ocarina](https://freepats.zenvoid.org/Wind/ocarina.html#Ocarina1)

| Audition instrument | WAVs | What to try |
| --- | ---: | --- |
| Finger Bass YR | 11 | Drop two octaves to try the fingered Yamaha RBX notes |
| Hohner Accordion | 11 | Hold a midrange chord and raise Warp |
| Tubular Bells | 10 | Play across the middle register with a slow Bloom |
| FSBS Jazz Guitar | 11 | Use a low Bloom setting for a clean plucked attack |
| Ergo Bowed | 11 | Drop an octave or two for the low electric upright bass |

Short audio examples are in `auditions/optic-library/`. Source archive hashes are in `validation/optic-auditions.json` and the CC0 licenses are in `LICENSES/Optic Auditions/`.

## Play Prism Tines

1. Install `packs/optic.pack` and restart the Field. Open-Field creates **Optic Samples** (`user/pf/optic-samples/`).
2. Enter Disk mode. Copy `Prism Tines.sfz` and the six WAVs it names from `folders/Optic Samples/` into **Optic Samples** on the Field. You can copy the whole folder's contents to try all four instruments.
3. Leave Disk mode and open Optic. Click blue, turn to **Prism Tines**, and click blue to select. Play after **SFZ ready** appears. Play around C3, C4 and C5 with different velocities. Prism Tines uses a soft or firm recording in each of three key ranges.
4. Save a new Field sound to keep its SFZ name and Optic controls. Load that sound and give Optic time to show **SFZ ready** before checking playback. Opening T1 requests the load. A note can request recall if the page is closed. The displayed factory Disc is the fallback while a recalled map is loading or unavailable.

Optic reads the complete instrument on selection, one WAV per display frame. Its audio callback reads the resulting RAM bank. The current instrument keeps playing while a new one loads. On a cold start, **preparing RAM** means the base is still clearing working memory. Red cancels a manual load. Optic can remember two preloaded programs while you switch between them. When an older buffer is needed for a new instrument, voices still using it end safely. After adding or replacing files, exit Disk mode and select the instrument again to refresh it.

## Bring an SFZ instrument

If the `.sfz` and every referenced WAV are in one folder and follow the limits below, copy those files directly into **Optic Samples** or **Optic Auditions**. Keep the map and all its WAVs together in the chosen folder. File names can have up to 39 plain ASCII characters including the extension.

Base 49 exposes a single level inside each registered folder. You can keep subfolders on your computer and use the included Python 3 preparer to produce a copy-ready map. Give it the SFZ file or a folder containing one map, and choose a new output folder. Copy the output folder's **files** into either Field folder. The tool follows relative paths and `default_path` within the source tree, checks the map and audio, and flattens the output. You can use `--root` if the source library keeps the map and samples in sibling folders.

```sh
python3 tools/prepare_optic_sfz.py "/path/to/My Instrument.sfz" "Optic-ready"
```

On Windows, use `py -3` if that is how you launch Python. The preparer keeps the original files and their PCM content. Open-Field's released pack API shows up to 64 files per folder and exposes one folder level. [Open-Field folder API](https://github.com/LaP0573/open-field/blob/7470afbcd4f92d82f35278812d1f2b0b89c2a581/docs/base.md#level-3-folders-files-and-text)

## SFZ support in this trial

- Standard `<global>`, `<master>`, `<group>`, and `<region>` inheritance. The preparer also reads `<control> default_path`.
- `sample`, `key`, `lokey`, `hikey`, `pitch_keycenter`, `lovel`, `hivel`, `offset`, `end`, `loop_mode`, `loop_start` and `loop_end`. Keys accept MIDI numbers or note names such as C4. Loops accept `no_loop`, `one_shot`, `loop_continuous`, and `loop_sustain`. Use explicit loop bounds for a subset of a sample. The loop endpoint in the SFZ is inclusive.
- Mono or stereo PCM16 WAV, 8–96 kHz, up to 2 MiB per WAV. Each map can have up to 64 regions, 48 distinct WAVs, and 12 MiB including WAV headers and padding. The SFZ text can take up to 16 KiB. Optic lists up to 32 maps across the two folders.
- One region per key and velocity. Unsupported opcodes, overlapping layers, directives such as `#include`, compressed audio, and invalid files produce an error rather than a partial instrument. SFZ regions use the Field's sound envelope. Optic derives the initial key from the pitch the released engine API supplies, which includes any bend or glide already in effect. [SFZ reference](https://sfzformat.com/)
