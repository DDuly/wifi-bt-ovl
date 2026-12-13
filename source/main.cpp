// wifi-bt-ovl —— Tesla / Ultrahand 兼容的无线开关 overlay
//
// 依赖: libnx (switch-dev) + libtesla（已内置在 libs/libtesla，含中文化改动）
//
// ── Wi-Fi 为什么要分两层 ────────────────────────────────────────────────
// 1) set:sys 的「设置项」：cmd 73/74 = Get/SetWirelessLanEnableFlag。
//    这是我们能写的层，但它是持久化设置，系统不会立刻去动射频。
// 2) nifm 的「射频开关」：cmd 16/17 = Set/IsWirelessCommunicationEnabled。
//    这才是真正即时开关 Wi-Fi 的接口，但 libnx 明确标注：
//        nifmSetWirelessCommunicationEnabled()  —  Works only if called from nifm:a or nifm:s.
//    overlay 跑在游戏进程里，只有 nifm:u 权限，所以「写」多半会被拒；
//    「读」（cmd 17）在 nifm:u 下是允许的 —— 正好用来验证设置项有没有真的生效。
//
// 因此本面板的策略是：
//    写设置项 → 等一下 → 用 nifm 读真实射频状态 → 按实测结果报告成功/失败。
// 蓝牙不需要这套：set:sys 的 cmd 89 一写，bt sysmodule 立刻执行，实测有效。
//
// 未做「飞行模式」：set:sys 里并没有 AirplaneMode 命令，系统的飞行模式
// 就是同时关掉 NFC / WLAN / BT 三个标志位，效果上等价于本面板的「全部断开」。

#define TESLA_INIT_IMPL
#include <switch.h>
#include <tesla.hpp>

#include <cstdio>
#include <string>

namespace {

// 最近一次操作的结果，直接存成文本，避免被后续的「读取」覆盖
Result      g_lastRc   = 0;
std::string g_opName   = "—";     // 操作名，如「关闭 Wi-Fi」
std::string g_detail   = "";      // 详细诊断，显示在副标题
bool        g_ok       = false;   // 本次操作是否达到预期

// nifm 会话：优先申请系统权限（能写射频），拿不到就退回用户权限（只能读）
bool   g_nifmReady = false;
Result g_nifmInitRc = 0;
bool   g_canSetRadio = false;     // 是否具备 nifm:s/a（决定射频能否即时切换）

// ── set:sys 设置项 ────────────────────────────────────────────────────
bool readWlanFlag(bool* out) {
    bool en = false;
    Result rc = setsysGetWirelessLanEnableFlag(&en);
    if (R_SUCCEEDED(rc) && out) *out = en;
    return R_SUCCEEDED(rc);
}

bool readBtFlag(bool* out) {
    bool en = false;
    Result rc = setsysGetBluetoothEnableFlag(&en);
    if (R_SUCCEEDED(rc) && out) *out = en;
    return R_SUCCEEDED(rc);
}

// ── nifm 射频层 ───────────────────────────────────────────────────────
bool readRadio(bool* out) {
    if (!g_nifmReady) return false;
    bool en = false;
    Result rc = nifmIsWirelessCommunicationEnabled(&en);
    if (R_SUCCEEDED(rc) && out) *out = en;
    return R_SUCCEEDED(rc);
}

Result writeRadio(bool en) {
    if (!g_canSetRadio) return g_nifmInitRc;
    return nifmSetWirelessCommunicationEnabled(en);
}

std::string hexRc(Result rc) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "0x%08X", (unsigned)rc);
    return std::string(buf);
}

// ── 动作 ──────────────────────────────────────────────────────────────
void actWifi(bool en) {
    g_opName = en ? "开启 Wi-Fi" : "关闭 Wi-Fi";

    Result rcFlag = setsysSetWirelessLanEnableFlag(en);
    Result rcRf   = writeRadio(en);

    // 射频切换不是瞬时的，留一点时间再回读
    svcSleepThread(200'000'000ULL);

    bool radio = false;
    bool radioOk = readRadio(&radio);

    if (R_FAILED(rcFlag)) {
        g_ok = false;
        g_lastRc = rcFlag;
        g_detail = g_opName + "：写设置项失败 " + hexRc(rcFlag);
        return;
    }

    if (radioOk && radio == en) {
        g_ok = true;
        g_lastRc = 0;
        g_detail = g_opName + "：成功（射频已同步）";
    } else if (radioOk) {
        // 设置项写了，但射频没跟着变 —— 典型就是缺 nifm:s 权限
        g_ok = false;
        g_lastRc = R_FAILED(rcRf) ? rcRf : MAKERESULT(Module_Libnx, LibnxError_BadInput);
        g_detail = g_opName + "：设置项已写，射频未变（需系统权限 " + hexRc(g_lastRc) + "）";
    } else {
        g_ok = false;
        g_lastRc = R_FAILED(rcRf) ? rcRf : MAKERESULT(Module_Libnx, LibnxError_BadInput);
        g_detail = g_opName + "：设置项已写，射频读不到 " + hexRc(g_lastRc);
    }
}

void actBt(bool en) {
    g_opName = en ? "开启蓝牙" : "关闭蓝牙";
    Result rc = setsysSetBluetoothEnableFlag(en);
    g_ok = R_SUCCEEDED(rc);
    g_lastRc = rc;
    g_detail = g_ok ? (g_opName + "：成功")
                    : (g_opName + "：失败 " + hexRc(rc));
}

} // namespace

class GuiWireless : public tsl::Gui {
public:
    GuiWireless() = default;

    virtual tsl::elm::Element* createUI() override {
        m_frame = new tsl::elm::OverlayFrame("无线开关", "Wi-Fi / 蓝牙 独立启停");
        auto list = new tsl::elm::List();

        list->addItem(new tsl::elm::CategoryHeader("独立开关"));

        m_wifi = new tsl::elm::ListItem("Wi-Fi", "—");
        m_wifi->setClickListener([](u64 keys) -> bool {
            if (keys & HidNpadButton_A) {
                bool cur = false;
                // 以射频实测为准；读不到就退回设置项
                bool on = readRadio(&cur) ? cur : (readWlanFlag(&cur) ? cur : true);
                actWifi(!on);
                tsl::changeTo<GuiWireless>();
                return true;
            }
            return false;
        });
        list->addItem(m_wifi);

        m_bt = new tsl::elm::ListItem("蓝牙", "—");
        m_bt->setClickListener([](u64 keys) -> bool {
            if (keys & HidNpadButton_A) {
                bool cur = false;
                readBtFlag(&cur);
                actBt(!cur);
                tsl::changeTo<GuiWireless>();
                return true;
            }
            return false;
        });
        list->addItem(m_bt);

        list->addItem(new tsl::elm::CategoryHeader("一键操作"));

        auto* allOff = new tsl::elm::ListItem("全部断开", "关 Wi-Fi + 蓝牙");
        allOff->setClickListener([](u64 keys) -> bool {
            if (keys & HidNpadButton_A) {
                actWifi(false);
                actBt(false);
                g_detail = "已断开：Wi-Fi 与蓝牙";
                tsl::changeTo<GuiWireless>();
                return true;
            }
            return false;
        });
        list->addItem(allOff);

        auto* allOn = new tsl::elm::ListItem("全部开启", "开 Wi-Fi + 蓝牙");
        allOn->setClickListener([](u64 keys) -> bool {
            if (keys & HidNpadButton_A) {
                actWifi(true);
                actBt(true);
                g_detail = "已开启：Wi-Fi 与蓝牙";
                tsl::changeTo<GuiWireless>();
                return true;
            }
            return false;
        });
        list->addItem(allOn);

        list->addItem(new tsl::elm::CategoryHeader("状态"));

        m_status = new tsl::elm::ListItem("最近一次操作", "—");
        m_status->setClickListener([](u64 keys) -> bool {
            if (keys & HidNpadButton_A) {
                tsl::changeTo<GuiWireless>();
                return true;
            }
            return false;
        });
        list->addItem(m_status);

        m_frame->setContent(list);
        refresh();
        return m_frame;
    }

private:
    void refresh() {
        bool wlanFlag = false, radio = false, bt = false;
        bool wlanOk = readWlanFlag(&wlanFlag);
        bool radioOk = readRadio(&radio);
        bool btOk = readBtFlag(&bt);

        // Wi-Fi 显示射频实测值 —— 这才是「Wi-Fi 到底有没有关」的真相
        if (radioOk)
            m_wifi->setValue(radio ? "开" : "关");
        else
            m_wifi->setValue(wlanOk ? (wlanFlag ? "开" : "关") : "读不到");

        m_bt->setValue(btOk ? (bt ? "开" : "关") : "读不到");

        if (g_opName == "—") {
            m_status->setValue("—");
            m_frame->setSubtitle(radioOk ? "Wi-Fi 显示射频实测状态" : "射频状态读不到");
        } else {
            m_status->setValue(g_ok ? "成功" : "失败");
            m_frame->setSubtitle(g_detail);
        }
    }

    tsl::elm::OverlayFrame* m_frame  = nullptr;
    tsl::elm::ListItem* m_wifi       = nullptr;
    tsl::elm::ListItem* m_bt         = nullptr;
    tsl::elm::ListItem* m_status     = nullptr;
};

class OverlayWireless : public tsl::Overlay {
public:
    virtual void initServices() override {
        setsysInitialize();

        // 先申请系统权限（能真正切射频），失败再退回用户权限（只能读）
        g_nifmInitRc = nifmInitialize(NifmServiceType_System);
        if (R_SUCCEEDED(g_nifmInitRc)) {
            g_canSetRadio = true;
            g_nifmReady = true;
        } else {
            Result rcUser = nifmInitialize(NifmServiceType_User);
            g_canSetRadio = false;
            g_nifmReady = R_SUCCEEDED(rcUser);
        }
    }

    virtual void exitServices() override {
        if (g_nifmReady) nifmExit();
        setsysExit();
    }

    virtual std::unique_ptr<tsl::Gui> loadInitialGui() override {
        return initially<GuiWireless>();
    }
};

int main(int argc, char** argv) {
    return tsl::loop<OverlayWireless>(argc, argv);
}
