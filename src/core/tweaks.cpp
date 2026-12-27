#include "tweaks.h"
#include <powrprof.h>
#define MINE L"Software\\Nightsweep"
static constexpr GUID kHigh{0x8c5e7fda, 0xe8bf, 0x4a96, {0x9a, 0x85, 0xa6, 0xe2, 0x3a, 0x8c, 0x63, 0x5c}},
    kBalanced{0x381b4222, 0xf694, 0x41f0, {0x96, 0x85, 0xff, 0x5b, 0xb2, 0x60, 0xdf, 0x2e}};

static bool HasPlan(const GUID& want) {
    GUID g;
    DWORD n = sizeof g;
    for (DWORD i = 0; !PowerEnumerate(nullptr, nullptr, nullptr, ACCESS_SCHEME, i, (UCHAR*)&g, &n); i++, n = sizeof g)
        if (g == want) return true;
    return false;
}

static std::optional<GUID> Plan() {
    GUID* g = nullptr;
    if (PowerGetActiveScheme(nullptr, &g) || !g) return {};
    GUID r = *g;
    LocalFree(g);
    return r;
}

static bool SetPlan(bool high) {
    if (high) {
        auto now = Plan();
        if (now && *now != kHigh)
            RegSetKeyValueW(HKEY_CURRENT_USER, MINE, L"PowerPlan", REG_BINARY, &*now, sizeof(GUID));
        return PowerSetActiveScheme(nullptr, &kHigh) == 0;
    }
    GUID old = kBalanced;
    DWORD n = sizeof old;
    if (RegGetValueW(HKEY_CURRENT_USER, MINE, L"PowerPlan", RRF_RT_REG_BINARY, nullptr, &old, &n) || !HasPlan(old))
        old = kBalanced;
    return PowerSetActiveScheme(nullptr, &old) == 0;
}

uint64_t HibernateSize() {
    wchar_t w[MAX_PATH]{};
    GetWindowsDirectoryW(w, MAX_PATH);
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((std::wstring(w, 3) + L"hiberfil.sys").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return 0;
    FindClose(h);
    return (uint64_t(d.nFileSizeHigh) << 32) | d.nFileSizeLow;
}

std::vector<Tweak> Tweaks() {
    static const wchar_t *bar = L"Software\\Microsoft\\GameBar",
                         *dvr = L"Software\\Microsoft\\Windows\\CurrentVersion\\GameDVR",
                         *store = L"System\\GameConfigStore",
                         *look = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                         *cdm = L"Software\\Microsoft\\Windows\\CurrentVersion\\ContentDeliveryManager",
                         *pow = L"SYSTEM\\CurrentControlSet\\Control\\Power",
                         *edge = L"SOFTWARE\\Policies\\Microsoft\\Edge";
    const HKEY U = HKEY_CURRENT_USER;
    std::vector<Tweak> t;
    if (HasPlan(kHigh))
        t.push_back({"power", "High performance power plan",
                     "Keeps the processor at higher speeds. Uses more electricity and battery.", false, false,
                     [] {
                         auto p = Plan();
                         return p && *p == kHigh;
                     },
                     SetPlan});
    t.push_back({"gamemode", "Game Mode", "Windows gives the game you're playing priority over background work.", true,
                 false, [U] { return RegDword(U, bar, L"AutoGameModeEnabled").value_or(1) != 0; },
                 [U](bool on) { return SetRegDword(U, bar, L"AutoGameModeEnabled", on); }});
    t.push_back({"dvr", "Stop background game recording",
                 "Frees up graphics power. You can't save clips of the last few minutes while it's off.", true, false,
                 [U] {
                     return RegDword(U, dvr, L"AppCaptureEnabled").value_or(1) == 0 ||
                            RegDword(U, store, L"GameDVR_Enabled").value_or(1) == 0;
                 },
                 [U](bool on) {
                     return SetRegDword(U, dvr, L"AppCaptureEnabled", !on) &&
                            SetRegDword(U, store, L"GameDVR_Enabled", !on);
                 }});
    t.push_back({"suggested", "Block surprise app installs", "Stops Windows quietly adding suggested apps and games.",
                 true, false, [U] { return RegDword(U, cdm, L"SilentInstalledAppsEnabled").value_or(1) == 0; },
                 [U](bool on) { return SetRegDword(U, cdm, L"SilentInstalledAppsEnabled", !on); }});
    t.push_back({"glass", "Turn off see-through effects",
                 "Windows and menus become solid. Helps most on older graphics.", false, false,
                 [U] { return RegDword(U, look, L"EnableTransparency").value_or(1) == 0; },
                 [U](bool on) {
                     bool ok = SetRegDword(U, look, L"EnableTransparency", !on);
                     DWORD_PTR r;
                     SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"ImmersiveColorSet",
                                         SMTO_ABORTIFHUNG, 500, &r);
                     return ok;
                 }});
    t.push_back({"motion", "Turn off window animations", "Windows open and close instantly, so the PC feels quicker.",
                 false, false,
                 [] {
                     BOOL b = TRUE;
                     SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &b, 0);
                     return !b;
                 },
                 [](bool on) {
                     ANIMATIONINFO a{sizeof a, on ? 0 : 1};
                     SystemParametersInfoW(SPI_SETANIMATION, sizeof a, &a, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
                     return SystemParametersInfoW(SPI_SETCLIENTAREAANIMATION, 0, (PVOID)(INT_PTR)!on,
                                                  SPIF_UPDATEINIFILE | SPIF_SENDCHANGE) != 0;
                 }});
    t.push_back({"edge", "Stop Edge running in the background",
                 "Edge only runs while you have it open. Edge will say it's managed by your organisation.", false, true,
                 [] {
                     return RegDword(HKEY_LOCAL_MACHINE, edge, L"StartupBoostEnabled") == 0u &&
                            RegDword(HKEY_LOCAL_MACHINE, edge, L"BackgroundModeEnabled") == 0u;
                 },
                 [](bool on) {
                     bool ok = true;
                     for (auto* n : {L"StartupBoostEnabled", L"BackgroundModeEnabled"})
                         ok &= on ? SetRegDword(HKEY_LOCAL_MACHINE, edge, n, 0)
                                  : DelRegValue(HKEY_LOCAL_MACHINE, edge, n);
                     return ok;
                 }});
    t.push_back({"hibernate", "Turn off hibernation",
                 "Deletes the large hibernation file. You lose Hibernate and Fast Startup.", false, true,
                 [] { return RegDword(HKEY_LOCAL_MACHINE, pow, L"HibernateEnabled").value_or(1) == 0; },
                 [](bool on) { return RunHidden(L"powercfg.exe", on ? L"/hibernate off" : L"/hibernate on"); }});
    for (auto& x : t) x.on = x.get();
    return t;
}

bool Apply(Tweak& t, bool on) {
    auto key = W(t.id);
    bool was = t.get();
    if (was == on) {
        t.on = on;
        return true;
    }
    if (!RegDword(HKEY_CURRENT_USER, MINE L"\\Before", key.c_str()))
        SetRegDword(HKEY_CURRENT_USER, MINE L"\\Before", key.c_str(), was);
    bool ok = t.set(on);
    t.on = t.get();
    if (RegDword(HKEY_CURRENT_USER, MINE L"\\Before", key.c_str()) == std::optional<DWORD>(t.on))
        DelRegValue(HKEY_CURRENT_USER, MINE L"\\Before", key.c_str());
    return ok && t.on == on;
}

int Changed(const std::vector<Tweak>& t) {
    int n = 0;
    for (auto& x : t) n += RegDword(HKEY_CURRENT_USER, MINE L"\\Before", W(x.id).c_str()).has_value();
    return n;
}

bool PutBack(std::vector<Tweak>& t) {
    bool ok = true;
    for (auto& x : t)
        if (auto b = RegDword(HKEY_CURRENT_USER, MINE L"\\Before", W(x.id).c_str()))
            ok &= (!x.needsAdmin || IsAdmin()) && Apply(x, *b != 0);
    return ok;
}
