# Changelog

## v1.0.0 — 2026-12-26
- Initial clean-room MIT release of **VitaGX**, a reusable GameCube/Wii `GX` translation library built on [VitaGXM](https://github.com/hypnomalice/VitaGXM).
- **Pre-baked 4-tier MIT shader bank (`35 KB`, embedded):**
  - `vgx_fast` (1–2 TEV stages, 1 color channel, 2 lights, 2 texgens)
  - `vgx_std` (up to 4 TEV stages, 2 color channels, 4 lights, 4 texgens)
  - `vgx_full` (up to 8 TEV stages, 8 lights, swap tables, TEV compare ops)
  - `vgx_ztex` (dedicated `GX_TF_Z8` / `Z16` / `Z24X8` depth-write shader, keeping SGX543 Early-Z/HSR enabled on all normal passes)
- **Complete GameCube/Wii texture codec (`vitagx_tex.h`):**
  - All 11 color formats (`I4`, `I8`, `IA4`, `IA8`, `RGB565`, `RGB5A3`, `RGBA8`, `C4`, `C8`, `C14X2`, `CMPR`) + 3 TLUT formats (`IA8`, `RGB565`, `RGB5A3`) + Z-texture formats (`Z8`, `Z16`, `Z24X8`).
  - Lossless direct `CMPR` → SGX543 `DXT1` transcoder (8× CDRAM savings).
  - LRU GPU texture cache with optional Morton swizzling.
- **Big-endian GX Display List parser & memoizer (`vitagx_dl.h`):**
  - Direct/Index8/Index16 VCD attributes, fixed-point VAT fractional scaling, all 6 GC color formats, primitive triangulation (`QUADS`, `TRIANGLES`, `TRIANGLESTRIP`, `TRIANGLEFAN`, `LINES`, `LINESTRIP`, `POINTS`), and automatic static DL GPU buffer caching.
- **Zero-stall EFB subtarget API (`vgx_begin_subtarget` / `vgx_end_subtarget`):**
  - Renders small offscreen EFB passes (reflections, minimaps, off-stage portraits) directly into cached `VgxmTarget` surfaces keyed by RAM destination pointer without forcing a full-screen `ForceStore`/`ForceLoad`.
- **Optional drop-in `GX*` compatibility header (`vitagx_gx_compat.h`).**
- **Host C11 unit tests (`tests/`) + PS Vita hardware self-test VPK (`examples/01_gx_selftest`, `VGXST0001`).**
