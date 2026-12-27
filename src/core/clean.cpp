#include "clean.h"
#include <shellapi.h>
#include <shlwapi.h>
#include <algorithm>

static std::vector<std::wstring> Folders(const std::wstring& dir) {
    std::vector<std::wstring> o;
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return o;
    do
        if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
            d.cFileName[0] != L'.')
            o.push_back(dir + L"\\" + d.cFileName);
    while (FindNextFileW(h, &d));
    FindClose(h);
    return o;
}

// Every folder clean-up may touch is in this table (browsers are handled below). Nothing else can be cleaned.
struct Spot {
    const char* group;
    const wchar_t *base, *path, *pattern;
};

static const Spot kSpots[] = {
    {"temp", L"LOCALAPPDATA", L"\\Temp", L"*"},
    {"wintemp", L"SystemRoot", L"\\Temp", L"*"},
    {"crash", L"LOCALAPPDATA", L"\\CrashDumps", L"*.dmp"},
    {"crash", L"LOCALAPPDATA", L"\\Microsoft\\Windows\\WER\\ReportArchive", L"*"},
    {"crash", L"LOCALAPPDATA", L"\\Microsoft\\Windows\\WER\\ReportQueue", L"*"},
    {"wincrash", L"SystemRoot", L"\\Minidump", L"*.dmp"},
    {"wincrash", L"SystemRoot", L"\\LiveKernelReports", L"*.dmp"},
    {"wincrash", L"ProgramData", L"\\Microsoft\\Windows\\WER\\ReportArchive", L"*"},
    {"wincrash", L"ProgramData", L"\\Microsoft\\Windows\\WER\\ReportQueue", L"*"},
    {"logs", L"LOCALAPPDATA", L"\\Roblox\\logs", L"*"},
    {"logs", L"LOCALAPPDATA", L"\\Riot Games\\Riot Client\\Logs", L"*"},
    {"logs", L"APPDATA", L"\\discord\\logs", L"*"},
    {"logs", L"APPDATA", L"\\Code\\logs", L"*"},
    {"winlogs", L"SystemRoot", L"\\Logs\\CBS", L"*"},
    {"updates", L"SystemRoot", L"\\SoftwareDistribution\\Download", L"*"},
    {"discord", L"APPDATA", L"\\discord\\Cache", L"*"},
    {"discord", L"APPDATA", L"\\discord\\Code Cache", L"*"},
    {"discord", L"APPDATA", L"\\discord\\GPUCache", L"*"},
    {"steam", L"LOCALAPPDATA", L"\\Steam\\htmlcache\\Default\\Cache", L"*"},
    {"steam", L"LOCALAPPDATA", L"\\Steam\\htmlcache\\Default\\Code Cache", L"*"},
    {"steam", L"LOCALAPPDATA", L"\\Steam\\htmlcache\\Default\\GPUCache", L"*"},
    {"spotify", L"LOCALAPPDATA", L"\\Spotify\\Data", L"*"},
    {"vscode", L"APPDATA", L"\\Code\\Cache", L"*"},
    {"vscode", L"APPDATA", L"\\Code\\CachedData", L"*"},
    {"vscode", L"APPDATA", L"\\Code\\Code Cache", L"*"},
    {"vscode", L"APPDATA", L"\\Code\\GPUCache", L"*"},
    {"dev", L"LOCALAPPDATA", L"\\npm-cache\\_cacache", L"*"},
    {"dev", L"LOCALAPPDATA", L"\\pip\\cache", L"*"},
    {"dev", L"LOCALAPPDATA", L"\\NuGet\\v3-cache", L"*"},
    {"dev", L"LOCALAPPDATA", L"\\Yarn\\Cache", L"*"},
    {"inet", L"LOCALAPPDATA", L"\\Microsoft\\Windows\\INetCache\\IE", L"*"},
    {"thumbs", L"LOCALAPPDATA", L"\\Microsoft\\Windows\\Explorer", L"thumbcache_*.db"},
    {"icons", L"LOCALAPPDATA", L"\\Microsoft\\Windows\\Explorer", L"iconcache_*.db"},
    {"shaders", L"LOCALAPPDATA", L"\\D3DSCache", L"*"},
    {"shaders", L"LOCALAPPDATA", L"\\NVIDIA\\DXCache", L"*"},
    {"shaders", L"LOCALAPPDATA", L"\\NVIDIA\\GLCache", L"*"},
    {"shaders", L"LOCALAPPDATA", L"\\AMD\\DxCache", L"*"},
    {"shaders", L"LOCALAPPDATA", L"\\AMD\\DxcCache", L"*"},
    {"shaders", L"LOCALAPPDATA", L"\\AMD\\VkCache", L"*"},
};

static std::wstring Place(const Spot& s) {
    auto b = Env(s.base);
    return b.size() < 4 ? L"" : b + s.path;
}

void SetAge(JunkGroup& g, int days) {
    if (g.aged)
        for (auto& p : g.places) p.minAgeHours = std::max(1, days) * 24;
}

std::vector<JunkGroup> JunkGroups() {
    const auto L = Env(L"LOCALAPPDATA");
    std::vector<JunkGroup> g;

    enum { Pick = 1, Admin = 2, Aged = 4 };

    auto add = [&](const char* section, const char* id, const char* name, const char* about, int how,
                   std::vector<std::wstring> close = {}, const char* closeName = "") {
        JunkGroup x{section, id, name, about, {}, std::move(close), closeName};
        x.picked = how & Pick;
        x.needsAdmin = how & Admin;
        x.aged = how & Aged;
        for (auto& s : kSpots)
            if (x.id == s.group)
                if (auto p = Place(s); x.needsAdmin || (!p.empty() && PathIsDirectoryW(p.c_str())))
                    x.places.push_back({p, s.pattern});
        SetAge(x, 3);
        if (x.id == "updates")
            for (auto& p : x.places) p.minAgeHours = 240;
        if (!x.places.empty()) g.push_back(x);
    };
    const char *T = "Temporary files", *B = "Browser caches", *A = "App and game caches", *W = "Windows";
    add(T, "temp", "App temporary files", "Leftovers from apps and installers.", Pick | Aged);
    add(T, "wintemp", "Windows temporary files", "Leftovers from Windows and drivers.", Pick | Admin | Aged);
    add(T, "logs", "App and game logs", "Activity records from Roblox, Riot, Discord and VS Code.", Pick | Aged);
    add(T, "crash", "App crash reports", "Files saved when apps crashed. Only useful to developers.", Pick);
    add(T, "wincrash", "Windows crash reports", "Keep these if you're trying to find out why your PC crashes.", Admin);
    add(T, "winlogs", "Windows update logs", "Records of past updates. Only useful for fixing update problems.",
        Admin | Aged);

    auto browser = [&](const char* id, const char* name, const std::vector<std::wstring>& profiles,
                       const wchar_t* exe) {
        JunkGroup b{B, id, name, "Saved copies of web pages. Keeps passwords, history and logins.", {}, {exe}, name};
        for (auto& prof : profiles)
            for (auto c : {L"\\Cache", L"\\Code Cache", L"\\GPUCache", L"\\cache2"})
                if (PathIsDirectoryW((prof + c).c_str()) && SafeRoot(prof + c)) b.places.push_back({prof + c});
        if (!b.places.empty()) g.push_back(b);
    };
    browser("chrome", "Chrome", Folders(L + L"\\Google\\Chrome\\User Data"), L"chrome.exe");
    browser("edge", "Edge", Folders(L + L"\\Microsoft\\Edge\\User Data"), L"msedge.exe");
    browser("brave", "Brave", Folders(L + L"\\BraveSoftware\\Brave-Browser\\User Data"), L"brave.exe");
    for (auto n : {L"Opera Stable", L"Opera GX Stable"}) {
        auto r = L + L"\\Opera Software\\" + n;
        browser(n[6] == L'G' ? "operagx" : "opera", n[6] == L'G' ? "Opera GX" : "Opera", {r, r + L"\\Default"},
                L"opera.exe");
    }
    browser("firefox", "Firefox", Folders(L + L"\\Mozilla\\Firefox\\Profiles"), L"firefox.exe");

    add(A, "discord", "Discord", "Saved pictures and videos from chats. Keeps you logged in.", Pick, {L"discord.exe"},
        "Discord");
    add(A, "steam", "Steam store pages", "Saved store and community pages. Doesn't touch your games.", Pick,
        {L"steam.exe", L"steamwebhelper.exe"}, "Steam");
    add(A, "spotify", "Spotify", "Recently streamed songs.", Pick, {L"spotify.exe"}, "Spotify");
    add(A, "vscode", "VS Code", "Keeps your settings, extensions and unsaved work.", Pick, {L"code.exe"}, "VS Code");
    add(A, "dev", "Developer downloads", "Saved npm, pip, NuGet and Yarn packages. They download again when needed.",
        0);
    add(A, "shaders", "Graphics shader cache", "Games may stutter the first time you play while this is rebuilt.", 0);

    add(W, "thumbs", "Thumbnail cache", "Small picture previews. Windows makes them again when needed.", Pick);
    add(W, "icons", "Icon cache", "Clearing it can fix wrong or blank icons.", 0);
    add(W, "inet", "Windows web cache", "Web content saved by Windows and older apps.", Pick);
    add(W, "updates", "Old update downloads", "Windows Update files over 10 days old. They download again if needed.",
        Admin);
    JunkGroup rb{W, "bin", "Recycle Bin", "Emptying it is permanent. Check for anything you want back first.", {}};
    rb.bin = true;
    rb.picked = false;
    g.push_back(rb);
    return g;
}

bool SafeRoot(const std::wstring& root) {
    if (root.find(L"..") != std::wstring::npos || !PathIsDirectoryW(root.c_str()) || IsLink(root)) return false;
    for (auto& s : kSpots)
        if (auto p = Place(s); !p.empty() && _wcsicmp(p.c_str(), root.c_str()) == 0) return true;
    const auto L = Env(L"LOCALAPPDATA");
    if (L.size() < 10 || !Inside(root, L)) return false;
    auto t = Lower(root).substr(L.size());
    bool browser = false;
    for (auto x : {L"\\google\\chrome\\user data\\", L"\\microsoft\\edge\\user data\\",
                   L"\\bravesoftware\\brave-browser\\user data\\", L"\\opera software\\opera stable\\",
                   L"\\opera software\\opera gx stable\\"})
        browser |= t.starts_with(x);
    return (browser && (t.ends_with(L"\\cache") || t.ends_with(L"\\code cache") || t.ends_with(L"\\gpucache"))) ||
           (t.starts_with(L"\\mozilla\\firefox\\profiles\\") && t.ends_with(L"\\cache2"));
}

static bool Match(const JunkPlace& p, const FileInfo& f) {
    if (p.pattern != L"*" && !PathMatchSpecW(PathFindFileNameW(f.path.c_str()), p.pattern.c_str())) return false;
    // An installer can unpack files that carry old dates, so the newer of the two dates counts.
    return !p.minAgeHours || std::max(f.created, f.modified) + p.minAgeHours * kHour < NowTicks();
}

void ScanJunk(JunkGroup& g, std::stop_token st) {
    g.size = g.files = 0;
    if (g.bin) {
        SHQUERYRBINFO i{sizeof i};
        if (SUCCEEDED(SHQueryRecycleBinW(nullptr, &i))) {
            g.size = i.i64Size;
            g.files = i.i64NumItems;
        }
        return;
    }
    for (auto& p : g.places)
        if (SafeRoot(p.root))
            Walk(p.root, st, {}, [&](const FileInfo& f) {
                if (Match(p, f)) {
                    g.size += f.size;
                    g.files++;
                }
            });
}

CleanResult CleanPlace(const JunkPlace& p, std::stop_token st, std::atomic<uint64_t>* freed) {
    CleanResult r;
    std::vector<std::wstring> dirs;
    WalkOptions o;
    o.dirs = &dirs;
    if (IsLink(p.root)) return r;
    Walk(p.root, st, o, [&](const FileInfo& f) {
        if (!Match(p, f) || !Inside(f.path, p.root)) return;
        auto path = L"\\\\?\\" + f.path;
        if (f.attr & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
        if (DeleteFileW(path.c_str())) {
            r.freed += f.size;
            r.deleted++;
            if (r.paths.size() < 300) r.paths.push_back(U8(f.path));
            if (freed) *freed += f.size;
        } else {
            r.skipped++;
            if (f.attr & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(path.c_str(), f.attr);
        }  // in use: leave it as it was
    });
    // Then remove old folders that are now empty. Windows refuses to remove one that still has something in it.
    if (p.pattern == L"*")
        for (auto i = dirs.rbegin(); i != dirs.rend() && !st.stop_requested(); ++i) {
            auto d = L"\\\\?\\" + *i;
            WIN32_FILE_ATTRIBUTE_DATA a;
            if (Inside(*i, p.root) && GetFileAttributesExW(d.c_str(), GetFileExInfoStandard, &a) &&
                !(a.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
                Ticks(a.ftCreationTime) + p.minAgeHours * kHour <= NowTicks())
                RemoveDirectoryW(d.c_str());
        }
    return r;
}

CleanResult CleanJunk(const JunkGroup& g, std::stop_token st, std::atomic<uint64_t>* freed) {
    CleanResult r;
    if (g.needsAdmin && !IsAdmin()) {
        r.note = "needs administrator access";
        return r;
    }
    if (ProcessRunning(g.closeFirst)) {
        r.note = "close " + g.closeName + " first";
        return r;
    }
    if (g.bin) {
        SHQUERYRBINFO i{sizeof i};
        SHQueryRecycleBinW(nullptr, &i);
        if (!i.i64NumItems) return r;
        if (SUCCEEDED(
                SHEmptyRecycleBinW(nullptr, nullptr, SHERB_NOCONFIRMATION | SHERB_NOPROGRESSUI | SHERB_NOSOUND))) {
            r.freed = i.i64Size;
            r.deleted = i.i64NumItems;
            if (freed) *freed += r.freed;
        } else
            r.note = "Windows couldn't empty it";
        return r;
    }
    for (auto& p : g.places)
        if (SafeRoot(p.root)) {
            auto x = CleanPlace(p, st, freed);
            r.freed += x.freed;
            r.deleted += x.deleted;
            r.skipped += x.skipped;
            for (auto& s : x.paths)
                if (r.paths.size() < 300) r.paths.push_back(std::move(s));
        }
    return r;
}
