# ThinkPad T23 (S3 SuperSavage IX/C) OpenGL Stack for NetBSD 11.1

Hardware-accelerated OpenGL 1.2 stack bringing up the **IBM ThinkPad T23** (**S3 SuperSavage IX/C**, PCI `5333:8c2e`, 16 MiB VRAM) on **NetBSD 11.1 (`i386`)** to run **Unreal Gold (Linux port via `compat_linux`)** in OpenGL mode.

## Why This Project Exists

The original S3 Savage open-source 3D stack died across three breaking transitions:
1. **Mesa 8.0 (2011)** removed the DRI1-only `savage` driver (so it is *not* in Mesa Amber 21.3).
2. **X.Org 21.1** (shipped in NetBSD 11.1) removed legacy DRI1 (`hw/xfree86/dri`).
3. **NetBSD `drm2`** standardized on Linux 5.6-derived **DRM/KMS + GEM**, leaving legacy UMS `savagedrm` obsolete.

This umbrella repository provides the modern KMS/GEM + DRI2 architecture to bridge all layers cleanly:

| Component | Path | Target |
|---|---|---|
| Shared UAPI & HW headers | [`include/`](include/) | Fixed-width 32/64-bit ABI, PCI IDs, Savage4/SuperSavage registers & BCI packets |
| NetBSD 11 `drm2` KMS/GEM driver | [`kernel/netbsd-drm2-savage/`](kernel/netbsd-drm2-savage/) | `savagedrmkms` + `savagedrmkmsfb` (`wsdisplay0` + `/dev/dri/card0` + validated BCI) |
| Mesa Amber 21.3 DRI2 driver | [`mesa-amber-savage/`](mesa-amber-savage/) | Classic SW-T&L OpenGL 1.2 + 2-TMU + S3TC `savage_dri.so` |
| X.Org 21.1 & Unreal Gold configs | [`configs/`](configs/) | `modesetting` (`AccelMethod "none"` + DRI2) + `+iglx` AIGLX + tuned `Unreal.ini` |
| Phase 2 `compat_linux` ioctls | [`compat-linux-drm/`](compat-linux-drm/) | Linux i386 → NetBSD i386 Savage DRM ioctl translation for direct rendering |
| Upstream fetch / build scripts | [`scripts/`](scripts/) | Shallow-clones Mesa Amber, Mesa 7.11 ref, `xf86-video-savage`, and `NetBSD/src` |
| Host unit tests | [`tests/`](tests/) | ABI, PCI ID, `savage_bufmgr` batch emitter → kernel `savage_cmdbuf_validate` tests |

## Architecture Overview

- **Phase 1 (Fastest path to Unreal Gold OpenGL):**
  ```text
  Unreal Gold (Linux i386, compat_linux, LIBGL_ALWAYS_INDIRECT=1)
      └── GLX indirect over X11 socket ──► NetBSD Xorg 21.1 (+iglx, modesetting DRI2)
                                               └── Mesa Amber 21.3 savage_dri.so (NetBSD i386)
                                                       └── /dev/dri/card0 (savagedrmkms)
                                                               └── S3 SuperSavage IX/C BCI FIFO
  ```
- **Phase 2 (Zero-copy Direct Rendering under `compat_linux`):**
  Compile `mesa-amber-savage` for Linux i386 into `/emul/linux` and hook `compat-linux-drm/linux_drm_savage.c` into NetBSD's `compat_linux` DRM ioctl dispatcher.

## Quick Start

1. **Publish this repo to GitHub** (from a machine with GitHub access):
   ```sh
   ./scripts/push-to-github.sh
   # or: gh repo create thinkpad-t23-netbsd-savage --public --source=. --remote=origin --push
   ```
2. **Run host-side ABI & command-buffer validator tests:**
   ```sh
   cc -Wall -Wextra -Werror -Iinclude -Itests/stubs \
      tests/test_savage_stack.c \
      kernel/netbsd-drm2-savage/savage_cmdbuf_validate.c \
      mesa-amber-savage/savage_bufmgr.c \
      -o tests/bin/test_savage_stack && ./tests/bin/test_savage_stack
   ```
3. **Fetch upstream trees & apply driver files:**
   ```sh
   ./scripts/fetch-upstreams.sh
   ./scripts/apply-to-trees.sh
   ```
4. **Follow the ThinkPad T23 hardware bring-up stages:**
   See [`docs/BRINGUP_CHECKLIST.md`](docs/BRINGUP_CHECKLIST.md) and [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

## Current Status & Honesty Note

This repository provides a complete architectural implementation and compile-verified UAPI/validator/batch pipeline ready for hardware bring-up, **not** a pre-tested binary driver. Register bitfields for SuperSavage IX/C PLL/LVDS modesetting (`savage_kms.c`), exact `CR36` VRAM strap decoding, `ShadowStatus` bus behavior, and Savage4 3D register bitmasks (`savage_state.c`, `savage_tex.c`) **must** be cross-checked against `upstream/mesa-7.11-ref` & `upstream/xf86-video-savage` and validated iteratively on physical ThinkPad T23 hardware.
