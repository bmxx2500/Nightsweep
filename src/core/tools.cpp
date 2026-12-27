// Quick tools: a connection test, and small fixes for Windows.
#include "tools.h"
#include <winsock2.h>
#include <iphlpapi.h>
#include <icmpapi.h>
#include <shellapi.h>
#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <winrt/Windows.Foundation.h>
#include <algorithm>
#include <cmath>

int PingTarget::Lost() const {
    return times.empty() ? 0 : int(std::count(times.begin(), times.end(), -1) * 100 / (int)times.size());
}

double PingTarget::Average() const {
    double sum = 0;
    int n = 0;
    for (int t : times)
        if (t >= 0) sum += t, n++;
    return n ? sum / n : 0;
}

double PingTarget::Jitter() const {
    double sum = 0;
    int n = 0, last = -1;
    for (int t : times) {
        if (t >= 0 && last >= 0) sum += std::abs(t - last), n++;
        last = t;
    }
    return n ? sum / n : 0;
}

std::vector<PingTarget> PingTargets() {
    const uint32_t cloudflare = 0x01010101, google = 0x08080808;  // the same in either byte order
    MIB_IPFORWARDROW r{};
    bool ok = GetBestRoute(cloudflare, 0, &r) == NO_ERROR;
    return {{"Your router", "Between this PC and your router", ok ? (uint32_t)r.dwForwardNextHop : 0},
            {"Cloudflare", "A fast service with servers in most countries", cloudflare},
            {"Google", "A second opinion", google}};
}

int PingOnce(uint32_t address, int patience) {
    if (!address) return -1;
    HANDLE h = IcmpCreateFile();
    if (h == INVALID_HANDLE_VALUE) return -1;
    char data[32] = "Nightsweep";
    BYTE reply[sizeof(ICMP_ECHO_REPLY) + sizeof data + 64]{};
    DWORD n = IcmpSendEcho(h, address, data, sizeof data, nullptr, reply, sizeof reply, patience);
    IcmpCloseHandle(h);
    auto* r = (ICMP_ECHO_REPLY*)reply;
    return n && r->Status == IP_SUCCESS ? (int)r->RoundTripTime : -1;
}

std::string PingAdvice(const std::vector<PingTarget>& t) {
    if (t.size() < 3 || t[1].times.empty()) return {};
    auto& best =
        t[1].Lost() < t[2].Lost() || (t[1].Lost() == t[2].Lost() && t[1].Average() <= t[2].Average()) ? t[1] : t[2];
    bool router = t[0].address && t[0].Lost() < 100;  // some routers never answer, which isn't a fault
    if (best.Lost() == 100) return "Nothing answered. You may be offline, or your network may block this test.";
    if (router && (t[0].Lost() > 2 || t[0].Average() > 15 || t[0].Jitter() > 10))
        return "The weak spot is between this PC and your router. Use a cable, or move closer to the router.";
    if (best.Lost() > 2)
        return "Some messages were lost, which feels like stutter or rubber-banding in games. Restart your router, and "
               "ask your internet provider if it carries on.";
    if (best.Jitter() > 15)
        return "Your ping jumps around, which can feel like lag. Pause any downloads and streams, then test again.";
    if (best.Jitter() > 7 && best.Average() < 60)
        return "Good ping, but with some spikes that you may notice in fast shooters. A cable or fewer downloads can "
               "help.";
    if (best.Average() < 30) return "Great for online games, including fast shooters.";
    if (best.Average() < 60) return "Good for most online games.";
    if (best.Average() < 100) return "Playable, but fast shooters may feel a little behind.";
    return "High ping. Pause downloads, use a cable if you can, and choose the closest server in your game.";
}

bool RestartExplorer(std::stop_token st) {
    HWND shell = GetShellWindow();
    DWORD id = 0;
    if (!shell || !GetWindowThreadProcessId(shell, &id)) return false;
    HANDLE p = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
    if (!p) return false;
    wchar_t name[MAX_PATH] = L"";
    DWORD n = MAX_PATH;
    // Some people use a different desktop program, so check it really is File Explorer
    bool ok = QueryFullProcessImageNameW(p, 0, name, &n) &&
              Lower(name) == Lower(Env(L"SystemRoot") + L"\\explorer.exe") && TerminateProcess(p, 1);
    if (ok) WaitForSingleObject(p, 5000);
    CloseHandle(p);
    if (!ok) return false;
    auto back = [&](int tries) {
        for (int i = 0; i < tries && !GetShellWindow(); i++) Sleep(100);
        return GetShellWindow() != nullptr;
    };
    (void)st;                   // never leave without a desktop, even if the job is stopped
    if (back(60)) return true;  // Windows normally starts it again by itself
    ShellExecuteW(nullptr, L"open", (Env(L"SystemRoot") + L"\\explorer.exe").c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return back(100);
}

bool ClearClipboard(HWND wnd) {
    bool ok = OpenClipboard(wnd) != 0;
    if (ok) {
        ok = EmptyClipboard() != 0;
        CloseClipboard();
    }
    try {
        winrt::Windows::ApplicationModel::DataTransfer::Clipboard::ClearHistory();
    } catch (...) {  // the history is switched off or not available
    }
    return ok;
}

void TurnScreenOff(HWND wnd) { PostMessageW(wnd, WM_SYSCOMMAND, SC_MONITORPOWER, 2); }
