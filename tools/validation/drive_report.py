#!/usr/bin/env python3
"""Measure matching Drive takes and exercise a serial effects chain."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

import numpy as np


SCALE = 2 ** 31
RATE = 44100
SETTINGS = ("00", "45", "99")


def read(path):
    return np.fromfile(path, dtype="<i4").reshape(-1, 2) / SCALE


def db(linear):
    return round(float(20 * np.log10(max(linear, 1e-9))), 2)


def rms(sound):
    return np.sqrt(np.mean(sound ** 2))


def levels(sound):
    peak = np.max(np.abs(sound))
    assert 0 < peak < .9999
    return dict(peak_dbfs=db(peak), rms_dbfs=db(rms(sound)),
                mono_rms_dbfs=db(rms(sound.mean(axis=1))))


def listening_file(path, takes, match):
    target = min(10 ** (-21 / 20), .88 / max(np.max(np.abs(s)) / r for s, r in zip(takes, match)))
    pieces = []
    fade = np.linspace(0., 1., 256)[:, None]
    for sound, gain in zip(takes, match):
        sound = sound * (target / gain)
        sound[:len(fade)] *= fade
        sound[-len(fade):] *= fade[::-1]
        if pieces:
            pieces.append(np.zeros((6615, 2)))
        pieces.append(sound)
    samples = np.round(np.concatenate(pieces) * SCALE).astype("<i4")
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "s32le", "-ar", str(RATE),
                    "-ac", "2", "-i", "-", "-c:a", "flac", "-sample_fmt", "s16", path],
                   input=samples.tobytes(), check=True)


def chain(host, metadata, source, scratch):
    taps = []
    for i, (effect, slot) in enumerate((("orbit", 32), ("cube", 33), ("squash", 16))):
        row = metadata[effect]
        prefix = scratch / str(i)
        shutil.copyfile(source, prefix.with_suffix(".in"))
        values = [p[3] for p in row["params"]] + [0] * 4
        subprocess.run([host / row["program"], "chain", prefix, scratch, str(row["bytes_per_instance"]),
                        "1", str(slot), *map(str, values)], check=True)
        source = prefix.with_suffix(".out")
        taps.append(dict(effect=effect, placement=slot, **levels(read(source))))
    return taps


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", type=Path, required=True)
    parser.add_argument("--previous", type=Path, required=True, help="RC6 host receipts")
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    clips = args.out / "drive-auditions"
    clips.mkdir(parents=True, exist_ok=True)
    metadata = json.loads((args.host / "results.json").read_text())
    report = dict(sample_rate=RATE, method="Desktop callbacks at packed starts. Fixed note matches "
                  "the RMS from sample 768 to 11000 of each take. The FLACs play 00, 45 and 99 in order. "
                  "Six-voice stresses report the sum before the host envelope. Chain taps are serial "
                  "host calls using packed picker values.", identical_rc6_captures={}, drive={})
    for engine in ("wave", "optic", "virus"):
        names = ("default.pcm", "resonance-21463.pcm", "resonance-32767.pcm") if engine == "virus" else ("default.pcm",)
        for name in names:
            current = (args.host / engine / name).read_bytes()
            assert current == (args.previous / engine / name).read_bytes(), (engine, name)
            report["identical_rc6_captures"][f"{engine}/{name}"] = hashlib.sha256(current).hexdigest()

    for engine in ("wave", "optic"):
        folder = args.host / engine
        log = (folder / "audio.log").read_text()
        cases = {}
        for source in ("factory", "user"):
            tones = [read(folder / f"drive-{source}-{value}.pcm") for value in SETTINGS]
            matched = [t[768:11000] for t in tones]
            match = [rms(t) for t in matched]
            rows = {}
            for value, tone, excerpt, amount in zip(SETTINGS, tones, matched, match):
                rows[value] = levels(tone)
                if value != "00":
                    difference = db(rms(excerpt / amount - matched[0] / match[0]))
                    assert difference > -30, (engine, source, value, difference)
                    rows[value]["rms_matched_difference_db"] = difference
                    stress = re.search(rf"Drive {value} six-voice {source} stress\n"
                                       r"SYNTH .*?sumPeakQ31=(\d+) .*?rail_samples=(\d+)", log)
                    peak, rails = map(int, stress.groups())
                    assert not rails and 0 < peak < SCALE
                    rows[value]["six_voice_peak_dbfs"] = db(peak / SCALE)
                    rows[value]["six_voice_rail_samples"] = rails
            if engine == "optic" and source == "user":
                assert all(rms(t[:, 0] - t[:, 1]) > .001 for t in matched)
            listening_file(clips / f"{engine}-{source}-drive-00-45-99.flac", tones, match)
            with TemporaryDirectory() as scratch:
                taps = chain(args.host, metadata, folder / f"drive-{source}-chord-99.pcm", Path(scratch))
            cases[source] = dict(levels=rows, chain_at_99=taps)
        report["drive"][engine] = cases
    (args.out / "drive-receipts.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
