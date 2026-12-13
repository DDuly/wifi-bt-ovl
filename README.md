# wifi-bt-ovl

Tesla / Ultrahand 兼容的 Switch overlay，在浮出菜单里独立启停 **Wi-Fi** 与 **蓝牙**。

## 它解决什么问题

主流 overlay（Tesla-Menu、Ultrahand）本身只负责列出插件，不带硬件开关；
国内定制整合包往往在菜单外壳里塞了 Wi-Fi 开关，换包后就消失了。
这个插件把开关做成独立 `.ovl`，不再依赖外壳版本。

## 用到的系统接口

全部对照 libnx `nx/include/switch/services/set.h` 核实过：

| 功能 | 接口 |
|---|---|
| 读 / 写 Wi-Fi 开关 | `setsysGetWirelessLanEnableFlag` / `setsysSetWirelessLanEnableFlag` |
| 读 / 写 蓝牙开关 | `setsysGetBluetoothEnableFlag` / `setsysSetBluetoothEnableFlag` |

这两组就是系统「设置」里那两个无线开关，改完系统界面状态会同步。

**没有做「飞行模式」单独项**：libnx 目前没有封装 setsys 的 AirplaneMode 命令。
飞行模式的效果 = 同时关 Wi-Fi + 蓝牙，所以「全部断开」这一项就是同一结果。

## 界面

```
无线开关
  ├─ Wi-Fi                开 / 关      ← A 键切换
  ├─ 蓝牙                 开 / 关      ← A 键切换
  ├─ 全部断开             关 Wi-Fi + 蓝牙
  ├─ 全部开启             开 Wi-Fi + 蓝牙
  └─ 最近一次操作         成功 / 错误 0x........
```

最后一项是排查用的：按下去没反应时，它会显示系统调用的真实返回码，
把这个码发出来就能判断是权限不足还是服务没起来。

## 编译

### 方式一：GitHub Actions（不用装任何东西）

推到 GitHub 后自动构建，产物在 Actions 运行的 Artifacts 里下载。

### 方式二：本地 devkitPro

1. 装 devkitPro 安装器，组件里勾选 **Switch Development**
2. 打开 **devkitPro MSYS2** 窗口（不能用 cmd / PowerShell）
   ```bash
   pacman -Syu
   pacman -S switch-dev switch-tools
   ```
3. 构建
   ```bash
   cd /c/Users/admin/WorkBuddy/2026-11-29-10-30-40/switch-plugins/wifi-bt-ovl
   bash build.sh
   ```

> libtesla 是 **header-only** 库（仓库里只有 `include/tesla.hpp`），
> 不需要编译出 `libtesla.a`。Makefile 只挂 include 路径，链接项只有 `-lnx`。
> 网上很多老教程写的 `-ltesla` 已过时，照抄会报 `cannot find -ltesla`。

## 安装

```
sd:/switch/.overlays/wifi-bt-ovl.ovl
```

需要 `nx-ovlloader` 常驻（Tesla / Ultrahand 体系自带）。拷进去后重启主机，
按默认组合键（L + 方向下 + 右摇杆）呼出菜单，在列表里选「无线开关」。

## 已知风险（如实说明）

1. **未实机验证**。接口名、服务初始化、菜单结构都按 libnx / libtesla 当前源码核对过，
   能编译通过；但 `setsysSetWirelessLanEnableFlag` 在 applet 环境下的写权限
   没有在真机上跑过。若一按就显示 `错误 0x...`，先怀疑权限。
2. **蓝牙开关的副作用**：关掉后已配对的 Pro 手柄会断开，需要重新开启或改有线。
   掌机模式下用 Joy-Con 一般无影响。
3. **首次使用建议在 emuMMC 里试**，确认行为符合预期再放到 SysMMC。

## 回退

删掉 `sd:/switch/.overlays/wifi-bt-ovl.ovl` 重启即可。不写配置、不改系统文件。
