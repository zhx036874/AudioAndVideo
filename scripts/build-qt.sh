#!/usr/bin/env bash
# 在 Linux 上配置并编译 Qt 版播放器。Windows 版 Lumina 不会被这个脚本替换。
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cmake -S "$root" -B "$root/build-qt" -DCMAKE_BUILD_TYPE=Release "$@"
cmake --build "$root/build-qt" --parallel
echo "程序已生成。单配置生成器下路径是: $root/build-qt/LuminaQt"
