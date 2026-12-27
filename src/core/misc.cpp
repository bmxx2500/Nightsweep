// Extras: Windows look and feel, a turn-off timer and a battery report.
#include "misc.h"
#include <shellapi.h>
#include <shlobj.h>
#include <algorithm>

#define VALUES L"Software\\Nightsweep\\BeforeValue"
#define TIMER L"Software\\Nightsweep\\Timer"
static const wchar_t *kExplorer = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced",
                     *kLook = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     *kMenu = L"Software\\Classes\\CLSID\\{86ca1aa0-34aa-4e8b-a509-50c905bae2a2}";

static void Tell(const wchar_t* what) {
    DWORD_PTR r;
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)what, SMTO_ABORTIFHUNG, 300, &r);
}

static bool Windows11() {
    auto b = RegText(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"CurrentBuildNumber");
    return b && _wtoi(b->c_str()) >= 22000;
}

// One number in Explorer's settings: "on" and "off" are its two values, and "usual" is what Windows assumes if it's
// not there
static Tweak Explorer(const char* id, const char* name, const char* about, const wchar_t* value, DWORD on, DWORD off,
                      DWORD usual, const wchar_t* key = kExplorer) {
    return {id,
            name,
            about,
            false,
            false,
            [=] { return RegDword(HKEY_CURRENT_USER, key, value).value_or(usual) == on; },
            [=](bool x) {
                // Some of these have more than two values, so put back the exact one that was there
                auto was = RegDword(HKEY_CURRENT_USER, key, value);
                auto mine = W(id);
                if (x && was && *was != on) SetRegDword(HKEY_CURRENT_USER, VALUES, mine.c_str(), *was);
                auto old = RegDword(HKEY_CURRENT_USER, VALUES, mine.c_str()).value_or(off);
                bool ok = SetRegDword(HKEY_CURRENT_USER, key, value, x ? on : old == on ? off : old);
                SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
                Tell(L"TraySettings");
                return ok;
            }};
}

std::vector<Tweak> MiscTweaks() {
    std::vector<Tweak> t;
    t.push_back({"dark", "Dark mode", "Makes Windows and the apps that support it dark.", false, false,
                 [] {
                     return RegDword(HKEY_CURRENT_USER, kLook, L"AppsUseLightTheme").value_or(1) == 0 &&
                            RegDword(HKEY_CURRENT_USER, kLook, L"SystemUsesLightTheme").value_or(1) == 0;
                 },
                 [](bool on) {
                     bool ok = SetRegDword(HKEY_CURRENT_USER, kLook, L"AppsUseLightTheme", !on) &&
                               SetRegDword(HKEY_CURRENT_USER, kLook, L"SystemUsesLightTheme", !on);
                     Tell(L"ImmersiveColorSet");
                     return ok;
                 }});
    t.push_back(
        {"mouse", "Turn off mouse acceleration",
         "The pointer moves the same distance however fast you move. Many players prefer it for aiming.", false, false,
         [] {
             int m[3]{};
             return SystemParametersInfoW(SPI_GETMOUSE, 0, m, 0) && m[2] == 0;
         },
         [](bool on) {
             int off[3]{0, 0, 0}, usual[3]{6, 10, 1};
             return SystemParametersInfoW(SPI_SETMOUSE, 0, on ? off : usual, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE) != 0;
         }});
    t.push_back(
        {"sticky", "Turn off the Sticky Keys shortcut", "Pressing Shift five times won't interrupt your game any more.",
         false, false,
         [] {
             STICKYKEYS k{sizeof k, 0};
             return SystemParametersInfoW(SPI_GETSTICKYKEYS, sizeof k, &k, 0) && !(k.dwFlags & SKF_HOTKEYACTIVE);
         },
         [](bool on) {
             STICKYKEYS k{sizeof k, 0};
             if (!SystemParametersInfoW(SPI_GETSTICKYKEYS, sizeof k, &k, 0)) return false;
             k.dwFlags = on ? k.dwFlags & ~SKF_HOTKEYACTIVE : k.dwFlags | SKF_HOTKEYACTIVE;
             return SystemParametersInfoW(SPI_SETSTICKYKEYS, sizeof k, &k, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE) != 0;
         }});
    t.push_back(Explorer("endings", "Show file name endings",
                         "Shows .exe, .pdf and so on, which makes fake files easier to spot.", L"HideFileExt", 0, 1,
                         1));
    t.push_back(Explorer("hidden", "Show hidden files", "Shows files and folders that Windows normally hides.",
                         L"Hidden", 1, 2, 2));
    t.push_back(Explorer("thispc", "Open File Explorer at This PC", "Shows your drives first instead of recent files.",
                         L"LaunchTo", 1, 2, 2));
    t.push_back(Explorer("compact", "Compact file lists", "Fits more files on the screen in File Explorer.",
                         L"UseCompactMode", 1, 0, 0));
    t.push_back(Explorer("shake", "Stop windows hiding when you shake one",
                         "Dragging a window quickly won't minimise the others.", L"DisallowShaking", 1, 0, 0));
    t.push_back(Explorer("taskview", "Hide the Task view button", "Frees up space on the taskbar.",
                         L"ShowTaskViewButton", 0, 1, 1));
    t.push_back(Explorer("search", "Hide the taskbar search box", "You can still press the Windows key and type.",
                         L"SearchboxTaskbarMode", 0, 2, 2, L"Software\\Microsoft\\Windows\\CurrentVersion\\Search"));
    static const wchar_t* cdm = L"Software\\Microsoft\\Windows\\CurrentVersion\\ContentDeliveryManager";
    t.push_back(Explorer("tips", "Turn off Windows tips",
                         "Stops tips and suggestions popping up while you use your PC.",
                         L"SubscribedContent-338389Enabled", 0, 1, 1, cdm));
    t.push_back(Explorer("adid", "Turn off your advertising ID", "Apps can't use it to show you personalised adverts.",
                         L"Enabled", 0, 1, 1, L"Software\\Microsoft\\Windows\\CurrentVersion\\AdvertisingInfo"));
    if (!Windows11()) return t;
    t.push_back(Explorer("left", "Move the taskbar buttons to the left", "Puts Start back in the corner.", L"TaskbarAl",
                         0, 1, 1));
    t.push_back(Explorer("seconds", "Show seconds on the clock", "Adds seconds to the taskbar clock.",
                         L"ShowSecondsInSystemClock", 1, 0, 0));
    static const std::wstring dev = std::wstring(kExplorer) + L"\\TaskbarDeveloperSettings";
    t.push_back(Explorer("endtask", "Add End task to the taskbar",
                         "Right-click a frozen app on the taskbar to force it to close.", L"TaskbarEndTask", 1, 0, 0,
                         dev.c_str()));
    t.push_back(Explorer("startads", "Turn off suggestions in Start", "Stops Start recommending apps and tips.",
                         L"Start_IrisRecommendations", 0, 1, 1));
    t.push_back(
        {"menu", "Use the full right-click menu",
         "Skips \"Show more options\". Sign out and back in to see the change.", false, false,
         [] { return RegText(HKEY_CURRENT_USER, std::wstring(kMenu) + L"\\InprocServer32", nullptr).has_value(); },
         [](bool on) {
             if (!on) return RegDeleteTreeW(HKEY_CURRENT_USER, kMenu) == 0;
             return RegSetKeyValueW(HKEY_CURRENT_USER, (std::wstring(kMenu) + L"\\InprocServer32").c_str(), nullptr,
                                    REG_SZ, L"", 2) == 0;
         }});
    return t;
}

/* Turn-off timer */

static bool MayShutDown() {
    HANDLE h;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &h)) return false;
    TOKEN_PRIVILEGES p{1, {{{}, SE_PRIVILEGE_ENABLED}}};
    bool ok = LookupPrivilegeValueW(nullptr, SE_SHUTDOWN_NAME, &p.Privileges[0].Luid) &&
              AdjustTokenPrivileges(h, FALSE, &p, 0, nullptr, nullptr) && GetLastError() == ERROR_SUCCESS;
    CloseHandle(h);
    return ok;
}

bool ShutdownIn(int minutes) {
    if (minutes < 1 || minutes > 24 * 60 || !MayShutDown()) return false;
    wchar_t say[] = L"The timer you set in Nightsweep is turning off this PC.";
    // Not forced, so an app with unsaved work can still ask you to save it
    if (!InitiateSystemShutdownExW(nullptr, say, minutes * 60, FALSE, FALSE,
                                   SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_FLAG_PLANNED))
        return false;
    HKEY k;  // this key disappears by itself when you sign out, so an old timer is never shown
    uint64_t end = NowTicks() + uint64_t(minutes) * 60 * 10'000'000;
    if (!RegCreateKeyExW(HKEY_CURRENT_USER, TIMER, 0, nullptr, REG_OPTION_VOLATILE, KEY_SET_VALUE, nullptr, &k,
                         nullptr)) {
        RegSetValueExW(k, L"End", 0, REG_QWORD, (BYTE*)&end, sizeof end);
        RegCloseKey(k);
    }
    return true;
}

bool StopShutdown() {
    bool ok = MayShutDown() && (AbortSystemShutdownW(nullptr) || GetLastError() == ERROR_NO_SHUTDOWN_IN_PROGRESS);
    if (ok) RegDeleteTreeW(HKEY_CURRENT_USER, TIMER);
    return ok;
}

int ShutdownSecondsLeft() {
    uint64_t end = 0, now = NowTicks();
    DWORD n = sizeof end;
    if (RegGetValueW(HKEY_CURRENT_USER, TIMER, L"End", RRF_RT_REG_QWORD, nullptr, &end, &n) || end <= now) return 0;
    return int((end - now) / 10'000'000);
}

bool BatteryReport(std::stop_token st) {
    auto dir = Env(L"LOCALAPPDATA") + L"\\Nightsweep", file = dir + L"\\battery-report.html";
    CreateDirectoryW(dir.c_str(), nullptr);
    return RunHidden(L"powercfg.exe", L"/batteryreport /output \"" + file + L"\"", st) && Open(file);
}
