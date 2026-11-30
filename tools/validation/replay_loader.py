#!/usr/bin/env python3
"""Replay the released loader's C++ on exact privately supplied stock records."""
import argparse
import hashlib
import importlib
import json
import re
import struct
import subprocess
import sys
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--sdk", type=Path, required=True)
parser.add_argument("--stock", type=Path, required=True)
parser.add_argument("--packs", type=Path, required=True)
parser.add_argument("--work", type=Path, required=True,
                    help="A private temporary directory outside the release checkout")
parser.add_argument("--safe", action="store_true")
args = parser.parse_args()
sdk, work = args.sdk.resolve(), args.work.resolve()
paths = list(args.packs.resolve().glob("*.pack"))
assert paths, "no pack files"
work.mkdir(parents=True, exist_ok=True)
manifest = json.loads((sdk/"builder/loader.json").read_text())
stock = args.stock.read_bytes()
assert hashlib.sha256(stock).hexdigest() == manifest["stock"]["sha256"]
loader_meta = manifest["loader"]
loader = (sdk/"builder"/loader_meta["file"]).read_bytes()
assert hashlib.sha256(loader).hexdigest() == loader_meta["sha256"]
sys.path.insert(0, str(sdk/"tools"))
parse = importlib.import_module("ldr_dump_records").parse
records = parse(stock)
assert len(records) == manifest["stock"]["records"]
stub = int(loader_meta["stub"], 16)

# Produce a private fixture from the original record order, overlaying the
# released loader's own constant data and zeroed area in simulation only.
with (work/"memory.records").open("wb") as out:
    for record in records:
        n = record["count"]
        addr = record["target"]
        if n and addr:
            start = record["offset"] + 16
            out.write(struct.pack("<4I", addr, n, int(record["fill"]), record["argument"]))
            if not record["fill"]:
                out.write(stock[start:start+n])
    out.write(struct.pack("<4I", stub, len(loader), 0, 0))
    out.write(loader)
    out.write(struct.pack("<4I", 0, 0, 0, 0))

# Use table entries from the exact released binary, identified by the public
# record prefixes and CRCs in the versioned assembler sources.
def unique_blob(needle, where):
    at = where.index(needle)
    assert where.find(needle, at+1) < 0
    return at

tables = {}
for name, filename in [("own_table", "build_l1_base_table.s"),
                       ("text_table", "build_l1_base_text_table.s")]:
    entries = re.findall(r"\.long (0x[0-9a-f]+), (0x[0-9a-f]+), \w+, (0x[0-9a-f]+), (\d+)",
                         (sdk/"module"/filename).read_text(), re.I)
    assert entries
    rows = []
    for kind, site, checksum, last in entries:
        first = int(kind, 16), int(site, 16)
        at = unique_blob(struct.pack("<2I", *first), loader)
        row = struct.unpack_from("<5I", loader, at)
        assert row[3:] == (int(checksum,16), int(last))
        assert stub <= row[2] < stub+len(loader)
        rows.append("{" + ",".join(hex(x) for x in row) + "}")
    tables[name] = rows
record_at = stub + unique_blob(struct.pack("<6I",24,2,0x85000000,1<<24,128,128), loader)

# Only the host firmware/disk seams are rebound. The pack format parser,
# table checks, admission/relocation, precedence and card writes stay upstream.
text = (sdk/"module/build_m4_loader.cpp").read_text()
seams = {
    "LOG":"host_log", "FILE_SIZE":"host_size", "FILE_OPEN":"host_open",
    "FILE_READ":"host_read", "FILE_CLOSE":"host_close", "READ_MODE":'"rb"',
    "ASSERT":"host_assert", "KB_REQUEST":"host_keys", "KB_LINK":"nullptr",
    "KB_LISTENER":"(&listener)", "DIR_OPEN":"host_dir", "DIR_NEXT":"host_next",
    "DIR_CLOSE":"host_end"
}
for name, call in seams.items():
    text, n = re.subn(r"(?m)^#define STOCK_"+name+r" .*$",f"#define STOCK_{name} {call}",text)
    assert n == 1, name
old = "(u32)op1f_loader_record;      // N2"
assert text.count(old) == 1
text = text.replace(old, f"{hex(record_at)}u;      // N2")
(work/"loader_source.cpp").write_text(text)
with (work/"loader_tables.inc").open("w") as out:
    for name, rows in tables.items():
        out.write(f"static const BootPatch {name}_entries[]={{{','.join(rows)}}};\n")
        out.write(f"const BootPatch* {name}(int end) {{ return {name}_entries+(end?{len(rows)}:0); }}\n")

harness = Path(__file__).with_name("loader_replay.cpp")
program = work/"loader-replay"
subprocess.run(["g++","-std=c++17","-O2","-Wno-narrowing","-fpermissive","-fno-strict-aliasing",
                "-w","-I",str(work),str(harness),"-o",str(program)],check=True)
subprocess.run([program,work/"memory.records",args.packs.resolve(),str(int(args.safe))],check=True)
