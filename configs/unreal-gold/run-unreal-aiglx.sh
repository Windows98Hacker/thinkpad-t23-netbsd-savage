#!/bin/sh
# Launch Unreal Gold (Linux i386 port) under NetBSD 11.1 compat_linux
# using Phase 1 AIGLX indirect GLX -> native NetBSD savage_dri.so.
#
# Usage:
#   UNREAL_DIR=/path/to/UnrealGold ./run-unreal-aiglx.sh

set -eu

UNREAL_DIR="${UNREAL_DIR:-$HOME/UnrealGold}"
UNREAL_BIN="${UNREAL_BIN:-$UNREAL_DIR/System/UnrealLinux.bin}"

if [ ! -x "$UNREAL_BIN" ]; then
    echo "Unreal Gold Linux binary not found at: $UNREAL_BIN" >&2
    echo "Set UNREAL_DIR or UNREAL_BIN to your Unreal Gold installation." >&2
    exit 1
fi

# Phase 1: Force indirect GLX so the Linux binary sends OpenGL 1.2 commands
# over the X11 socket to NetBSD's Xorg (+iglx), which renders on the GPU via
# native /usr/X11R7/lib/modules/dri/savage_dri.so (or pkgsrc Mesa Amber).
export LIBGL_ALWAYS_INDIRECT=1

# Optional diagnostic logging while bringing up OpenGLDrv:
# export LIBGL_DEBUG=verbose

# Ensure Linux emulation SDL finds X11 & NetBSD OSS/audio cleanly
export SDL_VIDEODRIVER=x11

cd "$UNREAL_DIR/System"
exec "$UNREAL_BIN" "$@"
