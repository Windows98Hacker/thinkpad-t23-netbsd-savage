#!/bin/sh
# Fetch the exact upstream repositories needed to build and cross-check
# savagedrmkms (NetBSD 11.1) and Mesa Amber 21.3 (savage_dri.so).
#
# Run this on a machine with internet access before running apply-to-trees.sh.

set -eu

ROOT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
UPSTREAM_DIR="$ROOT_DIR/upstream"
mkdir -p "$UPSTREAM_DIR"

echo "==> 1/4: Shallow-cloning Mesa Amber (21.3 branch)..."
if [ ! -d "$UPSTREAM_DIR/mesa-amber" ]; then
    git clone --depth 1 --branch amber \
        https://gitlab.freedesktop.org/mesa/mesa.git \
        "$UPSTREAM_DIR/mesa-amber"
fi

echo "==> 2/4: Fetching Mesa 7.11.2 reference (historical DRI1 savage driver)..."
if [ ! -d "$UPSTREAM_DIR/mesa-7.11-ref" ]; then
    git clone --depth 1 --filter=blob:none --sparse --branch mesa-7.11.2 \
        https://gitlab.freedesktop.org/mesa/mesa.git \
        "$UPSTREAM_DIR/mesa-7.11-ref"
    (cd "$UPSTREAM_DIR/mesa-7.11-ref" && \
        git sparse-checkout set src/mesa/drivers/dri/savage)
fi

echo "==> 3/4: Fetching xf86-video-savage (LVDS panel & PLL reference)..."
if [ ! -d "$UPSTREAM_DIR/xf86-video-savage" ]; then
    git clone --depth 1 \
        https://gitlab.freedesktop.org/xorg/driver/xf86-video-savage.git \
        "$UPSTREAM_DIR/xf86-video-savage"
fi

echo "==> 4/4: Fetching NetBSD 11 src tree (fast sparse clone of drm2/i386/compat_linux)..."
if [ ! -d "$UPSTREAM_DIR/netbsd-src" ]; then
    git clone --depth 1 --filter=blob:none --sparse --branch netbsd-11 \
        https://github.com/NetBSD/src.git \
        "$UPSTREAM_DIR/netbsd-src"
    (cd "$UPSTREAM_DIR/netbsd-src" && \
        git sparse-checkout set sys/external/bsd/drm2 sys/arch/i386/conf sys/compat/linux sys/conf)
    echo "    Note: Run 'git -C $UPSTREAM_DIR/netbsd-src sparse-checkout disable' to expand full tree for build.sh."
fi

echo "Done! All upstreams are in: $UPSTREAM_DIR"
