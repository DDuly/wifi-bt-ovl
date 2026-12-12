#!/usr/bin/env bash
# 在 devkitPro 的 MSYS2 环境里执行：bash build.sh
set -e

cd "$(dirname "$0")"

if [ -z "$DEVKITPRO" ]; then
    echo "[错误] 未检测到 DEVKITPRO 环境变量。"
    echo "       请从开始菜单打开 'devkitPro MSYS2' 或 'MSYS2 MSYS'，不要用 cmd/PowerShell。"
    exit 1
fi

if ! command -v aarch64-none-elf-gcc >/dev/null 2>&1; then
    echo "[错误] 找不到 aarch64-none-elf-gcc，说明 switch-dev 没装。"
    echo "       执行: pacman -S switch-dev switch-tools"
    exit 1
fi

if [ ! -d libs/libtesla/include ]; then
    echo "[1/3] 拉取 libtesla ..."
    mkdir -p libs
    git clone --depth 1 https://github.com/WerWolv/libtesla libs/libtesla
else
    echo "[1/3] libtesla 已存在，跳过拉取"
fi

if [ ! -f libs/libtesla/lib/libtesla.a ]; then
    echo "[2/3] 编译 libtesla ..."
    make -C libs/libtesla -j4
else
    echo "[2/3] libtesla.a 已存在，跳过编译"
fi

echo "[3/3] 编译 overlay ..."
make -j4

if [ -f wifi-bt-ovl.ovl ]; then
    echo ""
    echo "构建成功: $(pwd)/wifi-bt-ovl.ovl"
    ls -lh wifi-bt-ovl.ovl
else
    echo "[失败] 没生成 .ovl，请把上面的报错贴出来"
    exit 1
fi
