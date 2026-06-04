#
# Arm SCP/MCP Software
# Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#

set -e

tool_dir=$1
version=$2
hostarch=$(uname -m)

# Keep the supported ATfE versions explicit
# download tag and checksum
case $version in
"22.1.0")
    release="release-${version}-ATfE"
    sha256_x86_64="e2e9e637bba097ba6e4bae6982883fe705ffd7e8c3a7dc876964835ef1c7a724"
    sha256_aarch64="ca73e75963bb90c4bc66d67b1875a05e120a8a4febf3db0ad5f09330fbffda17"
    ;;
*)
    echo "Error: ATfE version not listed"
    exit 1
    ;;
esac

# Select the matching archive and checksum for the Docker build host.
case "${hostarch}" in
    x86_64)
        archive_arch="x86_64"
        sha256="${sha256_x86_64}"
        ;;
    aarch64)
        archive_arch="AArch64"
        sha256="${sha256_aarch64}"
        ;;
    *)
        echo "Unsupported ATfE host architecture: ${hostarch}" >&2
        exit 1
        ;;
esac

toolchain="ATfE-${version}-Linux-${archive_arch}"
archive="${toolchain}.tar.xz"
url="https://github.com/arm/arm-toolchain/releases/download/${release}/${archive}"

echo -e "Installing ${toolchain}\n"

mkdir -p "${tool_dir}"

# Download the selected ATfE release archive from the Arm toolchain release
# page and verify it before installing.
wget -nv "${url}"
echo "${sha256}  ${archive}" | sha256sum -c -

# Strip the top-level archive directory so /opt/atfe directly contains bin/,
# lib/, and the llvmlibc configuration used by TOOLCHAIN=ATfE builds.
tar -xf "${archive}" -C "${tool_dir}" --strip-components=1

# Verify the installed files needed by SCP-firmware ATfE builds.
test -x "${tool_dir}/bin/clang"
test -x "${tool_dir}/bin/llvm-ar"
test -f "${tool_dir}/bin/llvmlibc.cfg"

rm "${archive}"
