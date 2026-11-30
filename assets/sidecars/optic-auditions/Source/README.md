# Source and build notes

The audition set uses the source archives, SHA-256 hashes and exact root notes in `../manifest.json`. The full CC0 texts are under `../Licenses`.

| Instrument | Source credit |
| --- | --- |
| Finger Bass YR | Andrea Biasior, recorded from a Yamaha RBX bass. [FreePats](https://freepats.zenvoid.org/ElectricGuitar/clean-electric-bass.html) |
| Tubular Bells | Versilian Community Sample Library recordings. The small map uses the FreePats edit assembled by Roberto. [FreePats](https://freepats.zenvoid.org/ChromaticPercussion/tubular-bells.html) |
| Hohner Accordion | Jeff Stauffer recorded the Hohner. Piotr Barz brought it to FreePats and michael02022 processed the recordings and made the map. [FreePats](https://freepats.zenvoid.org/Organ/accordion.html) |
| FSBS Jazz Guitar | FreePats FSBS Clean Electric Guitar #2, small bridge-pickup jazz version. [FreePats](https://freepats.zenvoid.org/ElectricGuitar/clean-electric-guitar.html) |
| Ergo Bowed | Karoryfer Samples, Ergo EUB v1.001. [Karoryfer](https://shop.karoryfer.com/pages/free-ergo-eub) |

Tubular Bells keeps all ten zones from the small map. The other maps select eleven original sample roots. Neighboring key ranges meet at the midpoint when a root is dropped. Accordion release-trigger samples are left out, and the selected tuning offsets are baked into WAV playback rates while keeping the source frame positions and loop points. Jazz Guitar keeps the original loop points for its retained zones. Ergo uses the middle-velocity first takes. The Field sound envelope shapes all five maps.

Use Python 3.12, FFmpeg 7.1.5 and 7-Zip. Download the archive URLs and name the local files as recorded in the manifest. Inside your input directory, extract the `.7z` archives into `finger-bass`, `tubular-bells-verified`, `accordion` and `jazz-guitar-verified` respectively. Keep `ergo.zip` alongside them. Run the included preparer on a new output folder.

```sh
python3 prepare_auditions.py --inputs "$AUDITION_INPUTS" --out "$AUDITION_OUTPUT"
python3 audit_auditions.py --rc4 "$RELEASE_SOURCE" --sdk "$SDK49" --field-zip "$RC4_FIELD_ZIP" --prepared "$AUDITION_OUTPUT" --work "$AUDITION_TEST"
```

The reproducibility check regenerated identical files and manifest. The initial test used RC4 source `3eafcd89524b442c084ee421a168e935168bc068`. The RC5 run uses the current editable source and the same Open-Field SDK `7470afbcd4f92d82f35278812d1f2b0b89c2a581`. It exercises the actual native callback sources on the desktop with ASan and UBSan. It loads all 59 files as one library and tests each new instrument alongside the original four, at 63 or 64 files. Every source root played and recalled successfully. Listening examples use three notes per map, with short audition fades and a 12 dB playback lift.
