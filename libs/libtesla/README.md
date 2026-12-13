# libtesla（内置副本）

来源：https://github.com/WerWolv/libtesla （master，2023-05-27 版本）
许可证：GPL-2.0（见同目录 LICENSE）

## 为什么内置而不是构建时 clone

1. **改了页脚文案**：libtesla 把底部按键提示写死在头文件里
   （`"\uE0E1  Back     \uE0E0  OK"`，两处：`OverlayFrame::draw` 与 `ListOverlayFrame::draw`），
   没有配置项。本项目把它改成 `"\uE0E1  返回     \uE0E0  确定"`。
   构建时 clone 上游会覆盖这个改动，页脚又变回英文。
2. **构建可复现**：不再依赖构建机的网络与上游仓库状态。

## 改动清单（相对上游）

| 文件 | 位置 | 改动 |
|---|---|---|
| `include/tesla.hpp` | 第 1591、1685 行 | `Back` → `返回`，`OK` → `确定` |

除此之外与上游完全一致，未做任何逻辑修改。

## 升级方式

把上游新版本 `include/tesla.hpp` 覆盖过来后，重新执行同样的替换：

```bash
sed -i 's/\\uE0E1  Back     \\uE0E0  OK/\\uE0E1  返回     \\uE0E0  确定/g' libs/libtesla/include/tesla.hpp
```

`grep -c 返回 libs/libtesla/include/tesla.hpp` 应输出 `2`。
