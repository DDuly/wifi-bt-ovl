// wifi-bt-ovl —— Tesla/Ultrahand 兼容的无线开关 overlay
// 依赖: libnx (switch-dev), libtesla
// 说明: 主功能走 setsys 飞行模式接口（同时关 Wi-Fi + 蓝牙），稳定可靠。
//       单独关 Wi-Fi 的开关由 USE_NS_WIRELESS 控制，默认关闭，原因见 README。

#define TESLA_INIT_IMPL
#include <tesla.hpp>
#include <switch.h>

// 如果你的 libnx 版本里 ns.h 提供 nsSetWirelessCommunicationEnabled，
// 把下面改成 1 即可获得“只关 Wi-Fi、保留蓝牙”的独立开关。
#define USE_NS_WIRELESS 0

namespace {

Result g_lastRc = 0;

bool getAirplane() {
    bool en = false;
    g_lastRc = setsysGetAirplaneModeEnabled(&en);
    return R_SUCCEEDED(g_lastRc) ? en : false;
}

bool setAirplane(bool en) {
    g_lastRc = setsysSetAirplaneModeEnabled(en);
    return R_SUCCEEDED(g_lastRc);
}

#if USE_NS_WIRELESS
bool getWireless() {
    bool en = false;
    g_lastRc = nsIsWirelessCommunicationEnabled(&en);
    return R_SUCCEEDED(g_lastRc) ? en : false;
}

bool setWireless(bool en) {
    g_lastRc = nsSetWirelessCommunicationEnabled(en);
    return R_SUCCEEDED(g_lastRc);
}
#endif

std::string rcText() {
    if (R_SUCCEEDED(g_lastRc)) return "正常";
    char buf[64];
    snprintf(buf, sizeof(buf), "错误 0x%08X", g_lastRc);
    return buf;
}

} // namespace

class WirelessGui : public tsl::Gui {
public:
    tsl::elm::Element* createUI() override {
        auto frame = new tsl::elm::OverlayFrame("无线开关", "Wi-Fi / 蓝牙");
        auto list  = new tsl::elm::List();

        m_airplane = new tsl::elm::ListItem("飞行模式");
        m_airplane->setClickListener([this](u64 keys) -> bool {
            if (keys & HidNpadButton_A) {
                setAirplane(!getAirplane());
                refresh();
                return true;
            }
            return false;
        });
        list->addItem(m_airplane);

#if USE_NS_WIRELESS
        m_wifi = new tsl::elm::ListItem("Wi-Fi");
        m_wifi->setClickListener([this](u64 keys) -> bool {
            if (keys & HidNpadButton_A) {
                setWireless(!getWireless());
                refresh();
                return true;
            }
            return false;
        });
        list->addItem(m_wifi);
#endif

        m_status = new tsl::elm::ListItem("状态");
        m_status->setClickListener([this](u64 keys) -> bool {
            if (keys & HidNpadButton_A) {
                refresh();
                return true;
            }
            return false;
        });
        list->addItem(m_status);

        auto note = new tsl::elm::CategoryHeader("A 切换 / 飞行模式会同时断开 Wi-Fi 与蓝牙");
        list->addItem(note);

        frame->setContent(list);
        refresh();
        return frame;
    }

    void update() override {
        tsl::Gui::update();
    }

private:
    void refresh() {
        bool air = getAirplane();
        if (m_airplane) m_airplane->setValue(air ? "开" : "关");
#if USE_NS_WIRELESS
        if (m_wifi) m_wifi->setValue(getWireless() ? "开" : "关");
#endif
        if (m_status) m_status->setValue(rcText());
    }

    tsl::elm::ListItem* m_airplane = nullptr;
    tsl::elm::ListItem* m_wifi = nullptr;
    tsl::elm::ListItem* m_status = nullptr;
};

int main(int argc, char** argv) {
    setsysInitialize();
#if USE_NS_WIRELESS
    nsInitialize();
#endif
    int rc = tsl::loop<WirelessGui>(tsl::DefaultOverlayAppletArguments());
#if USE_NS_WIRELESS
    nsExit();
#endif
    setsysExit();
    return rc;
}
