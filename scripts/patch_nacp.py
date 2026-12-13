#!/usr/bin/env python3
"""给已有的 .ovl(NRO) 追加 ASET 资产段 + NACP。

用途：CI 不可用或无法编译时，把已经编好的 NRO 补上 Ultrahand 必需的内嵌 NACP。
产出的文件与 elf2nro --nacp=xxx.nacp 的结构一致：
    [NRO 主体 (nroHeader.size 字节)] [NroAssetHeader 0x38] [NacpStruct 0x4000]

用法: python3 scripts/patch_nacp.py dist/wifi-bt-ovl.ovl "无线开关" "DDuly" "1.0.0"
"""
import struct
import sys

NRO_SIZE_OFF = 0x18          # NroHeader.size
ASSET_HDR_LEN = 0x38         # magic(4) ver(4) icon(16) nacp(16) romfs(16)
NACP_LEN = 0x4000            # sizeof(NacpStruct)
LANG_ENTRY_LEN = 0x300       # name[0x200] + author[0x100]
NAME_MAX = 0x200
VER_OFF_IN_NACP = 0x3060     # display_version
VER_MAX = 0x10


def build_asset_header(nacp_size: int) -> bytes:
    h = bytearray(ASSET_HDR_LEN)
    h[0:4] = b"ASET"
    struct.pack_into("<Q", h, 0x18, ASSET_HDR_LEN)  # nacp.offset，相对资产段起点
    struct.pack_into("<Q", h, 0x20, nacp_size)      # nacp.size
    return bytes(h)


def build_nacp(name: str, author: str, version: str) -> bytes:
    nacp = bytearray(NACP_LEN)

    nb = name.encode("utf-8")[:NAME_MAX - 1]
    ab = author.encode("utf-8")
    nacp[0:len(nb)] = nb
    nacp[NAME_MAX:NAME_MAX + min(len(ab), 0x100 - 1)] = ab[:0x100 - 1]

    vb = version.encode("utf-8")[:VER_MAX - 1]
    nacp[VER_OFF_IN_NACP:VER_OFF_IN_NACP + len(vb)] = vb
    return bytes(nacp)


def main(path: str, name: str, author: str, version: str) -> int:
    d = bytearray(open(path, "rb").read())

    if d[0x10:0x14] != b"NRO0":
        print("[失败] 不是 NRO 文件")
        return 1

    nro_size = struct.unpack_from("<I", d, NRO_SIZE_OFF)[0]
    print(f"原文件 {len(d)} 字节, NRO size = {nro_size}")

    if nro_size > len(d):
        print("[失败] NRO size 超出文件长度")
        return 1
    if nro_size < len(d):
        # 已有尾部数据，截掉，保证资产段紧跟 NRO 主体
        print(f"截掉尾部 {len(d) - nro_size} 字节附加数据")
        d = d[:nro_size]

    # 尾部再留一点零填充：Ultrahand 用 `size + nacp.off + sizeof(NacpStruct) > fileSz`
    # 判越界，恰好相等属于合法但零余量，不同版本判断差异容易踩线。
    out = bytes(d) + build_asset_header(NACP_LEN) + build_nacp(name, author, version) + bytes(0x100)
    open(path, "wb").write(out)
    print(f"已写入 {path}: {len(out)} 字节 (增加 {ASSET_HDR_LEN + NACP_LEN + 0x100})")
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)
    a = sys.argv[1]
    n = sys.argv[2] if len(sys.argv) > 2 else "Wireless Toggle"
    au = sys.argv[3] if len(sys.argv) > 3 else "DDuly"
    v = sys.argv[4] if len(sys.argv) > 4 else "1.0.0"
    sys.exit(main(a, n, au, v))
