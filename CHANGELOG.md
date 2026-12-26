# Changelog

## v1.1.0 — 2026-12-26
- **Specialized TEV Shader-Bank Codegen (`include/vitagcx/vitagcx_shadergen.h`, `src/vgcx_shadergen.c`):**
  - Canonical `(VgcxVertKey, VgcxFragKey)` extraction and deterministic 64-bit FNV-1a hashing (`vgcxs_v_<hash16>` / `vgcxs_f_<hash16>`).
  - Pure-MIT branch-free PS Vita Cg emitter: exact active lights, identity-matrix TexGen bypass, simplified `PASSCLR`/`REPLACE`/`MODULATE` TEV expressions, inline channel swizzles, and **zero `discard` instructions for opaque materials** (unlocking full SGX543 TBDR Early-Z / HSR).
  - Pre-baked `.gxb` specialized bank loading (`vgcx_shadergen_load_bank_file` / `vgcx_shadergen_load_bank_mem`) with seamless ubershader fallback on cache miss.
  - Automatic missed-key `.cg` recording (`vgcx_shadergen_enable_miss_dump`) + optional runtime Cg compilation (`vgcx_shadergen_enable_runtime_cg`).
  - Offline 1-command baker tool (`tools/vgcx_bake_bank.py`, supporting local `psp2cgc` or VitaGXM's LAN Shader Baker `bake_remote.py`).
  - Added host codegen unit test (`tests/test_vgcx_shadergen.c`) verified through real `psp2cgc -O3`.

## v1.0.0 — 2026-12-26
- Initial clean-room MIT release of **VitaGCX**, a reusable GameCube/Wii `GX` translation library built on [VitaGXM](https://github.com/hypnomalice/VitaGXM).
- **Pre-baked 4-tier MIT shader bank (`35 KB`, embedded):**
  - `vgcx_fast` (1–2 TEV stages, 1 color channel, 2 lights, 2 texgens)
  - `vgcx_std` (up to 4 TEV stages, 2 color channels, 4 lights, 4 texgens)
  - `vgcx_full` (up to 8 TEV stages, 8 lights, swap tables, TEV compare ops)
  - `vgcx_ztex` (dedicated `GX_TF_Z8` / `Z16` / `Z24X8` depth-write shader, keeping SGX543 Early-Z/HSR enabled on all normal passes)
- **Complete GameCube/Wii texture codec (`vitagcx_tex.h`):**
  - All 11 color formats (`I4`, `I8`, `IA4`, `IA8`, `RGB565`, `RGB5A3`, `RGBA8`, `C4`, `C8`, `C14X2`, `CMPR`) + 3 TLUT formats (`IA8`, `RGB565`, `RGB5A3`) + Z-texture formats (`Z8`, `Z16`, `Z24X8`).
  - Lossless direct `CMPR` → SGX543 `DXT1` transcoder (8× CDRAM savings).
  - LRU GPU texture cache with optional Morton swizzling.
- **Big-endian GX Display List parser & memoizer (`vitagcx_dl.h`):**
  - Direct/Index8/Index16 VCD attributes, fixed-point VAT fractional scaling, all 6 GC color formats, primitive triangulation (`QUADS`, `TRIANGLES`, `TRIANGLESTRIP`, `TRIANGLEFAN`, `LINES`, `LINESTRIP`, `POINTS`), and automatic static DL GPU buffer caching.
- **Zero-stall EFB subtarget API (`vgcx_begin_subtarget` / `vgcx_end_subtarget`):**
  - Renders small offscreen EFB passes (reflections, minimaps, off-stage portraits) directly into cached `VgxmTarget` surfaces keyed by RAM destination pointer without forcing a full-screen `ForceStore`/`ForceLoad`.
- **Optional drop-in `GX*` compatibility header (`vitagcx_gx_compat.h`).**
- **Host C11 unit tests (`tests/`) + PS Vita hardware self-test VPK (`examples/01_gx_selftest`, `VGCXS0001`).**
