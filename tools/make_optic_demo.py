#!/usr/bin/env python3
"""Synthesize and prepare the original six-zone Prism Tines Optic demo."""

import argparse
import math
from pathlib import Path
import struct
import tempfile
import wave

from prepare_optic_sfz import prepare


def pluck(path, note, hard):
    rate = 44100
    frequency = 440 * 2 ** ((note - 69) / 12)
    tau = math.tau
    out = bytearray()
    for n in range(int(1.4 * rate)):
        t = n / rate
        attack = min(1.0, t * 900)
        tail = min(1.0, (1.4 - t) * 17)
        phase = tau * frequency * t
        body = math.sin(phase) * (.55 if hard else .51) * math.exp(-t * 2.35)
        reed = math.sin(phase * 2.002) * (.17 if hard else .11) * math.exp(-t * 4.1)
        ring = (.15 if hard else .047) * math.exp(-t * (8.3 if hard else 11))
        hammer = .074 * math.sin(tau * (1385 + 9 * note) * t) * math.exp(-t * 54) * hard
        left = body + reed + ring * math.sin(phase * 3.421) + hammer
        right = body + reed + ring * math.sin(phase * 3.433 + .46) + hammer * .72
        out.extend(struct.pack("<hh", int(29400 * attack * tail * left), int(29400 * attack * tail * right)))
    with wave.open(str(path), "wb") as wav:
        wav.setparams((2, 2, rate, 0, "NONE", "not compressed"))
        wav.writeframes(out)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        (root / "Tine WAVs").mkdir()
        lines = ["<control> default_path=Tine WAVs/", "<global> loop_mode=no_loop"]
        for hard in (False, True):
            lines.append(f"<group> lovel={82 if hard else 1} hivel={127 if hard else 81}")
            for root_note, low, high, note in ((48, 0, 54, "C3"), (60, 55, 66, "C4"), (72, 67, 127, "C5")):
                name = f"{'Firm' if hard else 'Soft'} {note}.wav"
                pluck(root / "Tine WAVs" / name, root_note, hard)
                lines.append(f'<region> sample="{name}" lokey={low} hikey={high} pitch_keycenter={note}')
        file = root / "Prism Tines.sfz"
        file.write_text("\n".join(lines) + "\n")
        print(prepare(file, args.out))


if __name__ == "__main__":
    main()
