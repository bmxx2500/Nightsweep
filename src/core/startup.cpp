#include "startup.h"
#include <shlobj.h>
#include <algorithm>
#define APPROVED L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\"

static bool Enabled(HKEY root, const wchar_t* key, const std::wstring& v) {
    BYTE b[12]{};
    DWORD n = sizeof b;
    return RegGetValueW(root, key, v.c_str(), RRF_RT_REG_BINARY, nullptr, b, &n) || !(b[0] & 1);
}

static void FromRun(std::vector<StartupApp>& o, HKEY root, const wchar_t* key, const wchar_t* approved) {
    HKEY h;
    if (RegOpenKeyExW(root, key, 0, KEY_READ, &h)) return;
    std::wstring n(16384, 0), d(32768, 0);
    for (DWORD i = 0;; i++) {
        DWORD ns = (DWORD)n.size(), ds = (DWORD)(d.size() - 1) * 2, t;
        auto e = RegEnumValueW(h, i, n.data(), &ns, nullptr, &t, (BYTE*)d.data(), &ds);
        if (e == ERROR_MORE_DATA) continue;
        if (e) break;
        if (!ns || (t != REG_SZ && t != REG_EXPAND_SZ)) continue;
        d[ds / 2] = 0;
        std::wstring v(n.data(), ns);
        if (_wcsicmp(v.c_str(), L"SecurityHealth") == 0) continue;  // Windows Security stays on, so it is not offered
        o.push_back({U8(v), U8(d.c_str()), v, root, approved, Enabled(root, approved, v), root == HKEY_LOCAL_MACHINE});
    }
    RegCloseKey(h);
}

static void FromFolder(std::vector<StartupApp>& o, REFKNOWNFOLDERID id, HKEY root) {
    PWSTR p = nullptr;
    if (FAILED(SHGetKnownFolderPath(id, 0, nullptr, &p))) return;
    std::wstring dir = p;
    CoTaskMemFree(p);
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        std::wstring n = d.cFileName;
        if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || Lower(n) == L"desktop.ini") continue;
        auto dot = n.rfind(L'.');
        o.push_back({U8(n.substr(0, dot)), U8(dir + L"\\" + n), n, root, APPROVED L"StartupFolder",
                     Enabled(root, APPROVED L"StartupFolder", n), root == HKEY_LOCAL_MACHINE});
    } while (FindNextFileW(h, &d));
    FindClose(h);
}

std::vector<StartupApp> StartupApps() {
    std::vector<StartupApp> o;
    FromRun(o, HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", APPROVED L"Run");
    FromRun(o, HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", APPROVED L"Run");
    FromRun(o, HKEY_LOCAL_MACHINE, L"Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Run",
            APPROVED L"Run32");
    FromFolder(o, FOLDERID_Startup, HKEY_CURRENT_USER);
    FromFolder(o, FOLDERID_CommonStartup, HKEY_LOCAL_MACHINE);
    std::stable_sort(o.begin(), o.end(), [](auto& a, auto& b) { return a.on > b.on; });
    return o;
}

bool SetStartup(StartupApp& a, bool on) {
    BYTE b[12]{};
    b[0] = on ? 2 : 3;
    if (!on) {
        FILETIME t;
        GetSystemTimeAsFileTime(&t);
        memcpy(b + 4, &t, 8);
    }
    if (RegSetKeyValueW(a.root, a.approved, a.value.c_str(), REG_BINARY, b, sizeof b)) return false;
    a.on = on;
    return true;
}
