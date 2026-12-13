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

# libtesla 是 header-only：只需要 include 目录，不需要编译出 .a
if [ ! -f libs/libtesla/include/tesla.hpp ]; then
    echo "[1/2] 拉取 libtesla ..."
    mkdir -p libs
    git clone --depth 1 https://github.com/WerWolv/libtesla libs/libtesla
else
    echo "[1/2] libtesla 已存在，跳过"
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
