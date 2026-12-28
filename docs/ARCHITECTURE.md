# Architecture: S3 SuperSavage IX/C on NetBSD 11.1 + Mesa Amber 21.3

## 1. Hardware Constraints (IBM ThinkPad T23)

- **CPU:** Intel Pentium III-M (Tualatin, 32-bit `i386`, SSE1 only — avoid SSE2 codegen in Mesa builds; disable LLVM).
- **Chipset:** Intel 830MP (AGP 4x).
- **GPU:** S3 SuperSavage IX/C SDR (PCI `5333:8c2e`), **16 MiB SDRAM** VRAM, fixed-function DirectX 6 / OpenGL 1.2 pipeline:
  - No hardware T&L → handled cleanly by Mesa Amber's `_tnl` software vertex pipeline.
  - **2 TMUs** → enables single-pass base texture + lightmap rendering in Unreal Engine 1 (`UseMultiTexture=True`).
  - **Hardware S3TC (DXT1/DXT3/DXT5)** → critical for fitting Unreal Gold's high-res textures into 16 MiB VRAM.
  - **Known SuperSavage quirk:** Reading status registers directly over MMIO under heavy 3D load can trigger PCI/AGP bus hangs on some revisions; `ShadowStatus` (mirroring status word 0 into a reserved VRAM page at the top of the 16 MiB aperture) is wired into `savage_drv.c` for Stage 3 stability tuning.

## 2. Why Mesa Amber 21.3 Instead of Gallium3D?

- Modern Mesa (22.0+) dropped all classic fixed-function drivers and requires Gallium3D + NIR shaders.
- **Mesa Amber (21.3)** retains Mesa's classic `swrast`, `vbo`, `tnl`, `swsetup`, and `meta` infrastructure (the same stack used by `r200` and `nouveau_vieux`), cutting the driver surface area dramatically while still supporting **DRI2/GEM** and building cleanly with Meson on NetBSD 11.1.
- Crucially, Mesa Amber does **not** need LLVM (`-Dllvm=disabled`), which is a huge advantage on a 32-bit Pentium III-M with limited RAM.

## 3. Security & Stability Upgrade Over Legacy DRI1

Legacy Mesa 7.11 `savage` wrote directly to the hardware BCI FIFO from userspace while holding an X11 DRI1 SAREA hardware lock. Our `savagedrmkms` + `savage_bufmgr` design replaces that with:

1. **GEM VRAM Allocation (`drm_mm`):** Scanout, color/depth renderbuffers, and textures are allocated as kernel-managed GEM objects inside VRAM (`16 MiB - 256 KiB` reserved COB/ShadowStatus).
2. **Structured Packet Stream (`SAVAGE_PKT_*`):** Userspace builds self-describing packets (`SET_REG`, `DRAW_PRIM`, `FILL_RECT`, `BLIT_RECT`, `WAIT_IDLE`) plus a relocation table (`struct drm_savage_kms_reloc`).
3. **Kernel Validation (`savage_cmdbuf_validate.c`):** Before touching hardware, `savagedrmkms` validates every packet length, register whitelist (`0x48c18..0x48cc8`, `0x0816c..0x081e0`), triangle vertex counts, and GEM relocation bounds, then patches physical VRAM offsets and serializes BCI FIFO writes under `bci_lock`.

## 4. X.Org 21.1 + Unreal Gold (`compat_linux`) Path

- **X.Org DDX:** Because Glamor requires OpenGL 2.1+, we run `xf86-video-modesetting` with `Option "AccelMethod" "none"`, `Option "ShadowFB" "true"`, and `Option "DRI" "2"`. 2D desktop rendering stays snappy via ShadowFB while DRI2/AIGLX routes 3D OpenGL contexts to `savage_dri.so`.
- **Phase 1 (AIGLX `+iglx`):** Launching Unreal Gold with `LIBGL_ALWAYS_INDIRECT=1` forwards OpenGL 1.2 commands over the X11 socket to NetBSD's native Xorg server, which executes them via NetBSD's `savage_dri.so`. Zero Linux-side Mesa or `compat_linux` DRM ioctl changes needed for first light!
- **Phase 2 (`compat_linux` direct rendering):** Because every struct in `include/uapi/drm/savage_kms_drm.h` is explicitly padded with fixed-width fields (`uint32_t`/`uint64_t`/`int64_t`), `compat-linux-drm/linux_drm_savage.c` only needs to translate Linux `_IOC` command numbers to NetBSD `_IOC` command numbers before forwarding to `savagedrmkms`.
