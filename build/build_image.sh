#!/usr/bin/env bash
# Reproducible build of the MCLH-01 Linux boot image.
#
# Outputs (in repo/out):
#   rootfs.cpio.gz
#   ramdisk-mt6732-linux.img
#   boot-mt6732-linux.img
#   spflash/boot.img
#   SHA256SUMS
#
# All downloads and intermediate files stay under work/ (never /tmp).
# Environment:
#   CLEAN=1            remove work/br/out before building
#   SOURCE_DATE_EPOCH  fixed epoch used for reproducible Buildroot output
#   JOBS=N             parallel build jobs (default: nproc)
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WORK="$ROOT/work/br"
BR_VER="2026.11"
BR_TARBALL="$WORK/buildroot-$BR_VER.tar.xz"
BR_SHA256="55ca95e9c864403ebd87e346110a68d8c079644e9922cd886872674e4797d616"
BR_URL="https://buildroot.org/downloads/buildroot-$BR_VER.tar.xz"
BR_DIR="$WORK/buildroot-$BR_VER"
BR_OUT="$WORK/out"
# Fixed timestamp so repeated builds from the same sources are byte-identical.
: "${SOURCE_DATE_EPOCH:=1575415304}" # 2019-12-04 00:41:44 UTC
JOBS="${JOBS:-$(nproc)}"
# Buildroot appends the enclosing git revision/dirty suffix unless
# setlocalversion is overridden.  Pin it so os-release and binaries do not
# depend on the git checkout state.
BR_MAKE=(env -u LD_LIBRARY_PATH make -C "$BR_DIR" O="$BR_OUT" BR2_LOCALVERSION=)

log() { printf '==> %s\n' "$*"; }
die() { printf 'build_image.sh: %s\n' "$*" >&2; exit 1; }

mkdir -p "$WORK"
if [ ! -f "$BR_TARBALL" ]; then
	log "downloading Buildroot $BR_VER"
	curl -fL --retry 3 -o "$BR_TARBALL.tmp" "$BR_URL"
	mv "$BR_TARBALL.tmp" "$BR_TARBALL"
fi
echo "$BR_SHA256  $BR_TARBALL" | sha256sum -c - >/dev/null ||
	die "Buildroot tarball checksum mismatch: $BR_TARBALL"
if [ ! -d "$BR_DIR" ]; then
	log "extracting Buildroot $BR_VER"
	tar -xf "$BR_TARBALL" -C "$WORK"
fi

# Stage board files inside the Buildroot tree so the defconfig contains only
# portable relative paths (board/mclh01/...).
BOARD="$BR_DIR/board/mclh01"
rm -rf "$BOARD"
mkdir -p "$BOARD"
cp -a "$ROOT/buildroot/overlay" "$BOARD/overlay"
cp "$ROOT/buildroot/busybox.fragment" "$BOARD/busybox.fragment"
cp "$ROOT/buildroot/mt6732_hub_defconfig" "$BR_DIR/configs/mt6732_hub_defconfig"
chmod 0755 \
	"$BOARD/overlay/init" \
	"$BOARD/overlay/etc/init.d/S00hub" \
	"$BOARD/overlay/etc/init.d/S20platform" \
	"$BOARD/overlay/etc/init.d/S45wifi" \
	"$BOARD/overlay/etc/init.d/S50zigbee" \
	"$BOARD/overlay/usr/bin/cpu_thermal.sh" \
	"$BOARD/overlay/usr/bin/cpu_test.sh"

if [ "${CLEAN:-0}" = 1 ]; then
	log "cleaning $BR_OUT"
	rm -rf "$BR_OUT"
fi
mkdir -p "$BR_OUT"

export SOURCE_DATE_EPOCH
export LC_ALL=C TZ=UTC
export BR2_DL_DIR="$WORK/dl"
mkdir -p "$BR2_DL_DIR"

# 1. Configure and build the external toolchain first, then compile the tiny
#    wifictl helper into the staged overlay with that exact toolchain.
log "configuring Buildroot"
"${BR_MAKE[@]}" mt6732_hub_defconfig >/dev/null
log "building toolchain"
"${BR_MAKE[@]}" -j"$JOBS" toolchain

CC="$BR_OUT/host/bin/arm-linux-gcc"
[ -x "$CC" ] || CC="$(find "$BR_OUT/host" -maxdepth 3 -type f -name '*-gcc' | head -n1)"
[ -x "$CC" ] || die "cross compiler not found after toolchain build"
log "compiling wifictl with $CC"
mkdir -p "$BOARD/overlay/usr/bin"
"$CC" -Os -Wall -Wextra -Werror -static -s \
	-Wl,--build-id=none \
	-o "$BOARD/overlay/usr/bin/wifictl" "$ROOT/tools/wifictl.c"
chmod 0755 "$BOARD/overlay/usr/bin/wifictl"
log "compiling zbridge with $CC"
"$CC" -Os -Wall -Wextra -Werror -static -s \
	-Wl,--build-id=none \
	-o "$BOARD/overlay/usr/bin/zbridge" "$ROOT/tools/zbridge.c"
chmod 0755 "$BOARD/overlay/usr/bin/zbridge"

# 2. Build BusyBox/rootfs and the cpio.gz image.
log "building rootfs (jobs=$JOBS, SOURCE_DATE_EPOCH=$SOURCE_DATE_EPOCH)"
"${BR_MAKE[@]}" -j"$JOBS"
[ -f "$BR_OUT/images/rootfs.cpio.gz" ] || die "rootfs.cpio.gz was not produced"

# 3. Wrap rootfs in the MTK ROOTFS header (same 512-byte layout as stock):
#    0x00: magic 0x58881688 LE, 0x04: payload length LE, 0x08: "ROOTFS\0...".
log "writing out/rootfs.cpio.gz, ramdisk and boot image"
mkdir -p "$ROOT/out/spflash"
cp "$BR_OUT/images/rootfs.cpio.gz" "$ROOT/out/rootfs.cpio.gz"
python3 - "$ROOT/out/rootfs.cpio.gz" "$ROOT/out/ramdisk-mt6732-linux.img" <<'PY'
import struct, sys
src, dst = sys.argv[1], sys.argv[2]
payload = open(src, 'rb').read()
hdr = bytearray(512)
struct.pack_into('<II', hdr, 0, 0x58881688, len(payload))
hdr[8:14] = b'ROOTFS'
open(dst, 'wb').write(hdr + payload)
PY
python3 "$ROOT/build/mkboot.py" "$ROOT/stock/partitions/07_boot.img" \
	"$ROOT/out/ramdisk-mt6732-linux.img" "$ROOT/out/boot-mt6732-linux.img"
cp "$ROOT/out/boot-mt6732-linux.img" "$ROOT/out/spflash/boot.img"

(cd "$ROOT/out" && sha256sum \
	rootfs.cpio.gz \
	ramdisk-mt6732-linux.img \
	boot-mt6732-linux.img \
	spflash/boot.img > SHA256SUMS)

log "done"
cat "$ROOT/out/SHA256SUMS"
