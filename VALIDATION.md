# Midnight94 v0.15 validation

Target **OP-1 Field 1.7.3+0, Open-Field 0.31, base 49, N2**. The release uses the pack files qualified as RC7. Nine match public v0.14. All 16 reproduced byte for byte and take **2,912,411 bytes** on disk.

| Loadout | N2 replay | Resident bytes including base | Free placement bytes |
| --- | --- | ---: | ---: |
| RC7 and base 49 | 17 run, 0 left out, 16 cards | 2,340,580 | 14,436,636 |
| RC7 plus six add-ons and base 49 | 23 run, 0 left out, 22 cards | 3,324,420 | 13,452,796 |
| RC6 and base 49 | 17 run, 0 left out, 16 cards | 2,338,024 | 14,439,192 |

## Changed devices

- **Virus 6.** Shift + red rotates the Filter Env needle through −75°, center and +75° using the effective envelope amount. Releasing Shift restores the regular Drive value. The packed black panel, Slow Colony and all eight sounds passed the host checks. The first-picker and both resonance PCM captures match RC6 byte for byte.
- **Wave 16.** Shift + blue gives Drive after the resonant low-pass on factory and user sources. All 19 supplied WAVs played through the blue picker with a malformed WAV excluded. Position 00, 50 and 99 produced distinct audio on each WAV. The four Blackfin Wave scenes at Drive 00 have matching RC6 PCM fingerprints.
- **Optic 6.** Shift + blue gives Drive to factory Discs and stereo SFZs after Colour, Age, Dust and Bloom. All nine SFZs played across the 52- and 59-file sample folders. The host checked same-name maps in both folders, restart recall and zero file reads from the audio callback.

Wave and Optic's packed first selection matches RC6 audio byte for byte. The desktop suite checked Drive 00, 45 and 99, fine detents, separate sound slots, save recall and startup recall. Drive uses a kept synth value, so the released LFO destinations and native picker values stay available. The Drive 99 stress peaked at **−2.50 dBFS** before the host envelope across six voices. The loudest post-effect tap was **−1.93 dBFS** in the Orbit → Cube → Squash fixture. The four level-matched listening files play 00, 45 and 99 in order. [Drive receipts](validation/drive-receipts.json)

## Resource checks

Optic uses 128 bytes of work memory per voice and requests 24 MiB for two 12 MiB arenas. Wave uses 224 bytes per voice and requests 393,216 bytes for factory data and 737,280 for the 20-file shelf. The RC6 base 49 allocation fixture granted those requests and reused freed blocks through 4,096 grants with eight places live.

At Drive 99, the **Blackfin simulator** peaked at 62,883 cycles on Wave factory banks, 60,512 on Wave WAVs, 37,910 on an Optic Disc and 65,895 on a stereo Optic sample. Each figure measures one voice callback. The packs declare 40,000 cycles and the simulated callbacks stayed below the 80,000-cycle repeated-overrun threshold. Physical timing, the reported Wave switch-off and the intermittent Pong allocation report remain open. [Wave cycles](validation/wave-release.json) · [Optic cycles](validation/optic-blackfin.json)

## Full set and Field checks

The normal and ASan/UBSan desktop suites passed all 16 packs and 64 factory sounds. They include the released callback entry points, knob steps, continuous LFO inputs and packed picker defaults, stereo and mono fixtures, tails and four serial effects chains. The processed level and A/B receipts are under `auditions/`.

Each device's main screen combines its packed picture with host callback events. The Field checklist covers physical boot, MTP folder creation, picker recall, Wave stress and the effects placements. [Field checklist](FIELD-CHECKLIST.md)
