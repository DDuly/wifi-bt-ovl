# wifi-bt-ovl —— Switch 无线开关 overlay

一个 Tesla / Ultrahand 兼容的悬浮插件，用来快速开关无线。

## 能力与边界

| 功能 | 实现 | 可靠性 |
|---|---|---|
| 飞行模式（Wi-Fi + 蓝牙同时断） | libnx `setsys` 航空模式接口 | 高，官方公开接口 |
| 单独关 Wi-Fi、保留蓝牙 | `ns` 无线接口，需 `USE_NS_WIRELESS 1` | 看 libnx 版本，需自行验证 |
| 单独关蓝牙、保留 Wi-Fi | 无公开 API（需逆向 `btdrv`） | 未实现 |

`USE_NS_WIRELESS` 默认为 0。打开方法：改 `source/main.cpp` 里
`#define USE_NS_WIRELESS 0` → `1`，然后编译。如果你的 `libnx/include/switch/services/ns.h`
里没有 `nsSetWirelessCommunicationEnabled`，编译会报未定义，这时保持 0 即可。

## 编译

需要 devkitPro（MSYS2 环境）+ switch-dev 包。

```bash
# 1. 安装 devkitPro（官网安装器），然后在 MSYS2 里：
pacman -Syu
pacman -S switch-dev

# 2. 准备 libtesla 头文件与静态库
cd /你的路径/wifi-bt-ovl
git clone --depth 1 https://github.com/WerWolv/libtesla libs/libtesla
cd libs/libtesla && make && cp lib/libtesla.a ../libs/libtesla/lib/ 2>/dev/null || true

# 3. 编译
cd /你的路径/wifi-bt-ovl
make -j4
```

产物：`wifi-bt-ovl.ovl`

## 安装

1. 把 `wifi-bt-ovl.ovl` 拷到 `sd:/switch/.overlays/`
2. 重启主机（或重进一次 Atmosphère）
3. 用 Ultrahand 的组合键呼出菜单，列表里会多一项「无线开关」

## 风险提示

- 代码**未在实机上验证过**，只保证源码逻辑与接口调用方式正确。第一次用建议在 emuMMC 里试。
- 界面上的「状态」项显示最近一次系统调用的返回值；若出现 `错误 0x...`，把错误码发我，通常是服务权限或接口版本不匹配。
- overlay 只能改设置，不涉及联网上报，也不会影响 ban 判定。

## 为什么不直接给你编译好的 .ovl

跨版本兼容性靠的是 libnx 头文件与固件服务接口一致，我这边的环境编译不出能匹配你固件（21.1.0 / 22.5.0）的版本。自己编一次，代码和你的 Atmosphère 版本才是同一套。
