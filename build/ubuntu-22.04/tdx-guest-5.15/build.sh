#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 2 ]]; then
    printf 'Usage: bash %s JAMMY_KERNEL_SOURCE BUILD_DIR\n' "$0" >&2
    exit 2
fi

recipe_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
source_dir=$(realpath -- "$1")
build_dir=$(realpath -m -- "$2")
version=$(dpkg-parsechangelog -l "$source_dir/debian.master/changelog" -S Version)
if [[ $version != 5.15.0-94.104 || $build_dir/ == "$source_dir/"* ]]; then
    printf 'Use Jammy linux 5.15.0-94.104 and a separate build directory.\n' >&2
    exit 2
fi

apply_patch=(env "GIT_CEILING_DIRECTORIES=$(dirname -- "$source_dir")" git -C "$source_dir" apply)
boot_patch=$recipe_dir/0001-jammy-94-tdx-guest.patch
report_patch=$recipe_dir/0002-jammy-94-tdx-guest-report.patch
if "${apply_patch[@]}" --check --reverse "$report_patch" >/dev/null 2>&1; then
    printf 'TDX Guest patch series is already present.\n'
else
    if ! "${apply_patch[@]}" --check --reverse "$boot_patch" >/dev/null 2>&1; then
        "${apply_patch[@]}" --check "$boot_patch"
        "${apply_patch[@]}" "$boot_patch"
    fi
    "${apply_patch[@]}" --check "$report_patch"
    "${apply_patch[@]}" "$report_patch"
fi

mkdir -p -- "$build_dir"
build=(make -C "$source_dir" O="$build_dir" ARCH=x86_64
    "CC=${CC:-gcc-11}" KERNELRELEASE=5.15.0-94-tdx-poc)

"${build[@]}" x86_64_defconfig
KCONFIG_CONFIG="$build_dir/.config" bash "$source_dir/scripts/kconfig/merge_config.sh" \
    -m -r -O "$build_dir" "$build_dir/.config" "$recipe_dir/config.fragment"
"${build[@]}" olddefconfig

for symbol in INTEL_TDX_GUEST TDX_GUEST_DRIVER EFI_STUB BLK_DEV_INITRD SWIOTLB VIRTIO_PCI VIRTIO_BLK VIRTIO_NET EXT4_FS; do
    if ! grep -Fxq "CONFIG_${symbol}=y" "$build_dir/.config"; then
        printf 'Required config option %s was not enabled.\n' "$symbol" >&2
        exit 1
    fi
done

"${build[@]}" -j "${JOBS:-$(nproc)}" bzImage
sha256sum "$build_dir/arch/x86/boot/bzImage"
