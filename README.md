# wifi-bt-ovl

Tesla / Ultrahand 兼容的 Switch overlay，在浮出菜单里独立启停 **Wi-Fi** 与 **蓝牙**。

## 它解决什么问题

主流 overlay（Tesla-Menu、Ultrahand）本身只负责列出插件，不带硬件开关；
国内定制整合包往往在菜单外壳里塞了 Wi-Fi 开关，换包后就消失了。
这个插件把开关做成独立 `.ovl`，不再依赖外壳版本。

## 用到的系统接口

Wi-Fi 有两层，必须分开看（这也是「蓝牙能关、Wi-Fi 关不掉」的原因）：

| 层 | 接口 | 作用 | 权限 |
|---|---|---|---|
| 设置项 | `setsysSetWirelessLanEnableFlag`（set:sys cmd 74） | 只写持久化设置，系统不立刻动射频 | applet 可写 |
| 射频 | `nifmSetWirelessCommunicationEnabled`（nifm cmd 16） | 真正即时开/关 Wi-Fi 模块 | **仅 nifm:a / nifm:s** |
| 实测 | `nifmIsWirelessCommunicationEnabled`（nifm cmd 17） | 读射频真实状态 | nifm:u 可用 |

overlay 跑在游戏进程里，名义上只有 `nifm:u`。但以 `NifmServiceType_System`
申请会话，在 Ultrahand 下实测能拿到可写句柄，所以 1.1.0 起射频是真的切掉了，
不再是「只写设置项」。工作顺序：

```
写射频 → 写设置项（让系统 UI 保持一致）→ 等 200ms → 读射频实测 → 按实测结果报告
```

界面上的 Wi-Fi 开/关显示的是**射频实测值**，不是那个设置标志，
避免出现「界面写关、实际还连着」的假象。

蓝牙不需要这套：`setsysSetBluetoothEnableFlag`（cmd 89）一写，
bt sysmodule 立刻执行，实测有效。

**没有做「飞行模式」单独项**：set:sys 里根本没有 AirplaneMode 命令，
系统的飞行模式就是同时把 NFC / WLAN / BT 三个标志写 0，
效果等价于本面板的「全部断开」。

## 界面

```
无线开关
  ├─ Wi-Fi                开 / 关      ← 射频实测值，A 键切换
  ├─ 蓝牙                 开 / 关      ← A 键切换
  ├─ 全部断开             关 Wi-Fi + 蓝牙
  ├─ 全部开启             开 Wi-Fi + 蓝牙
  └─ 最近一次操作         成功 / 失败
```

副标题会显示本次操作的详细信息，失败时带真实返回码，
比如 `10:58｜关闭 Wi-Fi：射频未变（0x…）`。

「最近一次操作」会写到 `sd:/config/wifi-bt-ovl/last.txt`，重新呼出菜单、
甚至重启主机后都还在（overlay 每次呼出是新进程，不落盘就会显示 `—`）。
删除该目录即可清空记录。

底部提示为中文：`B 返回`、`A 确定`（libtesla 内置副本已改）。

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

1. **Wi-Fi 射频能否写，取决于会话权限**。1.1.0 在 Ultrahand 下实测可切，
   但若换环境后申请不到 `NifmServiceType_System`，会退回「只写设置项」，
   此时副标题会直接写「射频未变（0x…）」，不会假报成功。
   真遇到这种情况，正确做法是配一个常驻 sysmodule（有系统权限）代为调用 cmd 16。
2. **蓝牙开关的副作用**：关掉后已配对的 Pro 手柄会断开，需要重新开启或改有线。
   掌机模式下用 Joy-Con 一般无影响。
3. **首次使用建议在 emuMMC 里试**，确认行为符合预期再放到 SysMMC。

## 回退

删掉 `sd:/switch/.overlays/wifi-bt-ovl.ovl` 重启即可。
它只写 `sd:/config/wifi-bt-ovl/last.txt` 一个状态文件，不动系统文件。
