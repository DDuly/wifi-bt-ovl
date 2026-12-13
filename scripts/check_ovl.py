#!/usr/bin/env python3
"""检查 .ovl 产物结构：NRO 头完整、ASET 资产段存在、NACP 里有非空名称。

Ultrahand / Tesla 菜单通过读取 .ovl 内嵌的 NACP 拿显示名和版本；
读不到会静默跳过该文件（现象：文件在 switch/.overlays 里但菜单不显示）。

用法: python3 scripts/check_ovl.py wifi-bt-ovl.ovl
"""
import struct
import sys

NACP_NAME_MAX = 0x200


def main(path: str) -> int:
    d = open(path, "rb").read()
    if len(d) < 0x20:
        print(f"[失败] 文件太小: {len(d)} 字节")
        return 1

    # NroHeader 从 0x10 开始：magic@0x10 version@0x14 size@0x18
    nro_size = struct.unpack("<I", d[0x18:0x1C])[0]
    magic = d[0x10:0x14]
    print(f"文件大小   : {len(d)} 字节 ({len(d)/1024:.1f} KB)")
    print(f"NRO 头长度 : {nro_size}")
    print(f"NRO0 魔数  : {magic!r} (位于 0x10，NRO 头固定布局)")

    if magic != b"NRO0":
        print("[失败] 0x10 处不是 NRO0")
        return 1
    if not (0 < nro_size < len(d)):
        print(f"[失败] NRO 头长度异常: {nro_size}")
        return 1

    # NroAssetHeader: magic(4) version(4) icon(16) nacp(16) romfs(16)
    ao = nro_size
    asset_magic = d[ao:ao + 4]
    print(f"资产段 magic: {asset_magic!r} @ {ao}")
    if asset_magic != b"ASET":
        print("[失败] 缺少 ASET 资产段 —— NACP 没嵌进去，菜单会跳过这个 overlay")
        print("       检查 Makefile 是否误设了 NO_NACP")
        return 1

    nacp_off = struct.unpack("<Q", d[ao + 0x18:ao + 0x20])[0]
    nacp_sz = struct.unpack("<Q", d[ao + 0x20:ao + 0x28])[0]
    print(f"NACP 段    : offset={nacp_off} size={nacp_sz}")
    if nacp_sz <= 0:
        print("[失败] NACP 段长度为 0")
        return 1

    na = ao + nacp_off
    raw = d[na:na + NACP_NAME_MAX]
    name = raw.split(b"\x00")[0].decode("utf-8", "replace")
    print(f"NACP 名称  : {name!r}")
    if not name.strip():
        print("[失败] NACP 名称为空，菜单会跳过该 overlay")
        return 1

    # display_version 在 NacpStruct 固定偏移
    ver_off = na + 0x3060
    ver = d[ver_off:ver_off + 0x10].split(b"\x00")[0].decode("utf-8", "replace")
    print(f"NACP 版本  : {ver!r}")
    print("产物自检通过")
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print("用法: python3 scripts/check_ovl.py <file.ovl>")
        sys.exit(2)
    sys.exit(main(sys.argv[1]))
