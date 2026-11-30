#!/usr/bin/env python3
"""Prepare GNU GDB 10.2's Blackfin simulator for the Wave render fixture."""

import argparse
from pathlib import Path


def replace_once(file, old, new):
    text = file.read_text()
    if text.count(old) != 1:
        raise ValueError(f"Expected one original match in {file}")
    file.write_text(text.replace(old, new))


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("gdb_10_2_tree", type=Path)
args = parser.parse_args()
sim = args.gdb_10_2_tree / "sim/bfin"
replace_once(sim / "linux-targ-map.h", '{ "SIGSTKSZ", SIGSTKSZ, TARGET_LINUX_SIGSTKSZ }',
             '{ "SIGSTKSZ", TARGET_LINUX_SIGSTKSZ, TARGET_LINUX_SIGSTKSZ }')
decode = "    decode_dsp32mult_0 (cpu, iw0, iw1);"
replace_once(sim / "bfin-sim.c", decode, """    {
      /* The BF707 render uses the full signed product into R1:R0.
         Account for one instruction in this model; DDR and interrupt
         timing are outside the simulation. */
      if (iw0 == 0xc279 && (iw1 & 0xffc0) == 0x2000)
        {
          bs64 p = (bs64)(bs32)DREG((iw1 >> 3) & 7) * (bs32)DREG(iw1 & 7);
          PROFILE_COUNT_INSN (cpu, pc, BFIN_INSN_dsp32mult);
          TRACE_INSN (cpu, "64-bit signed product into R1:R0;");
          SET_DREG (0, (bu32)p);
          SET_DREG (1, (bu32)((bu64)p >> 32));
        }
      else
        decode_dsp32mult_0 (cpu, iw0, iw1);
    }""")
