#!/usr/bin/env python3
"""Stage a new Midnight94 pack against the released Open-Field SDK."""
import argparse
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("device", choices=("orbit", "virus", "optic"))
parser.add_argument("--sdk", required=True, type=Path)
parser.add_argument("--out", required=True, type=Path)
parser.add_argument("--objects", type=Path, help="Retain target assembly and objects in this directory")
args = parser.parse_args()
sdk, output = args.sdk.resolve(), args.out.resolve()
output.parent.mkdir(parents=True, exist_ok=True)
project = root / "src" / args.device / "source"

with tempfile.TemporaryDirectory() as scratch:
    stage = Path(scratch)
    for item in ("tools", "profiles", "module", "linker", "open-xy"):
        (stage / item).symlink_to(sdk / item)
    dest = stage / "examples" / args.device
    shutil.copytree(project, dest)
    if args.device == "orbit":
        compose = runpy.run_path(str(root / "src/ampig/stock_fx_off.py"))["compose"]
        fallback = runpy.run_path(str(root / "src/pong/source/standalone_fx_off.py"))["FALLBACK"]
        scene = (dest / "orbit.svg").read_bytes()
        (dest / "orbit_stock.svg.make").write_bytes(compose(scene))
        (dest / "orbit.svg").write_bytes(scene.replace(b"</svg>", fallback + b"\n</svg>"))
    (stage / "common").symlink_to(root / "src" / "common")
    recipe = f"examples/{args.device}/recipe.json"
    tool = [sys.executable, "-I", "tools/pack_build.py"]
    for step in ("card", "pictures"):
        subprocess.run([*tool, step, "--recipe", recipe, "--out",
                        f"examples/{args.device}/{step}.s"], cwd=stage, check=True)
    objects = args.objects.resolve() if args.objects else stage / "objects"
    objects.mkdir(parents=True, exist_ok=True)
    subprocess.run([*tool, "build3", "--recipe", recipe,
                    "--profile", "profiles/op1f-1.7.3.json", "--build-dir", objects,
                    "--out", output], cwd=stage, check=True)
    subprocess.run([*tool, "check", "--pack", output], cwd=stage, check=True)
