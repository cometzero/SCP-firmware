#
# Arm SCP/MCP Software
# Copyright (c) 2024-2026, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#

set -e

tool_dir=$1
version=$2

url="https://git.gitlab.arm.com/tooling/qa-tools.git"

echo -e "Downloading qa-tools version: ${version}\n"

git clone "${url}" --depth 1 --branch "${version}" "${tool_dir}"
