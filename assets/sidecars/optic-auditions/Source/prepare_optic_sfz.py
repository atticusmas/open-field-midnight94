#!/usr/bin/env python3
"""Prepare an SFZ instrument and its relative PCM16 WAVs for Optic on OP-1 Field."""

import argparse
import hashlib
from pathlib import Path, PureWindowsPath
import re
import struct
import tempfile


MAX_MAP = 16384
MAX_WAV = 2 * 1024 * 1024
MAX_BANK = 12 * 1024 * 1024
MAX_REGIONS = 64
MAX_SAMPLES = 48
SECTIONS = {"control", "global", "master", "group", "region"}
KEYS = {"sample", "key", "lokey", "hikey", "pitch_keycenter", "lovel", "hivel", "offset", "end",
        "loop_mode", "loop_start", "loop_end"}
LOOPS = {"no_loop", "one_shot", "loop_continuous", "loop_sustain"}
HEADER = re.compile(r"<([A-Za-z_][A-Za-z_0-9]*)>")
SETTING = re.compile(r"([A-Za-z_][A-Za-z_0-9]*)[ \t]*=[ \t]*")
VALUE_END = re.compile(r"(?=[ \t]+[A-Za-z_][A-Za-z_0-9]*[ \t]*=|[\r\n<]|//|\Z)")
SPACE = re.compile(r"\s*")
NOTE = re.compile(r"([a-g])([#b]?)(-?\d)", re.IGNORECASE)


def events(text):
    at = 0
    while True:
        at = SPACE.match(text, at).end()
        if at == len(text):
            return
        if text.startswith("//", at):
            newline = text.find("\n", at)
            at = newline + 1 if newline >= 0 else len(text)
            continue
        if result := HEADER.match(text, at):
            yield "section", result[1].lower()
            at = result.end()
            continue
        result = SETTING.match(text, at)
        if not result:
            number = text.count("\n", 0, at) + 1
            raise ValueError(f"unrecognized SFZ syntax on line {number}")
        at = result.end()
        if text.startswith('"', at):
            closing = text.find('"', at + 1)
            if closing < 0 or "\n" in text[at:closing]:
                raise ValueError(f"unclosed quote for {result[1]}")
            value, at = text[at + 1:closing], closing + 1
        else:
            end = VALUE_END.search(text, at).start()
            value, at = text[at:end].rstrip(), end
        if not value:
            raise ValueError(f"missing value for {result[1]}")
        yield result[1].lower(), value


def parse(text):
    tag = None
    default_path = ""
    sections = {k: {} for k in SECTIONS}
    regions = []
    parent = {"master": "global", "group": "master", "region": "group"}
    for key, value in events(text):
        if key == "section":
            if tag == "region":
                regions.append(sections[tag])
            tag = value
            if tag not in SECTIONS:
                raise ValueError(f"unsupported section <{tag}>")
            if tag in parent:
                sections[tag] = dict(sections[parent[tag]])
        elif tag == "control" and key == "default_path":
            default_path = value
        elif tag and tag != "control" and key in KEYS:
            item = sections[tag]
            if key == "key":
                item.update(lokey=value, hikey=value, pitch_keycenter=value)
            else:
                item[key] = value
            if tag == "global":
                sections["master"] = dict(item)
                sections["group"] = dict(item)
            elif tag == "master":
                sections["group"] = dict(item)
        else:
            raise ValueError(f"Optic does not support {key}")
    if tag == "region":
        regions.append(sections[tag])
    if not 1 <= len(regions) <= MAX_REGIONS:
        raise ValueError("Optic needs one to 64 regions")
    return default_path, regions


def integer(raw, label, high):
    if not re.fullmatch(r"[0-9]{1,9}", raw) or int(raw) > high:
        raise ValueError(f"invalid {label} {raw!r}")
    return int(raw)


def midi(raw):
    if match := NOTE.fullmatch(raw):
        pitch = {"c": 0, "d": 2, "e": 4, "f": 5, "g": 7, "a": 9, "b": 11}[match[1].lower()]
        result = (int(match[3]) + 1) * 12 + pitch + {"b": -1, "": 0, "#": 1}[match[2].lower()]
        return integer(str(result), "MIDI key", 127)
    return integer(raw, "MIDI key", 127)


def relative(base, raw, root):
    if raw.startswith(("/", "\\")) or PureWindowsPath(raw).drive:
        raise ValueError(f"use a relative path inside the source folder for {raw!r}")
    path = (base / raw.replace("\\", "/")).resolve()
    if not path.is_relative_to(root):
        raise ValueError(f"sample path leaves the source folder: {raw!r}")
    return path


def pcm16(path):
    if path.suffix.lower() != ".wav" or not path.is_file():
        raise ValueError(f"missing WAV {path.name!r}")
    if path.stat().st_size > MAX_WAV:
        raise ValueError(f"{path.name!r} exceeds 2 MiB")
    raw = path.read_bytes()
    if len(raw) < 12 or raw[:4] != b"RIFF" or raw[8:12] != b"WAVE":
        raise ValueError(f"invalid WAV {path.name!r}")
    end = 8 + struct.unpack_from("<I", raw, 4)[0]
    pos, info, data = 12, None, None
    while pos + 8 <= end <= len(raw):
        tag, size = struct.unpack_from("<4sI", raw, pos)
        pos += 8
        after = pos + size + (size & 1)
        if after > end:
            break
        if tag == b"fmt ":
            if size < 16 or info is not None:
                break
            info = struct.unpack_from("<HHIIHH", raw, pos)
        if tag == b"data":
            if data is not None:
                break
            data = size
        pos = after
    if not info or not data or pos != end:
        raise ValueError(f"invalid WAV chunks in {path.name!r}")
    kind, channels, rate, byte_rate, align, bits = info
    if (kind != 1 or channels not in (1, 2) or not 8000 <= rate <= 96000 or bits != 16
            or align != channels * 2 or byte_rate != rate * align or data % align):
        raise ValueError(f"use mono or stereo PCM16 WAV at 8–96 kHz for {path.name!r}")
    return raw, data // align


def clean(name, max_length):
    ascii_name = re.sub(r"[^A-Za-z0-9 -]+", "-", name).strip(" -")
    return ascii_name[:max_length].rstrip(" -") or "Optic"[:max_length]


def prepare(source, output, source_root=None):
    if source.is_dir():
        folder = source.resolve()
        maps = sorted(p for p in folder.rglob("*") if p.is_file() and p.suffix.lower() == ".sfz")
        if len(maps) != 1:
            raise ValueError("choose a single SFZ file when a folder has zero or several maps")
        source = maps[0]
        source_root = source_root or folder
    source = source.resolve()
    if source.suffix.lower() != ".sfz" or not source.is_file():
        raise ValueError("choose an SFZ file or its folder")
    root = Path(source_root or source.parent).resolve()
    if not source.is_relative_to(root):
        raise ValueError("the SFZ file needs to be inside --root")
    if source.stat().st_size > 1024 * 1024:
        raise ValueError("input SFZ is over 1 MiB")
    if output.exists():
        raise ValueError("choose a new output folder")
    default, regions = parse(source.read_text(encoding="utf-8-sig"))
    directory = relative(source.parent, default, root)
    lines, placed, file_checks = [], {}, {}
    covered = set()
    total = 0
    for index, track in enumerate(regions, 1):
        low, high, key = (midi(track.get(name, start)) for name, start in
                          [("lokey", "0"), ("hikey", "127"), ("pitch_keycenter", "60")])
        soft, hard = (integer(track.get(name, start), name, 127) for name, start in [("lovel", "1"), ("hivel", "127")])
        if low > high or soft > hard:
            raise ValueError(f"region {index} has an inverted range")
        notes = {n * 128 + v for n in range(low, high + 1) for v in range(soft, hard + 1)}
        if covered.intersection(notes):
            raise ValueError(f"region {index} overlaps another key and velocity range")
        covered.update(notes)
        if "sample" not in track:
            raise ValueError(f"region {index} needs a sample")
        wav = relative(directory, track["sample"], root)
        if wav not in file_checks:
            raw, frames = pcm16(wav)
            digest = hashlib.sha256(raw).hexdigest()
            if digest not in placed:
                placed[digest] = (f"{clean(wav.stem, 23)}-{digest[:10]}.wav", raw)
                total += (len(raw) + 3) & ~3
                if total > MAX_BANK or len(placed) > MAX_SAMPLES:
                    raise ValueError("Optic allows 12 MiB and 48 WAVs per instrument")
            file_checks[wav] = placed[digest][0], frames
        sample, frames = file_checks[wav]
        start = integer(track.get("offset", "0"), "offset", frames - 1)
        end = integer(track.get("end", str(frames - 1)), "end", frames - 1)
        if end < start:
            raise ValueError(f"region {index} ends before its offset")
        loop = track.get("loop_mode", "no_loop").lower()
        if loop not in LOOPS:
            raise ValueError(f"unsupported loop mode {loop!r}")
        line = (f'<region> sample="{sample}" lokey={low} hikey={high} pitch_keycenter={key} '
                f'lovel={soft} hivel={hard} offset={start} end={end} loop_mode={loop}')
        if loop in {"loop_continuous", "loop_sustain"}:
            a = integer(track.get("loop_start", str(start)), "loop start", end)
            b = integer(track.get("loop_end", str(end)), "loop end", end)
            if a < start or b - a < 7:
                raise ValueError(f"region {index} needs a loop of at least eight samples inside its bounds")
            line += f" loop_start={a} loop_end={b}"
        lines.append(line)
    flat_map = ("\n".join(lines) + "\n").encode()
    if len(flat_map) > MAX_MAP:
        raise ValueError("the prepared map exceeds 16 KiB")
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as temporary:
        stage = Path(temporary) / "instrument"
        stage.mkdir()
        (stage / (clean(source.stem, 35) + ".sfz")).write_bytes(flat_map)
        for name, content in placed.values():
            (stage / name).write_bytes(content)
        if output.exists():
            raise ValueError("the output folder was created during preparation")
        stage.rename(output)
    return len(lines), len(placed), total


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="SFZ file or a folder containing one SFZ")
    parser.add_argument("output", type=Path, help="new folder for the flat copy-ready files")
    parser.add_argument("--root", type=Path, help="source tree containing the SFZ and its referenced samples")
    args = parser.parse_args()
    try:
        regions, samples, size = prepare(args.source, args.output, args.root)
    except (ValueError, OSError) as error:
        parser.exit(2, f"Optic SFZ: {error}\n")
    print(f"Prepared {regions} regions and {samples} WAVs ({size:,} bytes) in {args.output}")
    print("Copy the files inside that folder directly into Optic Samples in Field Disk mode.")


if __name__ == "__main__":
    main()
