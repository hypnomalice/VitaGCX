# VitaGX

**Clean-room MIT-licensed GameCube / Wii `GX` translation library for PlayStation Vita, built on [VitaGXM](https://github.com/hypnomalice/VitaGXM).**

VitaGX provides a reusable, zero-runtime-compiler-required `GX` → `VitaGXM` layer so GameCube and Wii decompilations, static recompilations, and homebrew ports can share one battle-tested SGX543 backend instead of maintaining separate per-game renderers.

## Highlights

- **Pure C11, MIT-licensed, zero external runtime dependencies** beyond `VitaGXM`.
- **Zero runtime shader compilation stutter:** Ships an embedded **35 KB precompiled `.gxb` shader bank** covering 4 automatic tiers:
  - **Fast (`vgx_fast`):** 1–2 TEV stages, 1 color channel, 2 lights, 2 texgens — minimal SGX543 register pressure for 60 FPS gameplay and UI.
  - **Standard (`vgx_std`):** Up to 4 TEV stages, 2 color channels, 4 lights (diffuse/spot/specular), 4 texgens.
  - **Full (`vgx_full`):** Up to 8 TEV stages, 8 lights, TEV channel swap tables, TEV compare ops.
  - **Dedicated Z-Texture (`vgx_ztex`):** Isolated `: DEPTH` fragment shader for `VGX_TF_Z8`, `VGX_TF_Z16`, and `VGX_TF_Z24X8` (`VGX_ZT_REPLACE` / `VGX_ZT_ADD`), preserving 100% SGX543 Early-Z / HSR on all regular draws.
- **Specialized TEV Shader-Bank Codegen (`vitagx_shadergen.h` + `tools/vgx_bake_bank.py`):**
  - Records canonical `(VgxVertKey, VgxFragKey)` misses to `.cg` (`vgx_shadergen_enable_miss_dump()`), bakes them offline into a game-specific `.gxb` bank (`python tools/vgx_bake_bank.py --in missed_cg --out game_shaders.gxb`), and loads them at startup (`vgx_shadergen_load_bank_file("app0:game_shaders.gxb")`).
  - Emits branch-free, unrolled Cg with **zero `discard` on opaque materials** (unlocking full SGX543 TBDR Early-Z / HSR), falling back seamlessly to the embedded 35 KB ubershader bank on any unbaked key — or compiling on-device via `vgx_shadergen_enable_runtime_cg()` when VitaGXM runtime Cg is enabled.
- **Complete GC/Wii texture & TLUT codec (`vitagx_tex.h`):**
  - Decodes all 11 GameCube/Wii texture formats (`I4`, `I8`, `IA4`, `IA8`, `RGB565`, `RGB5A3`, `RGBA8`, `C4`, `C8`, `C14X2`, `CMPR`), all 3 TLUT formats (`IA8`, `RGB565`, `RGB5A3`), and Z-textures.
  - **Lossless direct `CMPR` → SGX543 `DXT1` transcoder** (8× CDRAM savings over RGBA8 expansion).
  - LRU GPU texture cache with optional Morton swizzling.
- **Big-endian GX Display List parser & GPU memoizer (`vitagx_dl.h`):**
  - Parses GX FIFO primitives (`0x80`–`0xB8`), VCD `DIRECT`/`INDEX8`/`INDEX16` attributes, fixed-point VAT fractional shifts, all 6 GC color formats, and caches static single-primitive display lists in CDRAM VBO/IBOs.
- **Zero-stall EFB subtarget captures:** `vgx_begin_subtarget()` / `vgx_end_subtarget()` route small EFB passes (reflections, minimaps, off-stage portraits) into cached `VgxmTarget` surfaces keyed by RAM destination pointer without splitting the full `960×544` main framebuffer.
- **Optional drop-in `GX*` compatibility header:** `#include <vitagx/vitagx_gx_compat.h>` maps classic `GXBegin`, `GXSetTevOp`, `GXLoadTexObj`, `GXCallDisplayList`, etc. directly onto `vgx_*`.

## Building

### With installed `VitaGXM` (`vdpm vitagxm` or `cmake --install`)
```bash
cmake -S . -B build \
  -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

### With a side-by-side local `VitaGXM` checkout (including the PS Vita self-test VPK)
```bash
cmake -S . -B build \
  -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
  -DCMAKE_BUILD_TYPE=Release \
  -DVITAGX_VITAGXM_DIR=/path/to/VitaGXM \
  -DVITAGX_BUILD_EXAMPLES=ON
cmake --build build -j
```

### Host Unit Tests (Linux / WSL / macOS `gcc`)
The texture codec, display list parser, projection math, and state machine compile natively on host with `-DVITAGX_HOST_ONLY`:
```bash
gcc -std=c11 -O2 -Wall -Wextra -Werror -DVITAGX_HOST_ONLY -Iinclude tests/test_vgx_tex.c src/vgx_tex.c -lm -o /tmp/test_vgx_tex && /tmp/test_vgx_tex
gcc -std=c11 -O2 -Wall -Wextra -Werror -DVITAGX_HOST_ONLY -Iinclude tests/test_vgx_dl.c src/vgx_dl.c -lm -o /tmp/test_vgx_dl && /tmp/test_vgx_dl
gcc -std=c11 -O2 -Wall -Wextra -Werror -DVITAGX_HOST_ONLY -Iinclude tests/test_vgx_state.c src/vgx_state.c src/vgx_context.c src/vgx_tex.c src/vgx_dl.c -lm -o /tmp/test_vgx_state && /tmp/test_vgx_state
```

## Minimal Usage

```c
#include <vitagxm/vitagxm.h>
#include <vitagx/vitagx.h>
#include <vitagx/vitagx_gx_compat.h>

VgxmDesc mdesc; vgxm_desc_defaults(&mdesc);
vgxm_init(&mdesc);

VgxDesc xdesc; vgx_desc_defaults(&xdesc);
vgx_init(&xdesc);

VgxMtx44 proj;
vgx_mtx_perspective(proj, 50.0f, 16.0f / 9.0f, 0.5f, 100.0f);

// Per frame:
vgxm_begin_frame();
VgxColor bg = { 18, 24, 38, 255 };
vgx_begin_frame(true, &bg, 1.0f);
GXSetProjection(proj, GX_PERSPECTIVE);
// ... standard GX draws, display lists, TEV stages, textures ...
vgx_end_frame();
vgxm_end_frame();
```

## Companion Libraries
- [**VitaGXM**](https://github.com/hypnomalice/VitaGXM) — Native `SceGxm` 3D graphics library powering VitaGX.

## License
MIT — see [LICENSE](LICENSE).
