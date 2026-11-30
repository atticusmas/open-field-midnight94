# Midnight94 release notes

## v0.15

Virus, Optic and Orbit join the set. Wave, Bark, Ampig and Cube receive updates. The nine other packs carry forward from v0.14. The release manual shows each device’s main screen and has new Virus and Orbit descriptions. [Summary since v0.14](RELEASE-NOTES.md) · [Install and rollback](START-HERE.md)

**Wave 17** fixes the blank parameter panel from the Wave 16 trial. It ships the SVG directly, retries unavailable artwork and keeps the readouts available while the panel loads. [Validation](VALIDATION.md#wave-display-repair)

## v0.15 RC7 · Drive and Filter Env

- **Wave 16** and **Optic 6** use Shift + blue for 00–99 Drive. Drive adds increasing saturation to factory sounds and imported banks or samples. A saved sound recalls its own value. Factory starts are clean at 00.
- **Virus 6** displays Filter Env as a signed needle gauge, with the title centered over it. The needle follows the effective envelope amount.
- The landscape manual shows the revised Shift controls. [Install](START-HERE.md) · [Validation](VALIDATION.md)

## v0.15 RC6 · Wave library and Optic folders

- **Virus 5** uses a true black background behind the existing scene.
- **Wave 15** opens a 20-file user shelf and includes sixteen new original WaveEdit banks. The three prior starter WAVs and eight built-in banks are still available.
- **Optic 5** registers a second MTP folder, **Optic Auditions**, beside **Optic Samples**. Both appear in the blue-click picker. The supplied libraries fit in the two folders at the same time, and saved sounds distinguish folders even when SFZ filenames match.
- Pulsar remains deferred. [Install guide](START-HERE.md) · [Wave library](WAVE-BANKS.md) · [Optic SFZ](OPTIC-SFZ.md)

## v0.15 RC5 · Panel and sample library polish

- **Orbit 4** uses a solid black background behind the sculpture and Speed icon.
- **Optic 4** uses the shared native 10-pixel labels and 35-pixel value anchors, with standard baselines on both main and Shift pages. The active name is 8 pixels higher and the disc and pickup sit 6 pixels lower.
- **Virus 4** and **Optic 4** match Wave’s encoder title colours on the main and Shift pages.
- **Wave 14** adds an up arrow for Rise, down for Fall and both for Cycle. The bar's maximum height is 50 pixels plus arrowheads, with a gap below Position.
- **Five additional Optic instruments** ship in their own folders in the same archive as the four previous ones. Install one of the five alongside the previous four, or use all five together as a 59-file set. Pulsar is still deferred. [Install guide](START-HERE.md) · [Optic SFZ](OPTIC-SFZ.md)

## v0.15 RC4 · Final private trial

- **Virus 3** corrects the out-of-range release in **Slow Colony** and keeps the original preset name. At the upper end of Resonance the per-voice filter rings close to self-oscillation. Its value numerals use the same 35-pixel anchors as Ampig.
- **Wave 13** draws a cached five-trace overview from the selected WaveEdit bank alongside the live Position and Twin traces. The ochre motion bar sits on the left and the filter stays on the right.
- **Optic 3** shows the Disc or SFZ name at the top. LFO **Tremolo** takes the former Disc lane and moves the level of the current sound. The blue picker and presets select the source. The eight Discs and four SFZs carry forward.
- **Orbit 3** shows the selected blue Sine, Triangle or Slip icon next to Speed. Its readouts match Ampig, and Shift, Space and FX Off carry forward.
- The trial contains **16 packs** and **64 factory sounds**. Pulsar is deferred. The twelve other RC3 packs carry forward byte for byte. [Install and rollback](START-HERE.md) · [Validation](VALIDATION.md)

## v0.15 RC3 · Field feedback

- **Virus 2** replaces Culture. The title-free dish shows Classic or Stacked in blue to match the click. Classic Spread moves from one oscillator into a detuned blend. Stacked keeps the three-saw detune.
- **Wave 12** shows Fall, Rise or Cycle directly above the ochre amount. All four controls use 00–99. One bank is read per oscillator during changes, with a short output fade. The display draws a lighter waveform trace.
- **Optic 2** makes Bloom open and close a stronger, darker aperture. Shift + ochre controls Dust, Shift + gray controls Flutter, and Shift + red controls Bloom Time. The eight Discs and Bright Rim art carry forward. Concert Harp, Kalimba and Ocarina join Prism Tines as ready-to-copy SFZs.
- **Orbit 2** keeps the three-satellite display without a title. The blue mode label matches the click. Space takes the ensemble from centered to a substantially wider chorus, with a coherent center tap. Bypass uses the Field's FX Off artwork through an on-device reference.
- **Pulsar 3** puts Oscillator, factory samples, Tape Cut and user WAVs in the blue picker. Gray toggles Pulse and Cloud on a sample. Shift + red adjusts Sample Gain on a tape cut, with 50 at unity. Shift + blue scans in Cloud.
- The five revised devices hide their main labels when alternate Shift controls appear. Continuous knobs use about 3% per detent and 1% with Shift across the 17-pack set. Each browser detent moves one row. [Start here](START-HERE.md) · [Validation](VALIDATION.md) · [Field checklist](FIELD-CHECKLIST.md)

## v0.15 RC2 · Optic SFZ

- **Optic 1** brings the eight original Discs and Bright Rim screen to the Open-Field packs. A blue-click browser adds SFZ instruments with preloaded key and velocity regions. The SFZ audio runs through the original Colour, Age, Warp and Bloom stage. Prism Tines is a ready-to-copy six-zone demo.
- **Wave 11 and Pulsar 2** show clean names in their pickers and active-source labels. The stored filenames keep their original extensions.
- The 17-pack trial targets 1.7.3+0 on N2, Open-Field 0.31 and base 49. [Start here](START-HERE.md) · [Optic SFZ](OPTIC-SFZ.md) · [Validation](VALIDATION.md)

## v0.15 RC1 · 29 November 2026

Private test on 1.7.3+0, N2 with Open-Field 0.31 and base 49. Eight synths and eight effects. The previous nine carried packs rebuild byte for byte.

- **Wave 10** keeps the original eight factory banks and can read standard WaveEdit tables from Wave Banks. Blue click opens the browser and commits a selection. Red click or T1 goes back. New Cutoff and Shift Resonance drive a per-voice two-pole filter. Pulse moved to Shift + ochre. Eight refreshed sounds have new names.
- **Ampig 12** reduces high-Drive lift and keeps the six existing mode cards. **Cube 8** restores dry body inside the wet branch at low and moderate settings and adds narrower, wider-spaced resonances in the upper Shape and Morph ranges.
- **Bark 13** uses a velocity-sensitive Spring Steel contact, with two short inharmonic striker modes and the original piano body. Steel Rebound debuts in the factory bank.
- **Pong 10** ships with its original bytes. Base 42's session allocation cap was reproduced. Base 49 reuses freed blocks. The original intermittent report still needs its exact Field log. The four title anchors use the same 10 px height.
- **Orbit 1** starts at Velvet. Speed, Drift, Space and Mix drive three stereo delay taps. Shift controls Depth, Lag and wet Tone. Blue click cycles Sine, Triangle and Slip. Its satellites use audio-state motion and actual incoming knob values.
- **Pulsar 1** ports the approved V4 carrier, pulse timing and three cleared PCM sources. Cloud decouples pitch from scan. Blue click browses and gray click selects a synthesis mode. Native Lift and Drop reaches the current sound's sample. WAV-backed presets remember their file.
- **Culture 1** uses two oscillators in Classic or three detuned saws in Stack, a keyed resonant low-pass into compensated Drive and a second LP/HP Contour stage. The dish uses the actual oscillator, filter envelope and distortion signals. Virus C comparison was unavailable.

Optic remains held for its approved eight-Disc PCM path, Bloom and physical acceptance. The vintage room remains held for a matched Mother comparison. Parked features and partial ports remain outside RC1. [Validation](VALIDATION.md) · [Field checklist](FIELD-CHECKLIST.md)

---

# Release notes

## Midnight94 v0.14

- **Ampig v11** puts each Circuit and Recover choice on a rounded, two-line popup with its own icon. It includes v10’s Field-oriented repair to the corner labels, numbers and cabinet outline. The v11 audio replay matches v10 on bases v38 and v39. [Popup preview](validation/deltas/ampig-v11-popups-preview.png) · [Audio comparison](validation/deltas/ampig-v11-audio.json)
- The full collection targets **Open-Field 0.24/base v42 with loader N2** on OS 1.7.3+0. It contains the same twelve other device files as the refreshed v1.3 bundle. Earlier supported host pairs are 0.20/base v38 and 0.21/base v39. [Validation](VALIDATION.md)
- The seven-page manual includes the current Ampig drawing and keeps the devices in alphabetical order within each section. Installation and rollback stay in the separate guide. [Illustrated manual](docs/OP-1-Field-Quick-Reference-v0.14.pdf) · [Install or roll back](START-HERE.md)

## v1.3 refresh

- **Ampig v9 boot repair.** The original v1.3 package contained Ampig v8. The published M4 boot loader rejected v7 and v8 in replay because an unsigned-division helper was declared as an unresolved import. v9 supplies the helper locally. Its audio output and peak cycle count matched v8 in the Blackfin comparison on both tested bases. The other twelve device files match the original v1.3 bundle byte for byte. [Runtime validation](VALIDATION.md)
- **Reordered illustrated manual.** The manual now lists synths alphabetically, followed by effects alphabetically. The separate Start Here file covers installation, upgrades and recovery. [Current manual](docs/OP-1-Field-Quick-Reference-v0.14.pdf) · [Start Here](START-HERE.md)

## Original v1.3

- **Ampig v8 Meltdown.** Drive reaches about 4.7 dB more gain before the circuit at `99` than in v7. High Sag deepens the wet signal’s drop under load. With both controls at `99`, sustained overload repeatedly trips and restarts the modeled supply. Press Ochre to choose Flow, Fast or Slow recovery. [Ampig audition](START-HERE.md#try-ampig-meltdown)
- **Full collection.** All 13 install files are included. The other 12 match v1.2 byte for byte. Ampig keeps the `ampig` effect ID and `ampig_mode` settings key introduced in v1.2.
- **Updated illustrated manual.** The v1.3 edition covers the current pack versions, Ampig’s Roadie controls, Pong’s Table timing and Syrup’s Freq gauge. [Current manual](docs/OP-1-Field-Quick-Reference-v0.14.pdf)
- The initial SDK and placement checks passed on bases v38 and v39 but missed an unresolved import. The later boot replay reproduced Ampig v8’s rejection on both bases. [Validation](VALIDATION.md)

## v1.2

- **Ampig replaces Sag.** The new file and effect ID are `ampig.pack` and `ampig`. Drive adds stronger saturation to the audio. The Roadie combo cabinet shows input and cone movement, supply sag, grille opening and the wet/dry route. Blue presses select the input circuit and Ochre presses select recovery. Back up `sag.pack` and reselect Ampig for any sounds or effect chains that previously used Sag. [Installation](START-HERE.md)
- **Pong v10** renames Court to **Table** on the blue encoder, its popup and the corresponding LFO destination. The delay timing, repeats, stereo image and saved mode settings carry over. The MS and Sync readouts keep the stock Delay typography and blue inks.
- **Syrup v11** gives the Freq needle, ticks, center dot and endpoints the same light gray as the Res and Drive values. The Freq title stays blue to identify the encoder. Its filter, bottle animation and controls carry over.
- The set still has six synth engines and seven stereo effects. Syrup, Split and Skatter retain their names and filenames. [Device versions](README.md) · [Current manual](docs/OP-1-Field-Quick-Reference-v0.14.pdf)

## v1.1

- Bundles all 13 Midnight94 devices for Open-Field 0.20 and base v38. Preserves the same per-device install filenames, parameter settings, and synth preset identities.
- Standardizes 32 numeric readouts across the set to `00`–`99`, including Fret Position, Mute, and Amp. Specific units, ratios, counts, and meters retain their scales.
- Matches the effects’ encoder turns to the synths at approximately 3% per detent and 1% with Shift. Retains the existing click actions and modulation behavior.
- Revises Bark’s **Felt Room** voicing with softer strike and pickup drive and a lighter Spring mix. The other seven factory sounds stay the same.
- Compresses Organ’s wavetable losslessly and applies the stock FM control colors. The pack falls from 266,206 to 161,898 bytes.
- Stores Pong’s court once, with its own FX Off card, and matches the Court title and value to stock Delay. The pack falls from 1,349,157 to 703,470 bytes.
- Carries SID v8 forward byte for byte. All six synth engines include eight factory presets.

The v1.0 published release is the source and license baseline. The preceding public main snapshot documents the older Open-Field 0.14 host. [v1.0 release](https://github.com/midnightops94/open-field-midnight94/tree/2a5fc6ade1356409d2b7a3db6410314127de4486) · [Previous public main](https://github.com/midnightops94/open-field-midnight94/tree/849eefc5e5dac26acee29cbb3b6a2782e3197c10)
