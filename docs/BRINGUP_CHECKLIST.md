# ThinkPad T23 + NetBSD 11.1 Hardware Bring-Up Checklist

Follow these stages in order on your IBM ThinkPad T23. Each stage verifies one layer cleanly before moving to the next.

## Stage 0 — Capture Hardware Baseline on NetBSD 11.1

Run on the ThinkPad T23 and save the output in your notes:
```sh
uname -a
pcictl pci0 list
pcictl pci1 list
# Replace bus/dev with the S3 SuperSavage entry (typically pci1 dev 0):
pcictl pci1 dump -d 0
dmesg | grep -E 'agp|vga|genfb|drm|savage'
```
Confirm:
- PCI ID is `5333:8c2e` (SuperSavage IX/C SDR).
- BAR0 is MMIO (`0x80000` / 512 KiB) and BAR1 is the linear framebuffer aperture.
- Unreal Gold runs in baseline `SoftDrv.SoftwareRenderDevice` under `compat_linux`.

## Stage 1 — Kernel `savagedrmkms` + KMS Console Bring-Up

1. Fetch upstreams and install driver files:
   ```sh
   ./scripts/fetch-upstreams.sh
   ./scripts/apply-to-trees.sh
   ```
2. Cross-build the `SAVAGE_T23` i386 kernel on a fast host (recommended over compiling on the Pentium III!):
   ```sh
   cd upstream/netbsd-src
   ./build.sh -U -m i386 tools
   ./build.sh -U -m i386 kernel=SAVAGE_T23
   ```
3. Copy `netbsd` to the T23 as `/netbsd.savage` and boot it manually from the NetBSD boot prompt (`boot netbsd.savage`) so `/netbsd` stays safe!
4. Verify in `dmesg`:
   - `savagedrmkms0 at pci1 dev 0 function 0`
   - `savagedrmkmsfb0 at savagefbbus0`
   - `wsdisplay0` attaches and displays text at 1024x768 without blanking the LVDS panel.
   - `/dev/dri/card0` exists (`ls -la /dev/dri/`).
   - Check `CR36` reported VRAM size matches 16 MiB.

## Stage 2 — X.Org 21.1 `modesetting` + `+iglx` Bring-Up

1. Copy configs to the T23:
   - `configs/xorg.conf.d/20-savage-kms.conf` → `/etc/X11/xorg.conf.d/20-savage-kms.conf`
   - `configs/xserverrc-iglx` → `~/.xserverrc` (`chmod +x ~/.xserverrc`)
2. Start X (`startx`) and verify `/var/log/Xorg.0.log`:
   - `modesetting` opens `/dev/dri/card0`.
   - `AccelMethod "none"` + `ShadowFB` active.
   - `DRI2` and `IGLX` enabled without errors.

## Stage 3 — Mesa Amber 21.3 `savage_dri.so` Bring-Up (Native NetBSD)

1. Cross-check hardware register bitfields in `mesa-amber-savage/savage_state.c`, `savage_tex.c`, and `include/hw/savage_bci.h` against `upstream/mesa-7.11-ref/src/mesa/drivers/dri/savage/` (`savagestate.c`, `savagetex.c`, `savage_bci.h`).
2. Apply `mesa-amber-savage/patches/mesa-amber-21.3-enable-savage.patch` to `upstream/mesa-amber`.
3. Build with `./scripts/build-mesa-amber-netbsd.sh`.
4. Verify native NetBSD OpenGL before touching Unreal:
   ```sh
   LIBGL_DRIVERS_PATH=/usr/local/mesa-amber-savage/lib/dri \
   LD_LIBRARY_PATH=/usr/local/mesa-amber-savage/lib \
   glxinfo | grep -E 'OpenGL|direct rendering|S3TC|multitexture'
   ```
5. Test simple clears and triangles (`glxgears`), watching `dmesg` for any BCI FIFO timeouts. If lockups occur under load, enable `ShadowStatus` in `savage_drv.c`.

## Stage 4 — Unreal Gold OpenGL Mode via AIGLX (Phase 1 Goal)

1. Merge `configs/unreal-gold/Unreal.ini.opengl-savage` into your Unreal Gold `System/Unreal.ini`.
2. Ensure Xorg loads your `savage_dri.so` for AIGLX (symlink or install into `/usr/X11R7/lib/modules/dri/savage_dri.so`).
3. Launch Unreal Gold:
   ```sh
   UNREAL_DIR=/path/to/UnrealGold ./configs/unreal-gold/run-unreal-aiglx.sh
   ```
4. Verify 640x480x16 / 800x600x16 rendering, lightmaps (TMU1), and S3TC textures.

## Stage 5 — Tuning & Phase 2 (`compat_linux` Direct Rendering)

1. Port full PLL/LVDS mode programming from `upstream/xf86-video-savage` into `savage_kms.c` for crisp native 640x480 / 800x600 fullscreen switching.
2. Add AGP/PCI DMA command submission if BCI-MMIO CPU overhead bottlenecks Unreal's frame rate.
3. Wire `compat-linux-drm/linux_drm_savage.c` into NetBSD's `compat_linux` DRM ioctl handler and build a Linux i386 `savage_dri.so` for `/emul/linux` to drop `LIBGL_ALWAYS_INDIRECT=1`.
