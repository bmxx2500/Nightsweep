// Laptop game mode: stay awake, full power, and games on the fast graphics chip.
#include "laptop.h"
#include <powrprof.h>
#include <algorithm>

#define MODE L"Software\\Nightsweep\\GameMode"
#define BEFORE MODE L"\\GraphicsBefore"
static const wchar_t *kGraphics = L"Software\\Microsoft\\DirectX\\UserGpuPreferences",
                     *kGlobal = L"DirectXUserGlobalSettings";

static bool SetText(const wchar_t* key, const std::wstring& name, const std::wstring& v) {
    return !RegSetKeyValueW(HKEY_CURRENT_USER, key, name.c_str(), REG_SZ, v.c_str(), DWORD(v.size() + 1) * 2);
}

// These settings look like "GpuPreference=2;SwapEffectUpgradeEnable=1;"
std::wstring WithField(const std::wstring& s, const std::wstring& name, const std::wstring& value) {
    std::wstring out;
    for (size_t at = 0; at < s.size();) {
        auto end = std::min(s.find(L';', at), s.size());
        auto part = s.substr(at, end - at);
        if (!part.empty() && !part.starts_with(name + L"=")) out += part + L";";
        at = end + 1;
    }
    return out + name + L"=" + value + L";";
}

static bool Change(const std::wstring& what, const std::wstring& field, const std::wstring& value) {
    auto now = RegText(HKEY_CURRENT_USER, kGraphics, what.c_str()).value_or(L"");
    if ((L";" + now + L";").find(L";" + field + L"=" + value + L";") != now.npos) return true;  // not ours to undo
    if (!RegText(HKEY_CURRENT_USER, BEFORE, what.c_str()) && !SetText(BEFORE, what, now)) return false;
    return SetText(kGraphics, what, WithField(now, field, value));
}

bool UseFastGraphics(const std::wstring& exe) { return Change(exe, L"GpuPreference", L"2"); }

static std::vector<std::wstring> Remembered() {
    std::vector<std::wstring> o;
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, BEFORE, 0, KEY_READ, &k)) return o;
    std::wstring name(16384, 0);
    for (DWORD i = 0;; i++) {
        DWORD n = (DWORD)name.size();
        if (RegEnumValueW(k, i, name.data(), &n, nullptr, nullptr, nullptr, nullptr)) break;
        o.push_back(name.substr(0, n));
    }
    RegCloseKey(k);
    return o;
}

int FastGraphicsCount() {
    auto all = Remembered();
    return (int)std::count_if(all.begin(), all.end(), [](auto& n) { return n != kGlobal; });
}

/* Power. Many newer laptops have no High performance plan, only a power mode on top of Balanced. */

static constexpr GUID kBest{0xded574b5, 0x45a0, 0x4f42, {0x87, 0x37, 0x46, 0x34, 0x5c, 0x09, 0xc2, 0x38}};

template <class F>
static F PowerCall(const char* name) {
    return (F)(void*)GetProcAddress(GetModuleHandleW(L"powrprof.dll"), name);
}

static bool SetPowerMode(const GUID& g) {
    auto f = PowerCall<DWORD(WINAPI*)(GUID)>("PowerSetActiveOverlayScheme");
    return f && f(g) == 0;
}

static std::optional<GUID> PowerMode() {
    auto f = PowerCall<DWORD(WINAPI*)(GUID*)>("PowerGetActualOverlayScheme");
    GUID g{};
    return f && f(&g) == 0 ? std::optional(g) : std::nullopt;
}

bool GameModeOn() { return RegDword(HKEY_CURRENT_USER, MODE, L"On") == 1u; }

bool GameModeStart(std::vector<Tweak>& tweaks) {
    if (GameModeOn()) return true;
    if (!SetRegDword(HKEY_CURRENT_USER, MODE, L"On", 1)) return false;
    bool ok = true, plan = false;
    for (auto& t : tweaks) {
        if (t.id != "power" && t.id != "gamemode" && t.id != "dvr") continue;
        plan |= t.id == "power";
        if (t.get()) continue;
        ok &= Apply(t, true);
        SetRegDword(HKEY_CURRENT_USER, MODE, W("Changed " + t.id).c_str(), 1);
    }
    if (auto now = PowerMode(); !plan && now && *now != kBest) {
        RegSetKeyValueW(HKEY_CURRENT_USER, MODE, L"PowerMode", REG_BINARY, &*now, sizeof(GUID));
        ok &= SetPowerMode(kBest);
    }
    ok &= Change(kGlobal, L"SwapEffectUpgradeEnable", L"1");  // "Optimisations for windowed games"
    return ok;
}

bool GameModeStop(std::vector<Tweak>& tweaks) {
    bool ok = true;
    for (auto& t : tweaks) {
        auto mark = W("Changed " + t.id);
        if (!RegDword(HKEY_CURRENT_USER, MODE, mark.c_str())) continue;
        if (t.get()) ok &= Apply(t, false);
        DelRegValue(HKEY_CURRENT_USER, MODE, mark.c_str());
    }
    GUID old{};
    DWORD n = sizeof old;
    if (!RegGetValueW(HKEY_CURRENT_USER, MODE, L"PowerMode", RRF_RT_REG_BINARY, nullptr, &old, &n)) {
        ok &= SetPowerMode(old);
        DelRegValue(HKEY_CURRENT_USER, MODE, L"PowerMode");
    }
    for (auto& what : Remembered()) {
        auto was = RegText(HKEY_CURRENT_USER, BEFORE, what.c_str()).value_or(L"");
        bool back = true;
        if (!was.empty())
            back = SetText(kGraphics, what, was);
        else if (RegText(HKEY_CURRENT_USER, kGraphics, what.c_str()))
            back = DelRegValue(HKEY_CURRENT_USER, kGraphics, what.c_str());
        if (back) DelRegValue(HKEY_CURRENT_USER, BEFORE, what.c_str());
        ok &= back;
    }
    DelRegValue(HKEY_CURRENT_USER, MODE, L"On");
    return ok;
}

void KeepAwake(bool on) {
    SetThreadExecutionState(on ? ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED : ES_CONTINUOUS);
}

bool OnBattery() {
    SYSTEM_POWER_STATUS s;
    return GetSystemPowerStatus(&s) && s.ACLineStatus == 0;
}

std::vector<std::wstring> GameExes(const std::wstring& folder, std::stop_token st) {
    std::vector<std::pair<uint64_t, std::wstring>> found;
    Walk(folder, st, {}, [&](const FileInfo& f) {
        auto low = Lower(f.path);
        if (!low.ends_with(L".exe") || f.size < 100'000) return;
        for (auto* no :
             {L"redist", L"crash", L"setup", L"install", L"unins", L"report", L"dotnet", L"directx", L"prereq",
              L"easyanticheat", L"battleye", L"beservice", L"cefprocess", L"webhelper", L"\\tools\\", L"\\support\\"})
            if (low.find(no, folder.size()) != low.npos) return;
        found.push_back({f.size, f.path});
    });
    std::sort(found.rbegin(), found.rend());
    std::vector<std::wstring> o;
    for (auto& [size, path] : found)
        if (o.size() < 5) o.push_back(path);  // some games have a launcher and separate DirectX versions
    return o;
}
