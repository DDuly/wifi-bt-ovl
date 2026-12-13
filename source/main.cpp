// wifi-bt-ovl —— Tesla / Ultrahand 兼容的无线开关 overlay
//
// 依赖: libnx (switch-dev) + libtesla (header-only，只放 include 目录即可)
//
// 接口说明（均已对照 libnx 的 nx/include/switch/services/set.h 核实）：
//   setsysGetWirelessLanEnableFlag / setsysSetWirelessLanEnableFlag   → Wi-Fi 开关
//   setsysGetBluetoothEnableFlag   / setsysSetBluetoothEnableFlag     → 蓝牙开关
// 这两个就是系统「设置」里的无线开关，改完系统界面状态会同步。
//
// 未做「飞行模式」：libnx 目前没有封装 setsys 的 AirplaneMode 命令，
// 飞行模式等价于同时关掉 Wi-Fi + 蓝牙，本面板的「全部断开」就是同一效果。

#define TESLA_INIT_IMPL
#include <switch.h>
#include <tesla.hpp>

#include <cstdio>
#include <string>

namespace {

// 最近一次系统调用的返回码，用于在界面上直接看错误
Result g_lastRc = 0;
std::string g_lastOp = "—";

bool wifiEnabled() {
    bool en = false;
    g_lastRc = setsysGetWirelessLanEnableFlag(&en);
    g_lastOp = "读取 Wi-Fi";
    return R_SUCCEEDED(g_lastRc) && en;
}

bool setWifi(bool en) {
    g_lastRc = setsysSetWirelessLanEnableFlag(en);
    g_lastOp = en ? "开启 Wi-Fi" : "关闭 Wi-Fi";
    return R_SUCCEEDED(g_lastRc);
}

bool btEnabled() {
    bool en = false;
    g_lastRc = setsysGetBluetoothEnableFlag(&en);
    g_lastOp = "读取蓝牙";
    return R_SUCCEEDED(g_lastRc) && en;
}

bool setBt(bool en) {
    g_lastRc = setsysSetBluetoothEnableFlag(en);
    g_lastOp = en ? "开启蓝牙" : "关闭蓝牙";
    return R_SUCCEEDED(g_lastRc);
}

std::string rcText() {
    if (R_SUCCEEDED(g_lastRc)) {
        return g_lastOp + "：成功";
    }
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%s：错误 0x%08X", g_lastOp.c_str(), (unsigned)g_lastRc);
    return std::string(buf);
}

} // namespace

class GuiWireless : public tsl::Gui {
public:
    GuiWireless() = default;

    virtual tsl::elm::Element* createUI() override {
        auto frame = new tsl::elm::OverlayFrame("无线开关", "Wi-Fi / 蓝牙 独立启停");
        auto list  = new tsl::elm::List();

        list->addItem(new tsl::elm::CategoryHeader("独立开关"));

        m_wifi = new tsl::elm::ListItem("Wi-Fi", "");
        m_wifi->setClickListener([this](u64 keys) -> bool {
            if (keys & HidNpadButton_A) {
                setWifi(!wifiEnabled());
                refresh();
                return true;
            }
            return false;
        });
        list->addItem(m_wifi);

        m_bt = new tsl::elm::ListItem("蓝牙", "");
        m_bt->setClickListener([this](u64 keys) -> bool {
            if (keys & HidNpadButton_A) {
                setBt(!btEnabled());
                refresh();
                return true;
            }
            return false;
        });
        list->addItem(m_bt);

        list->addItem(new tsl::elm::CategoryHeader("一键操作"));

        auto* allOff = new tsl::elm::ListItem("全部断开", "关 Wi-Fi + 蓝牙");
        allOff->setClickListener([](u64 keys) -> bool {
            if (keys & HidNpadButton_A) {
                setWifi(false);
                setBt(false);
                tsl::changeTo<GuiWireless>();
                return true;
            }
            return false;
        });
        list->addItem(allOff);

        auto* allOn = new tsl::elm::ListItem("全部开启", "开 Wi-Fi + 蓝牙");
        allOn->setClickListener([](u64 keys) -> bool {
            if (keys & HidNpadButton_A) {
                setWifi(true);
                setBt(true);
                tsl::changeTo<GuiWireless>();
                return true;
            }
            return false;
        });
        list->addItem(allOn);

        list->addItem(new tsl::elm::CategoryHeader("状态"));

        m_status = new tsl::elm::ListItem("最近一次操作", "");
        m_status->setClickListener([this](u64 keys) -> bool {
            if (keys & HidNpadButton_A) {
                refresh();
                return true;
            }
            return false;
        });
        list->addItem(m_status);

        frame->setContent(list);
        refresh();
        return frame;
    }

private:
    void refresh() {
        // 先读状态，再显示：顺序反了会把读操作的返回码盖掉
        bool w = wifiEnabled();
        bool b = btEnabled();
        if (m_wifi) m_wifi->setValue(w ? "开" : "关");
        if (m_bt)   m_bt->setValue(b ? "开" : "关");
        if (m_status) m_status->setValue(rcText());
    }

    tsl::elm::ListItem* m_wifi   = nullptr;
    tsl::elm::ListItem* m_bt     = nullptr;
    tsl::elm::ListItem* m_status = nullptr;
};

class OverlayWireless : public tsl::Overlay {
public:
    // libtesla 启动时已初始化 fs / hid / pl / pmdmnt / hid:sys / set:sys，
    // 这里再 initialize 一次只是加引用计数，配对 exit 是安全的。
    virtual void initServices() override {
        setsysInitialize();
    }

    virtual void exitServices() override {
        setsysExit();
    }

    virtual std::unique_ptr<tsl::Gui> loadInitialGui() override {
        return initially<GuiWireless>();
    }
};

int main(int argc, char** argv) {
    return tsl::loop<OverlayWireless>(argc, argv);
}
