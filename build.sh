#!/usr/bin/env bash
# 在 devkitPro 的 MSYS2 环境里执行：bash build.sh
set -e

cd "$(dirname "$0")"

if [ -z "$DEVKITPRO" ]; then
    echo "[错误] 未检测到 DEVKITPRO 环境变量。"
    echo "       请从开始菜单打开 'devkitPro MSYS2'，不要用 cmd/PowerShell。"
    exit 1
fi

if ! command -v aarch64-none-elf-g++ >/dev/null 2>&1; then
    echo "[错误] 找不到 aarch64-none-elf-g++，说明 switch-dev 没装。"
    echo "       执行: pacman -S switch-dev switch-tools"
    exit 1
fi

# libtesla 是 header-only，且已内置在 libs/libtesla（页脚改成了「返回 / 确定」）。
# 只有该目录缺失时才回退到 clone 上游，注意那样页脚会变回英文。
if [ ! -f libs/libtesla/include/tesla.hpp ]; then
    echo "[1/2] 内置 libtesla 缺失，回退拉取上游（页脚会是英文）..."
    mkdir -p libs
    git clone --depth 1 https://github.com/WerWolv/libtesla libs/libtesla
elif grep -q '返回' libs/libtesla/include/tesla.hpp; then
    echo "[1/2] libtesla 就位（页脚已中文化）"
else
    echo "[1/2] libtesla 就位，但页脚是英文（本地改动被覆盖过？）"
fi

echo "[2/2] 编译 overlay ..."
make -j4

if [ -f wifi-bt-ovl.ovl ]; then
    echo ""
    echo "构建成功: $(pwd)/wifi-bt-ovl.ovl"
    ls -lh wifi-bt-ovl.ovl
else
    echo "[失败] 没生成 .ovl，请把上面的报错贴出来"
    exit 1
fi
