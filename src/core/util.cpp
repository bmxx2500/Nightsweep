#include "util.h"
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <tlhelp32.h>
#include <algorithm>
#include <cwctype>

std::string U8(std::wstring_view s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    std::string o(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), o.data(), n, nullptr, nullptr);
    return o;
}

std::wstring W(std::string_view s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring o(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), o.data(), n);
    return o;
}

std::wstring Lower(std::wstring s) {
    if (!s.empty()) CharLowerBuffW(s.data(), (DWORD)s.size());
    return s;
}

std::string Bytes(uint64_t n) {
    const char* u[] = {"B", "KB", "MB", "GB", "TB"};
    double v = (double)n;
    int i = 0;
    while (v >= 1000 && i < 4) {
        v /= 1024;
        i++;
    }
    char b[32];
    snprintf(b, sizeof b, i == 0 || v >= 100 ? "%.0f %s" : v >= 10 ? "%.1f %s" : "%.2f %s", v, u[i]);
    return b;
}

std::string Count(uint64_t n) {
    auto s = std::to_string(n);
    for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert(i, ",");
    return s;
}

std::wstring Env(const wchar_t* name) {
    DWORD n = GetEnvironmentVariableW(name, nullptr, 0);
    if (!n) return {};
    std::wstring s(n, 0);
    s.resize(GetEnvironmentVariableW(name, s.data(), n));
    return s;
}

uint64_t Ticks(FILETIME t) { return (uint64_t(t.dwHighDateTime) << 32) | t.dwLowDateTime; }

uint64_t NowTicks() {
    FILETIME t;
    GetSystemTimeAsFileTime(&t);
    return Ticks(t);
}

int DaysSince(uint64_t t) {
    auto n = NowTicks();
    return t >= n ? 0 : (int)((n - t) / kDay);
}

bool IsAdmin() {
    HANDLE t;
    TOKEN_ELEVATION e{};
    DWORD n;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) return false;
    bool ok = GetTokenInformation(t, TokenElevation, &e, sizeof e, &n) && e.TokenIsElevated;
    CloseHandle(t);
    return ok;
}

bool RelaunchAsAdmin() {
    wchar_t p[MAX_PATH * 4];
    GetModuleFileNameW(nullptr, p, (DWORD)std::size(p));
    return (INT_PTR)ShellExecuteW(nullptr, L"runas", p, nullptr, nullptr, SW_SHOWNORMAL) > 32;
}

bool ProcessRunning(const std::vector<std::wstring>& exes) {
    if (exes.empty()) return false;
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (s == INVALID_HANDLE_VALUE) return true;  // can't tell, so assume it is
    PROCESSENTRY32W e{sizeof e};
    bool hit = false;
    for (BOOL ok = Process32FirstW(s, &e); ok && !hit; ok = Process32NextW(s, &e))
        for (auto& x : exes)
            if (_wcsicmp(x.c_str(), e.szExeFile) == 0) hit = true;
    CloseHandle(s);
    return hit;
}

bool RunHidden(const std::wstring& exe, const std::wstring& args, std::stop_token st) {
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    std::wstring app = std::wstring(sys) + L"\\" + exe, cmd = L"\"" + app + L"\" " + args;
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(app.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return false;
    while (WaitForSingleObject(pi.hProcess, 200) == WAIT_TIMEOUT && !st.stop_requested()) {
    }
    DWORD c = 1;
    GetExitCodeProcess(pi.hProcess, &c);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return c == 0;
}

bool Open(const std::wstring& t) {
    return (INT_PTR)ShellExecuteW(nullptr, L"open", t.c_str(), nullptr, nullptr, SW_SHOWNORMAL) > 32;
}

void ShowInFolder(const std::wstring& f) {
    if (auto* id = ILCreateFromPathW(f.c_str())) {
        SHOpenFolderAndSelectItems(id, 0, nullptr, 0);
        ILFree(id);
    }
}

std::optional<DWORD> RegDword(HKEY r, const wchar_t* k, const wchar_t* n) {
    DWORD v, s = sizeof v;
    return RegGetValueW(r, k, n, RRF_RT_REG_DWORD, nullptr, &v, &s) ? std::nullopt : std::optional(v);
}

std::optional<std::wstring> RegText(HKEY r, const std::wstring& k, const wchar_t* n, REGSAM view) {
    HKEY h;
    if (RegOpenKeyExW(r, k.c_str(), 0, KEY_READ | view, &h)) return {};
    DWORD s = 0;
    std::optional<std::wstring> out;
    if (!RegGetValueW(h, nullptr, n, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, nullptr, nullptr, &s) && s) {
        std::wstring v(s / 2 + 1, 0);
        s = (DWORD)v.size() * 2;
        if (!RegGetValueW(h, nullptr, n, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, nullptr, v.data(), &s)) {
            v.resize(wcslen(v.c_str()));
            out = v;
        }
    }
    RegCloseKey(h);
    return out;
}

bool SetRegDword(HKEY r, const wchar_t* k, const wchar_t* n, DWORD v) {
    return RegSetKeyValueW(r, k, n, REG_DWORD, &v, sizeof v) == 0;
}

bool DelRegValue(HKEY r, const wchar_t* k, const wchar_t* n) {
    auto e = RegDeleteKeyValueW(r, k, n);
    return !e || e == ERROR_FILE_NOT_FOUND;
}

std::vector<std::wstring> RegSubkeys(HKEY r, const std::wstring& k, REGSAM view) {
    std::vector<std::wstring> o;
    HKEY h;
    if (RegOpenKeyExW(r, k.c_str(), 0, KEY_READ | view, &h)) return o;
    wchar_t n[256];
    DWORD s = 256;
    for (DWORD i = 0; !RegEnumKeyExW(h, i, n, &s, nullptr, nullptr, nullptr, nullptr); i++, s = 256) o.push_back(n);
    RegCloseKey(h);
    return o;
}

static std::wstring Long(const std::wstring& p) { return p.starts_with(L"\\\\") ? p : L"\\\\?\\" + p; }

bool IsLink(const std::wstring& p) {
    auto a = GetFileAttributesW(Long(p).c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT);
}

bool Inside(const std::wstring& p, const std::wstring& root) {
    if (root.size() < 4 || p.size() <= root.size() + 1 || p.find(L"\\..") != std::wstring::npos) return false;
    return _wcsnicmp(p.c_str(), root.c_str(), root.size()) == 0 && p[root.size()] == L'\\';
}

void Walk(const std::wstring& root, std::stop_token st, const WalkOptions& o,
          const std::function<void(const FileInfo&)>& f) {
    std::vector<std::wstring> todo{root};
    while (!todo.empty() && !st.stop_requested()) {
        auto dir = std::move(todo.back());
        todo.pop_back();
        WIN32_FIND_DATAW d;
        HANDLE h = FindFirstFileExW((Long(dir) + (dir.ends_with(L'\\') ? L"*" : L"\\*")).c_str(), FindExInfoBasic, &d,
                                    FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (!wcscmp(d.cFileName, L".") || !wcscmp(d.cFileName, L"..")) continue;
            std::wstring p = dir + (dir.ends_with(L'\\') ? L"" : L"\\") + d.cFileName;
            bool link = d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT,
                 cloud = link && (d.dwReserved0 & 0xFFFF0FFF) == 0x9000001A;
            if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (link && !(cloud && o.cloudFolders)) continue;
                if (o.skipDir && o.skipDir(Lower(p))) continue;
                if (o.dirs) o.dirs->push_back(p);
                todo.push_back(std::move(p));
            } else if (!link || cloud) {
                f({std::move(p), (uint64_t(d.nFileSizeHigh) << 32) | d.nFileSizeLow, Ticks(d.ftCreationTime),
                   Ticks(d.ftLastWriteTime), d.dwFileAttributes});
            }
        } while (!st.stop_requested() && FindNextFileW(h, &d));
        FindClose(h);
    }
}
