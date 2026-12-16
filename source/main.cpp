// wifi-bt-ovl —— Tesla / Ultrahand 兼容的无线开关 overlay
//
// 依赖: libnx (switch-dev) + libtesla（已内置在 libs/libtesla，含中文化改动）
//
// ── Wi-Fi 为什么要分两层 ────────────────────────────────────────────────
// 1) set:sys 的「设置项」：cmd 73/74 = Get/SetWirelessLanEnableFlag。
//    这是持久化设置项，写进去系统不一定会立刻去动射频。
// 2) nifm 的「射频开关」：cmd 16/17 = Set/IsWirelessCommunicationEnabled。
//    这才是真正即时开关 Wi-Fi 的接口。libnx 标注写操作需要 nifm:a / nifm:s，
//    但实测在 Ultrahand 下以 NifmServiceType_System 申请能拿到可写会话，
//    所以本版直接切射频，再用 cmd 17 回读验证，不再是「只写设置项」。
//
// 因此本面板的策略是：
//    写射频 → 写设置项（保持系统 UI 一致） → 等一下 → 回读射频 → 按实测报告。
// 蓝牙不需要这套：set:sys 的 cmd 89 一写，bt sysmodule 立刻执行。
//
// 未做「飞行模式」：set:sys 里并没有 AirplaneMode 命令，系统的飞行模式
// 就是同时关掉 NFC / WLAN / BT 三个标志位，效果上等价于本面板的「全部断开」。

#define TESLA_INIT_IMPL
#include <switch.h>
#include <tesla.hpp>

#include <sys/stat.h>

#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>

namespace {

// 最近一次操作的结果
Result      g_lastRc   = 0;
std::string g_opName   = "—";     // 操作名，如「关闭 Wi-Fi」；"—" 表示还没有记录
std::string g_detail   = "";      // 详细诊断，显示在副标题
bool        g_ok       = false;   // 本次操作是否达到预期

// nifm 会话：优先申请系统权限（能写射频），拿不到就退回用户权限（只能读）
bool   g_nifmReady = false;
Result g_nifmInitRc = 0;
bool   g_canSetRadio = false;     // 是否具备 nifm:s/a（决定射频能否即时切换）

// time 服务，只用于给「最近一次操作」打时间戳；拿不到就不打
bool g_timeReady = false;

constexpr int kUtcOffsetHours = 8;   // 北京时间，无夏令时

// ── 跨进程持久化 ──────────────────────────────────────────────────────
// overlay 每次呼出都是新进程：tesla 的 loop 退出后全局变量全部归零，
// 「最近一次操作」不落盘的话，重新呼出必然显示 "—"。
// 存到 sdmc:/config/wifi-bt-ovl/last.txt，三行：操作名 / 是否成功 / 诊断文本。
constexpr const char* kStateDirUp = "sdmc:/config";
constexpr const char* kStateDir   = "sdmc:/config/wifi-bt-ovl";
constexpr const char* kStatePath  = "sdmc:/config/wifi-bt-ovl/last.txt";

bool ensureSdmc() {
    if (fsdevGetDeviceFileSystem("sdmc") != nullptr) return true;
    return R_SUCCEEDED(fsdevMountSdmc());
}

bool readLine(FILE* f, char* buf, size_t cap) {
    if (!std::fgets(buf, (int)cap, f)) { buf[0] = '\0'; return false; }
    size_t n = std::strlen(buf);
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = '\0';
    return true;
}

void loadState() {
    if (!ensureSdmc()) return;
    FILE* f = std::fopen(kStatePath, "rb");
    if (!f) return;

    char op[128] = {0}, okFlag[8] = {0}, det[512] = {0};
    readLine(f, op, sizeof(op));
    readLine(f, okFlag, sizeof(okFlag));
    readLine(f, det, sizeof(det));
    std::fclose(f);

    if (op[0])     g_opName = op;
    if (okFlag[0]) g_ok     = (okFlag[0] == '1');
    if (det[0])    g_detail = det;
}

void saveState() {
    if (!ensureSdmc()) return;
    (void)mkdir(kStateDirUp, 0777);
    (void)mkdir(kStateDir, 0777);

    FILE* f = std::fopen(kStatePath, "wb");
    if (!f) return;
    std::fprintf(f, "%s\n%d\n%s\n", g_opName.c_str(), g_ok ? 1 : 0, g_detail.c_str());
    std::fclose(f);
}

// ── 时间戳 ────────────────────────────────────────────────────────────
std::string withStamp(const std::string& s) {
    if (!g_timeReady) return s;
    time_t t = time(nullptr);
    if (t <= 0) return s;

    struct tm tmv {};
    if (!gmtime_r(&t, &tmv)) return s;

    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", (tmv.tm_hour + kUtcOffsetHours) % 24, tmv.tm_min);
    return std::string(buf) + "｜" + s;
}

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

// ── 动作（只更新全局状态，不落盘，由调用方统一 saveState） ─────────────
bool actWifi(bool en) {
    g_opName = en ? "开启 Wi-Fi" : "关闭 Wi-Fi";

    // 先切射频，再写设置项，让系统设置界面与实况保持一致
    Result rcRf   = writeRadio(en);
    Result rcFlag = setsysSetWirelessLanEnableFlag(en);

    // 射频切换不是瞬时的，留一点时间再回读
    svcSleepThread(200'000'000ULL);

    bool radio = false;
    bool radioOk = readRadio(&radio);

    if (radioOk && radio == en) {
        g_ok = true;
        g_lastRc = 0;
        g_detail = withStamp(g_opName + "：成功（射频已同步）");
        return true;
    }

    g_ok = false;
    g_lastRc = R_FAILED(rcRf) ? rcRf : (R_FAILED(rcFlag) ? rcFlag
                               : MAKERESULT(Module_Libnx, LibnxError_BadInput));

    if (radioOk) {
        // 射频读得到但没跟着变 —— 会走到这里说明 nifm 写被拒
        g_detail = withStamp(g_opName + "：射频未变（" + hexRc(g_lastRc) + "）");
    } else if (R_FAILED(rcFlag)) {
        g_detail = withStamp(g_opName + "：写设置项失败 " + hexRc(rcFlag));
    } else {
        g_detail = withStamp(g_opName + "：射频读不到 " + hexRc(g_lastRc));
    }
    return false;
}

bool actBt(bool en) {
    g_opName = en ? "开启蓝牙" : "关闭蓝牙";
    Result rc = setsysSetBluetoothEnableFlag(en);
    g_ok = R_SUCCEEDED(rc);
    g_lastRc = rc;
    g_detail = withStamp(g_ok ? (g_opName + "：成功")
                              : (g_opName + "：失败 " + hexRc(rc)));
    return g_ok;
}

void actAll(bool en) {
    bool wifiOk = actWifi(en);
    bool btOk   = actBt(en);

    g_opName = en ? "全部开启" : "全部断开";
    g_ok     = wifiOk && btOk;
    g_detail = withStamp(std::string(en ? "全部开启：" : "全部断开：") +
                         "Wi-Fi " + (wifiOk ? "成功" : "失败") +
                         "，蓝牙 " + (btOk ? "成功" : "失败"));
}

} // namespace

// 注意：这里不能用 tsl::changeTo<GuiWireless>() 来刷新界面。
// tesla 的 changeTo 是「压栈」不是「替换」：每次 A 键都 push 一个新 Gui，
// 按 B 走 goBack() 只是 pop 回上一层的旧 Gui —— 而旧 Gui 的 m_value 还是
// 操作前的文字，于是 B 一返回就出现「显示开/关翻回旧值、实际开关没动」。
// 正确做法是在同一个 Gui 内调 refresh() 原地更新各 ListItem 的 value。
class GuiWireless : public tsl::Gui {
public:
    GuiWireless() = default;

    virtual tsl::elm::Element* createUI() override {
        m_frame = new tsl::elm::OverlayFrame("无线开关", "Wi-Fi / 蓝牙 独立启停");
        auto list = new tsl::elm::List();

        list->addItem(new tsl::elm::CategoryHeader("独立开关"));

        m_wifi = new tsl::elm::ListItem("Wi-Fi", "—");
        m_wifi->setClickListener([this](u64 keys) -> bool {
            if (keys & HidNpadButton_A) {
                bool cur = false;
                // 以射频实测为准；读不到就退回设置项
                bool on = readRadio(&cur) ? cur : (readWlanFlag(&cur) ? cur : true);
                actWifi(!on);
                saveState();
                refresh();          // 原地刷新，不要 changeTo —— 见类顶部注释
                return true;
            }
            return false;
        });
        list->addItem(m_wifi);

        m_bt = new tsl::elm::ListItem("蓝牙", "—");
        m_bt->setClickListener([this](u64 keys) -> bool {
            if (keys & HidNpadButton_A) {
                bool cur = false;
                readBtFlag(&cur);
                actBt(!cur);
                saveState();
                refresh();
                return true;
            }
            return false;
        });
        list->addItem(m_bt);

        list->addItem(new tsl::elm::CategoryHeader("一键操作"));

        auto* allOff = new tsl::elm::ListItem("全部断开", "关 Wi-Fi + 蓝牙");
        allOff->setClickListener([this](u64 keys) -> bool {
            if (keys & HidNpadButton_A) {
                actAll(false);
                saveState();
                refresh();
                return true;
            }
            return false;
        });
        list->addItem(allOff);

        auto* allOn = new tsl::elm::ListItem("全部开启", "开 Wi-Fi + 蓝牙");
        allOn->setClickListener([this](u64 keys) -> bool {
            if (keys & HidNpadButton_A) {
                actAll(true);
                saveState();
                refresh();
                return true;
            }
            return false;
        });
        list->addItem(allOn);

        list->addItem(new tsl::elm::CategoryHeader("状态"));

        m_status = new tsl::elm::ListItem("最近一次操作", "—");
        m_status->setClickListener([this](u64 keys) -> bool {
            if (keys & HidNpadButton_A) {
                refresh();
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

        // 时间戳不是必需品，拿不到就让 detail 保持原样
        g_timeReady = R_SUCCEEDED(timeInitialize());

        // 把上一次会话的「最近一次操作」读回来
        loadState();
    }

    virtual void exitServices() override {
        if (g_timeReady) timeExit();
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
