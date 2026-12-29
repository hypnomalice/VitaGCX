#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Offline VitaGCX specialized shader-bank baker.

Compiles a directory of VitaGCX miss-dumped specialized Cg shaders (`vgcxs_v_*.cg`, `vgcxs_f_*.cg`)
using either local `psp2cgc` or VitaGXM's LAN Shader Baker (`bake_remote.py`), and packs them
into a single ready-to-ship `.gxb` binary shader bank for `vgcx_shadergen_load_bank_file()`.
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def _default_psp2cgc() -> str:
    env_p = os.environ.get("PSP2CGC", "")
    if env_p:
        return env_p
    host_tools = os.environ.get("VITA_HOST_TOOLS", "")
    if host_tools:
        for name in ("psp2cgc.exe", "psp2cgc"):
            cand = Path(host_tools) / name
            if cand.exists():
                return str(cand)
    return shutil.which("psp2cgc") or shutil.which("psp2cgc.exe") or "psp2cgc"


DEFAULT_PSP2CGC = Path(_default_psp2cgc())
DEFAULT_PACKER  = Path(os.environ.get("VGXM_PACK_BANK", str(ROOT.parent / "VitaGXM" / "tools" / "vgxm_pack_bank.py")))
DEFAULT_REMOTE  = Path(os.environ.get("VGXM_BAKE_REMOTE", str(ROOT.parent / "VitaGXM" / "tools" / "bake_remote.py")))


def detect_profile(name: str) -> str:
    low = name.lower()
    if low.startswith("vgcxs_v_") or low.endswith("_v.cg"):
        return "sce_vp_psp2"
    if low.startswith("vgcxs_f_") or low.endswith("_f.cg"):
        return "sce_fp_psp2"
    raise ValueError(f"Cannot determine shader stage from filename: {name}")


def main() -> int:
    ap = argparse.ArgumentParser(description="Bake VitaGCX specialized .cg shaders into a .gxb shader bank.")
    ap.add_argument("--in", dest="in_dir", required=True, help="Input directory containing vgcxs_v_*.cg / vgcxs_f_*.cg")
    ap.add_argument("--out", dest="out_gxb", required=True, help="Output .gxb bank file path")
    ap.add_argument("--work", dest="work_dir", default="", help="Optional intermediate .gxp output directory")
    ap.add_argument("--psp2cgc", default=str(DEFAULT_PSP2CGC), help="Path to psp2cgc executable")
    ap.add_argument("--host", default="", help="Optional Vita LAN IP running VitaGXM Shader Baker (port 9099)")
    ap.add_argument("--packer", default=str(DEFAULT_PACKER), help="Path to vgxm_pack_bank.py")
    args = ap.parse_args()

    in_dir = Path(args.in_dir)
    out_gxb = Path(args.out_gxb)
    work_dir = Path(args.work_dir) if args.work_dir else (out_gxb.parent / "_vgcx_gxp_tmp")
    work_dir.mkdir(parents=True, exist_ok=True)

    cg_files = sorted(in_dir.glob("*.cg"))
    if not cg_files:
        print(f"ERROR: No .cg files found in {in_dir}", file=sys.stderr)
        return 1

    gxp_files = []
    if args.host:
        cmd = [sys.executable, str(DEFAULT_REMOTE), "--host", args.host, "--out", str(work_dir),
               *[str(p) for p in cg_files]]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.stdout.strip():
            print(r.stdout.strip())
        if r.returncode != 0:
            print(r.stderr, file=sys.stderr)
            return r.returncode
        gxp_files = [str(work_dir / (p.stem + ".gxp")) for p in cg_files]
    else:
        psp2cgc = Path(args.psp2cgc)
        if not psp2cgc.exists():
            print(f"ERROR: psp2cgc not found at {psp2cgc} (pass --psp2cgc or --host)", file=sys.stderr)
            return 1
        for cg in cg_files:
            profile = detect_profile(cg.name)
            gxp = work_dir / (cg.stem + ".gxp")
            r = subprocess.run([str(psp2cgc), "-profile", profile, "-O3", "-o", str(gxp), str(cg)],
                               capture_output=True, text=True)
            if r.returncode != 0:
                print(f"FAILED compiling {cg.name}:\n{r.stderr}", file=sys.stderr)
                return r.returncode
            gxp_files.append(str(gxp))

    r = subprocess.run([sys.executable, str(args.packer), str(out_gxb), *gxp_files],
                       capture_output=True, text=True)
    if r.stdout.strip():
        print(r.stdout.strip())
    if r.returncode != 0:
        print(r.stderr, file=sys.stderr)
        return r.returncode

    print(f"Baked {len(gxp_files)} specialized VitaGCX shaders -> {out_gxb}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
