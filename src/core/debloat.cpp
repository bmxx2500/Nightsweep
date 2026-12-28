// Debloat: apps that come with Windows or the PC, and removing them the way Windows itself does.
//
// Left out on purpose, because other things rely on them: the Store and its installer, Windows Security, WebView2,
// picture and video formats, Xbox sign-in (many games need it), Photos, Calculator, Notepad, Snipping Tool, Terminal
// and anything Windows marks as part of the system.
#include "debloat.h"
#include <unknwn.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Management.Deployment.h>
#include <winrt/Windows.Storage.h>
#include <shellapi.h>
#include <wscapi.h>
#include <thread>

using enum AppGroup;
#define MS(name) L##name L"_8wekyb3d8bbwe"
#define HP(name) L"AD2F1837." L##name L"_v10z8vjag6ke6"

const std::vector<BuiltIn> kBuiltIn = {
    {"Xbox Game Bar",
     "The Win+G overlay for recording clips and checking performance.",
     Xbox,
     true,
     {MS("Microsoft.XboxGamingOverlay"), MS("Microsoft.XboxGameOverlay"), MS("Microsoft.XboxSpeechToTextOverlay")},
     "Win+G and clip recording stop working. Background recording is switched off too, so games don't look for it. "
     "Some PCs still show a \"ms-gamingoverlay\" message in games afterwards. Getting Game Bar back stops it."},
    {"Xbox",
     "The Xbox app, used for Game Pass.",
     Xbox,
     false,
     {MS("Microsoft.GamingApp")},
     "You need this app to install or play Game Pass games."},
    {"Xbox Console Companion", "The older Xbox app.", Xbox, true, {MS("Microsoft.XboxApp")}, nullptr, true},
    {"Solitaire Collection", "Card games with adverts.", Xbox, true, {MS("Microsoft.MicrosoftSolitaireCollection")}},
    {"Candy Crush Saga", "A game some PCs come with.", Xbox, true, {L"king.com.CandyCrushSaga_kgqvnymyfvs32"}},
    {"Candy Crush Soda Saga", "A game some PCs come with.", Xbox, true, {L"king.com.CandyCrushSodaSaga_kgqvnymyfvs32"}},

    {"Copilot", "Microsoft's AI assistant app.", Extras, true, {MS("Microsoft.Copilot")}},
    {"Microsoft 365 Copilot",
     "A launcher for Office. Word, Excel and your files aren't affected.",
     Extras,
     true,
     {MS("Microsoft.MicrosoftOfficeHub")}},
    {"Cortana",
     "The old voice assistant, which no longer works.",
     Extras,
     true,
     {MS("Microsoft.549981C3F5F10")},
     nullptr,
     true},
    {"News", "Headlines from MSN.", Extras, true, {MS("Microsoft.BingNews")}},
    {"Bing Search", "Adds web results to Start menu searches.", Extras, true, {MS("Microsoft.BingSearch")}},
    {"Widgets",
     "The news and weather board on the taskbar.",
     Extras,
     false,
     {L"MicrosoftWindows.Client.WebExperience_cw5n1h2txyewy"}},
    {"Tips", "Suggestions for using Windows.", Extras, true, {MS("Microsoft.Getstarted")}, nullptr, true},
    {"Feedback Hub", "Sends feedback about Windows to Microsoft.", Extras, true, {MS("Microsoft.WindowsFeedbackHub")}},
    {"Microsoft Defender app",
     "An extra app for Microsoft 365 subscribers. Your antivirus is separate and stays on.",
     Extras,
     false,
     {MS("Microsoft.6365217CE6EB4")}},
    {"Dev Home",
     "A dashboard for programmers that Microsoft has retired.",
     Extras,
     true,
     {MS("Microsoft.Windows.DevHome")},
     nullptr,
     true},
    {"People", "An old contacts app.", Extras, true, {MS("Microsoft.People")}, nullptr, true},
    {"Mail and Calendar",
     "The old mail app, replaced by Outlook.",
     Extras,
     false,
     {MS("microsoft.windowscommunicationsapps")},
     "Its accounts are removed from this PC. Mail kept online stays there, but anything saved only in the app is lost.",
     true},
    {"Outlook (new)",
     "The free mail app. The Outlook that comes with Office is separate.",
     Extras,
     false,
     {MS("Microsoft.OutlookForWindows")}},
    {"Microsoft Teams",
     "Chat and video calls.",
     Extras,
     false,
     {MS("MSTeams")},
     "Work and school Teams use the same app, so keep it if you need either."},
    {"Skype",
     "The old calling app, which has closed down.",
     Extras,
     true,
     {L"Microsoft.SkypeApp_kzf8qxf38zg5c"},
     nullptr,
     true},
    {"LinkedIn", "A shortcut to the LinkedIn website.", Extras, true, {L"7EE7776C.LinkedInforWindows_w1wdnht996qgy"}},
    {"Clipchamp", "A video editor.", Extras, false, {L"Clipchamp.Clipchamp_yxz26nhyzhsrt"}},
    {"Whiteboard", "A shared drawing board.", Extras, true, {MS("Microsoft.Whiteboard")}},
    {"To Do", "Task lists.", Extras, false, {MS("Microsoft.Todos")}},
    {"OneNote for Windows 10",
     "The old notes app.",
     Extras,
     false,
     {MS("Microsoft.Office.OneNote")},
     "Notes that haven't synced to your Microsoft account are lost.",
     true},
    {"Power Automate", "Automates repeated tasks.", Extras, true, {MS("Microsoft.PowerAutomateDesktop")}},
    {"Microsoft Family", "Parental controls.", Extras, false, {MS("MicrosoftCorporationII.MicrosoftFamily")}},
    {"Maps", "The old maps app.", Extras, true, {MS("Microsoft.WindowsMaps")}, nullptr, true},
    {"Films & TV", "The old video player and shop.", Extras, false, {MS("Microsoft.ZuneVideo")}, nullptr, true},
    {"3D Viewer", "Opens 3D models.", Extras, true, {MS("Microsoft.Microsoft3DViewer")}, nullptr, true},
    {"Paint 3D",
     "The 3D version of Paint. Normal Paint stays.",
     Extras,
     true,
     {MS("Microsoft.MSPaint")},
     nullptr,
     true},
    {"Mixed Reality Portal",
     "For Windows VR headsets that are no longer supported.",
     Extras,
     true,
     {MS("Microsoft.MixedReality.Portal")},
     nullptr,
     true},

    {"Phone Link", "Shows your phone's messages, calls and photos.", Tools, false, {MS("Microsoft.YourPhone")}},
    {"Media Player", "Plays music and videos.", Tools, false, {MS("Microsoft.ZuneMusic")}},
    {"Weather", "Forecasts.", Tools, false, {MS("Microsoft.BingWeather")}},
    {"Clock", "Alarms, timers and focus sessions.", Tools, false, {MS("Microsoft.WindowsAlarms")}},
    {"Camera",
     "Takes pictures with your webcam. Video calls don't need it.",
     Tools,
     false,
     {MS("Microsoft.WindowsCamera")}},
    {"Sound Recorder",
     "Records from your microphone.",
     Tools,
     false,
     {MS("Microsoft.WindowsSoundRecorder")},
     "Recordings kept inside the app may be deleted with it."},
    {"Sticky Notes",
     "Notes on your desktop.",
     Tools,
     false,
     {MS("Microsoft.MicrosoftStickyNotes")},
     "Notes that haven't synced to your Microsoft account are lost."},
    {"Quick Assist",
     "Lets someone you trust help you over the internet.",
     Tools,
     false,
     {MS("MicrosoftCorporationII.QuickAssist")}},
    {"Get Help",
     "Microsoft support.",
     Tools,
     false,
     {MS("Microsoft.GetHelp")},
     "Windows' own troubleshooters open in this app."},

    {"HP app", "HP's help, registration and offers.", Maker, true, {HP("myHP")}},
    {"HP QuickDrop", "Sends files between your phone and PC.", Maker, true, {HP("HPQuickDrop")}},
    {"HP Privacy Settings", "Chooses what HP collects.", Maker, false, {HP("HPPrivacySettings")}},
    {"HP Energy Star", "Information about energy ratings.", Maker, true, {HP("HPInc.EnergyStar")}},
    {"HP Smart",
     "Sets up HP printers and scans.",
     Maker,
     false,
     {HP("HPPrinterControl")},
     "You may need it to set up or scan with an HP printer."},
    {"HP Hardware Diagnostics",
     "Tests your PC's parts for faults.",
     Maker,
     false,
     {HP("HPPCHardwareDiagnosticsWindows")}},
    {"HP Support Assistant",
     "Installs HP driver and BIOS updates.",
     Maker,
     false,
     {HP("HPSupportAssistant")},
     "It keeps your HP drivers and BIOS up to date, including security fixes."},
    {"OMEN Gaming Hub",
     "Controls fans, lighting and performance modes on HP gaming PCs.",
     Maker,
     false,
     {HP("OMENCommandCenter")},
     "You can't change fan, lighting or performance modes without it."}};

namespace deploy = winrt::Windows::Management::Deployment;

// Windows' app tools can't be waited for on an ordinary interface thread, so they get one of their own.
template <class F>
static void OnOwnThread(F f) {
    std::thread([&] {
        winrt::init_apartment();
        f();
        winrt::clear_factory_cache();
        winrt::uninit_apartment();
    }).join();
}

static auto Packages(const deploy::PackageManager& pm, const std::wstring& family) {
    return pm.FindPackagesForUser(L"", family);  // "" is the current account
}

bool HasFamily(const std::wstring& family) {
    bool found = false;
    OnOwnThread([&] {
        try {
            for (auto&& p : Packages(deploy::PackageManager(), family)) found |= p != nullptr;
        } catch (const winrt::hresult_error&) {
        }
    });
    return found;
}

std::vector<FoundApp> FindBuiltIn(std::stop_token st) {
    std::vector<FoundApp> out;
    OnOwnThread([&] {
        try {
            deploy::PackageManager pm;
            for (auto& b : kBuiltIn) {
                if (st.stop_requested()) return;
                FoundApp f{&b};
                bool any = false;
                for (auto* family : b.parts)
                    for (auto&& p : Packages(pm, family)) {
                        if (p.SignatureKind() == winrt::Windows::ApplicationModel::PackageSignatureKind::System)
                            continue;
                        any = true;
                        try {
                            Walk(std::wstring(p.InstalledLocation().Path()), st, {},
                                 [&](const FileInfo& i) { f.size += i.size; });
                        } catch (const winrt::hresult_error&) {
                        }  // no size, but it can still be removed
                    }
                if (any) out.push_back(f);
            }
        } catch (const winrt::hresult_error&) {
        }
    });
    return out;
}

static std::string RemoveOnce(const std::wstring& family, bool& system) {
    std::string why;
    OnOwnThread([&] {
        try {
            deploy::PackageManager pm;
            std::vector<winrt::hstring> names;
            for (auto&& p : Packages(pm, family)) {
                if (p.SignatureKind() == winrt::Windows::ApplicationModel::PackageSignatureKind::System) {
                    system = true;
                    why = "It's part of Windows.";
                    return;
                }
                names.push_back(p.Id().FullName());
            }
            for (auto& n : names) {
                auto r = pm.RemovePackageAsync(n).get();
                if (FAILED(r.ExtendedErrorCode())) {
                    why = U8(r.ErrorText());
                    if (why.empty()) why = U8(winrt::hresult_error(r.ExtendedErrorCode()).message());
                }
            }
        } catch (const winrt::hresult_error& e) {
            why = U8(e.message());
            if (why.empty()) why = "Windows didn't say why.";
        }
    });
    return why;
}

// Windows can refuse for a moment while it's still busy with the same app, so give it another chance
std::string RemoveFamily(const std::wstring& family) {
    for (int tries = 1;; tries++) {
        bool system = false;
        auto why = RemoveOnce(family, system);
        if (why.empty() || system || tries == 3 || !HasFamily(family)) return why;
        Sleep(1500);
    }
}

// PC makers' helper programs can ask Windows to put an app back while it's still being removed
std::string RemoveForGood(const std::wstring& family) {
    for (int tries = 0; tries < 3; tries++) {
        if (auto why = RemoveFamily(family); HasFamily(family) && !why.empty()) return why;
        bool back = false;
        for (int i = 0; i < 12 && !back; i++) {
            Sleep(250);
            back = HasFamily(family);
        }
        if (!back) return "";
    }
    return "Another program on your PC keeps putting it back.";
}

#define REMOVED L"Software\\Nightsweep\\Removed"

std::string RemoveBuiltIn(const BuiltIn& b) {
    bool known = false;
    for (auto& k : kBuiltIn) known |= &k == &b;
    if (!known) return "It isn't on the list of apps that are safe to remove.";
    std::string why;
    for (auto* family : b.parts)
        if (auto w = b.group == Maker ? RemoveForGood(family) : RemoveFamily(family); !w.empty()) why = w;
    if (HasFamily(b.parts[0])) return why.empty() ? "Windows kept it." : why;
    SetRegDword(HKEY_CURRENT_USER, REMOVED, b.parts[0], 1);
    return "";  // an overlay's helper staying behind does no harm
}

std::vector<const BuiltIn*> RemovedApps() {
    std::vector<const BuiltIn*> o;
    for (auto& b : kBuiltIn)
        if (RegDword(HKEY_CURRENT_USER, REMOVED, b.parts[0])) {
            if (HasFamily(b.parts[0]))
                DelRegValue(HKEY_CURRENT_USER, REMOVED, b.parts[0]);  // it's back
            else
                o.push_back(&b);
        }
    return o;
}

bool GetBack(const BuiltIn& b) { return Open(std::wstring(L"ms-windows-store://pdp/?PFN=") + b.parts[0]); }

/* Edge */

static std::wstring EdgeFolder() { return Env(L"ProgramFiles(x86)") + L"\\Microsoft\\Edge\\Application"; }

bool HasEdge() { return GetFileAttributesW((EdgeFolder() + L"\\msedge.exe").c_str()) != INVALID_FILE_ATTRIBUTES; }

bool OtherBrowser() {
    for (auto root : {HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER})
        for (auto& k : RegSubkeys(root, L"SOFTWARE\\Clients\\StartMenuInternet")) {
            auto n = Lower(k);
            if (n.find(L"edge") == n.npos && n.find(L"iexplore") == n.npos) return true;
        }
    return false;
}

// Uses Edge's own uninstaller. Outside the EU it refuses unless this value is set, so set it and then put it back.
// WebView2, which other programs need, is separate and stays.
std::string RemoveEdge(std::stop_token st) {
    if (!IsAdmin()) return "It needs administrator access.";
    std::wstring setup;
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((EdgeFolder() + L"\\*").c_str(), &d);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            auto p = EdgeFolder() + L"\\" + d.cFileName + L"\\Installer\\setup.exe";
            if (iswdigit(d.cFileName[0]) && GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) setup = p;
        } while (FindNextFileW(h, &d));
        FindClose(h);
    }
    if (setup.empty()) return "Its uninstaller is missing.";
    const wchar_t *key = L"SOFTWARE\\WOW6432Node\\Microsoft\\EdgeUpdateDev", *value = L"AllowUninstall";
    bool had = RegText(HKEY_LOCAL_MACHINE, key, value).has_value();
    if (!had && RegSetKeyValueW(HKEY_LOCAL_MACHINE, key, value, REG_SZ, L"", sizeof(wchar_t)))
        return "Windows didn't allow the change it needs.";
    std::wstring cmd =
        L"\"" + setup + L"\" --uninstall --msedge --channel=stable --system-level --verbose-logging --force-uninstall";
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    bool ran = CreateProcessW(setup.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi);
    DWORD code = 0;
    if (ran) {
        for (int i = 0; i < 900 && WaitForSingleObject(pi.hProcess, 200) == WAIT_TIMEOUT && !st.stop_requested(); i++) {
        }
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    for (int i = 0; i < 25 && HasEdge() && !st.stop_requested(); i++) Sleep(200);
    if (!had) DelRegValue(HKEY_LOCAL_MACHINE, key, value);
    if (!ran) return "Its uninstaller didn't open.";
    if (HasEdge()) return "Its uninstaller refused (code " + std::to_string(code) + ").";
    SetRegDword(HKEY_CURRENT_USER, REMOVED, L"Edge", 1);
    return "";
}

bool EdgeRemoved() {
    if (!RegDword(HKEY_CURRENT_USER, REMOVED, L"Edge")) return false;
    if (HasEdge()) DelRegValue(HKEY_CURRENT_USER, REMOVED, L"Edge");
    return !HasEdge();
}

bool HasOneDrive() {
    const std::wstring key = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\OneDriveSetup.exe";
    return RegText(HKEY_CURRENT_USER, key, L"DisplayName") ||
           RegText(HKEY_LOCAL_MACHINE, key, L"DisplayName", KEY_WOW64_64KEY);
}

/* Ordinary programs */

static bool HasWords(const std::string& text, const std::string& words) {
    auto letter = [&](size_t i) { return i < text.size() && isalnum((unsigned char)text[i]); };
    for (size_t i = text.find(words); i != text.npos; i = text.find(words, i + 1))
        if (!(i && letter(i - 1)) && !letter(i + words.size())) return true;
    return false;
}

Bloat IsBloat(const Program& p) {
    auto lower = [](const std::string& s) { return U8(Lower(W(s))); };
    auto name = lower(p.name), maker = lower(p.maker);
    for (auto* k : {"mcafee",
                    "norton",
                    "avast",
                    "avg",
                    "avira",
                    "bitdefender",
                    "kaspersky",
                    "eset",
                    "trend micro",
                    "malwarebytes",
                    "threatdown",
                    "oneview",
                    "webroot",
                    "panda",
                    "sophos",
                    "f-secure",
                    "totalav",
                    "bullguard",
                    "360 total security",
                    "pc matic",
                    "zonealarm",
                    "comodo",
                    "wolf security",
                    "webadvisor",
                    "nortonlifelock",
                    "gen digital"})
        if (HasWords(name, k) || HasWords(maker, k)) return Bloat::Antivirus;
    for (auto* k : {"wildtangent",
                    "wildgames",
                    "onelaunch",
                    "wave browser",
                    "booking.com",
                    "dropbox promotion",
                    "hp connection optimizer",
                    "hp documentation",
                    "hp audio switch",
                    "hp jumpstart",
                    "hp sure connect",
                    "hp registration service",
                    "dell customer connect",
                    "dell digital delivery",
                    "dell mobile connect",
                    "lenovo now",
                    "lenovo welcome",
                    "acer jumpstart",
                    "acer collection",
                    "asus giftbox",
                    "expressvpn",
                    "driver booster",
                    "driver updater",
                    "pc cleaner",
                    "pc app store",
                    "web companion",
                    "ask toolbar",
                    "bing bar",
                    "simplitec",
                    "reimage repair",
                    "mcafee safe connect"})
        if (HasWords(name, k)) return Bloat::Extra;
    return Bloat::No;
}

bool SplitCommand(const std::wstring& command, std::wstring& exe, std::wstring& args) {
    std::wstring c(32768, 0);
    c.resize(ExpandEnvironmentStringsW(command.c_str(), c.data(), (DWORD)c.size()));
    c.resize(wcslen(c.c_str()));
    c.erase(0, c.find_first_not_of(L' '));
    if (c.empty()) return false;
    size_t end;
    if (c[0] == L'"') {
        end = c.find(L'"', 1);
        if (end == c.npos) return false;
        exe = c.substr(1, end - 1);
        end++;
    } else {
        // Paths with spaces should be in quotes but often aren't
        auto low = Lower(c);
        end = c.npos;
        for (size_t i = low.find(L".exe"); i != low.npos; i = low.find(L".exe", i + 1))
            if (i + 4 == low.size() || low[i + 4] == L' ') {
                end = i + 4;
                break;
            }
        if (end == c.npos) end = std::min(c.find(L' '), c.size());
        exe = c.substr(0, end);
    }
    args = c.substr(end);
    args.erase(0, std::min(args.find_first_not_of(L' '), args.size()));
    if (exe.find(L'\\') == exe.npos) {  // only Windows' own tools may leave out the folder
        auto low = Lower(exe);
        if (!low.ends_with(L".exe")) low += L".exe";
        if (low != L"msiexec.exe" && low != L"cmd.exe" && low != L"rundll32.exe") return false;
        wchar_t sys[MAX_PATH];
        GetSystemDirectoryW(sys, MAX_PATH);
        exe = std::wstring(sys) + L"\\" + low;
        // "/I" opens a repair window as often as an uninstaller, so ask for removal
        if (low == L"msiexec.exe" && args.size() > 2 && Lower(args.substr(0, 2)) == L"/i") args[1] = L'X';
    }
    return GetFileAttributesW(exe.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool StillThere(const Program& p) { return RegText(p.root, p.key, L"DisplayName", p.view).has_value(); }

std::string RunUninstaller(const Program& p, std::stop_token st) {
    std::wstring exe, args;
    if (!SplitCommand(p.uninstall, exe, args)) return "Its uninstaller is missing.";
    SHELLEXECUTEINFOW x{sizeof x};
    x.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    x.lpFile = exe.c_str();
    x.lpParameters = args.c_str();
    x.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&x)) return GetLastError() == ERROR_CANCELLED ? "You cancelled it." : "It didn't open.";
    if (x.hProcess) {
        while (WaitForSingleObject(x.hProcess, 200) == WAIT_TIMEOUT && !st.stop_requested()) {
        }
        CloseHandle(x.hProcess);
    }
    // Many copy themselves elsewhere and carry on, so give the entry a few seconds to go
    for (int i = 0; i < 25 && StillThere(p) && !st.stop_requested(); i++) Sleep(200);
    return "";
}

Guard AntivirusOn() {
    // Loaded by hand because Windows Server doesn't have it
    HMODULE m = LoadLibraryExW(L"wscapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!m) return Guard::Unknown;
    auto f = (decltype(&WscGetSecurityProviderHealth))(void*)GetProcAddress(m, "WscGetSecurityProviderHealth");
    WSC_SECURITY_PROVIDER_HEALTH h = WSC_SECURITY_PROVIDER_HEALTH_POOR;
    auto r = f ? f(WSC_SECURITY_PROVIDER_ANTIVIRUS, &h) : E_FAIL;
    FreeLibrary(m);
    return r != S_OK ? Guard::Unknown : h == WSC_SECURITY_PROVIDER_HEALTH_GOOD ? Guard::On : Guard::Off;
}
