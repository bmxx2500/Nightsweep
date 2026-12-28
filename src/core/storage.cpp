#include "storage.h"
#include <bcrypt.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <algorithm>
#include <map>
#include <memory>

const char* const kKindNames[KindCount] = {"Videos",     "Pictures",  "Music", "Archives",
                                           "Installers", "Documents", "Other"};

Kind KindOf(const std::wstring& path) {
    static const std::map<std::wstring, Kind> m = [] {
        std::map<std::wstring, Kind> r;
        auto add = [&](Kind k, std::initializer_list<const wchar_t*> x) {
            for (auto e : x) r[e] = k;
        };
        add(Video, {L".mp4", L".mkv", L".mov", L".avi", L".wmv", L".webm", L".m4v", L".ts", L".flv"});
        add(Picture, {L".jpg", L".jpeg", L".png", L".gif", L".bmp", L".webp", L".heic", L".psd", L".tif", L".tiff",
                      L".raw", L".cr2", L".nef", L".dng"});
        add(Music, {L".mp3", L".wav", L".flac", L".aac", L".m4a", L".ogg", L".wma"});
        add(Archive, {L".zip", L".rar", L".7z", L".tar", L".gz", L".xz", L".bz2"});
        add(Installer, {L".iso", L".msi", L".msix", L".img", L".appx", L".msixbundle"});
        add(Document, {L".pdf", L".doc", L".docx", L".xls", L".xlsx", L".ppt", L".pptx", L".txt", L".csv", L".md"});
        return r;
    }();
    auto i = m.find(Lower(PathFindExtensionW(path.c_str())));
    if (i != m.end()) return i->second;
    auto l = Lower(path);
    return l.ends_with(L".exe") && l.find(L"\\downloads\\") != std::wstring::npos ? Installer : OtherKind;
}

std::vector<Drive> Drives() {
    std::vector<Drive> o;
    wchar_t win[MAX_PATH]{};
    GetWindowsDirectoryW(win, MAX_PATH);
    for (DWORD m = GetLogicalDrives(), i = 0; i < 26; i++)
        if (m >> i & 1) {
            std::wstring r{wchar_t(L'A' + i), L':', L'\\'};
            if (GetDriveTypeW(r.c_str()) != DRIVE_FIXED) continue;
            ULARGE_INTEGER mine, total, free;
            wchar_t name[MAX_PATH]{};
            if (!GetDiskFreeSpaceExW(r.c_str(), &mine, &total, &free)) continue;
            GetVolumeInformationW(r.c_str(), name, MAX_PATH, nullptr, nullptr, nullptr, nullptr, 0);
            o.push_back(
                {r, U8(name[0] ? name : L"Local disk"), total.QuadPart, free.QuadPart, towupper(win[0]) == r[0]});
        }
    return o;
}

StorageScan ScanStorage(const std::vector<std::wstring>& roots, std::stop_token st, Progress& p, uint64_t bigFrom) {
    StorageScan s;
    std::vector<BigFile> all;
    std::vector<std::wstring> skip;
    for (auto e : {L"SystemRoot", L"ProgramFiles", L"ProgramFiles(x86)", L"ProgramData", L"LOCALAPPDATA", L"APPDATA"})
        if (auto v = Lower(Env(e)); v.size() > 3) skip.push_back(v);
    WalkOptions o;
    o.cloudFolders = true;
    o.skipDir = [&](const std::wstring& d) {
        for (auto& x : skip)
            if (d == x) return true;
        std::wstring n = PathFindFileNameW(d.c_str());
        for (auto x : {L"$recycle.bin", L"system volume information", L"appdata", L"steamapps", L"windowsapps",
                       L"xboxgames", L"epic games", L"node_modules", L".git", L"windows.old", L"recovery", L"perflogs"})
            if (n == x) return true;
        if (n.starts_with(L"$") || n.ends_with(L" games") || n == L"rockstar games")
            return true;  // Windows set-up folders, and games: removing one file would break them
        return d.size() > 4 &&
               (n == L"windows" || n == L"program files" || n == L"program files (x86)" || n == L"programdata") &&
               d.find(L'\\', 3) == std::wstring::npos;
    };
    for (auto& r : roots)
        Walk(r, st, o, [&](const FileInfo& f) {
            p.files++;
            // Files kept only in the cloud take no space, and system files are not ours to touch.
            if (f.attr & (FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS |
                          FILE_ATTRIBUTE_RECALL_ON_OPEN | FILE_ATTRIBUTE_SYSTEM))
                return;
            Kind k = KindOf(f.path);
            s.kinds[k] += f.size;
            s.files++;
            s.bytes += f.size;
            p.bytes += f.size;
            if (f.size >= std::min<uint64_t>(bigFrom, 1 << 20))
                all.push_back({f.path, f.size, std::max(f.created, f.modified), k});
        });
    std::sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.size > b.size; });
    // Two programs often ship the same file and both need it, so only look for copies of things people save.
    auto mine = all;
    std::erase_if(mine, [](auto& f) { return f.kind == OtherKind; });
    s.copies = FindCopies(mine, st);
    std::erase_if(all, [&](auto& f) { return f.size < bigFrom; });
    if (all.size() > 3000) all.resize(3000);
    s.big = std::move(all);
    return s;
}

FolderMap FolderSizes(const std::vector<std::wstring>& roots, std::stop_token st, Progress& p, int depth) {
    std::unordered_map<std::wstring, uint64_t> sum;
    FolderMap out;
    std::wstring dir;
    std::vector<uint64_t*> up;  // files arrive folder by folder, so remember where the last one counted
    for (auto& r : roots)
        Walk(r, st, {}, [&](const FileInfo& f) {
            p.files++;
            if (f.attr & (FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS)) return;
            auto cut = f.path.rfind(L'\\');
            if (f.path.compare(0, cut, dir) != 0 || dir.size() != cut) {
                dir = f.path.substr(0, cut);
                up.clear();
                size_t at = r.size() - (r.ends_with(L'\\') ? 1 : 0);
                for (int d = 0; d <= depth && at != std::wstring::npos && at <= dir.size(); d++) {
                    up.push_back(&sum[dir.substr(0, at)]);
                    if (at == dir.size()) break;
                    at = dir.find(L'\\', at + 1);
                    if (at == std::wstring::npos) at = dir.size();
                }
            }
            for (auto* u : up) *u += f.size;
        });
    for (auto& [path, size] : sum)
        if (auto c = path.rfind(L'\\'); c != std::wstring::npos && size) out[path.substr(0, c)].push_back({path, size});
    for (auto& [_, v] : out) std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.size > b.size; });
    return out;
}

static std::string Hash(const std::wstring& path, uint64_t limit, std::stop_token st, std::string* id) {
    HANDLE f =
        CreateFileW((L"\\\\?\\" + path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (f == INVALID_HANDLE_VALUE) return {};
    if (BY_HANDLE_FILE_INFORMATION i; id && GetFileInformationByHandle(f, &i))
        *id = std::to_string(i.dwVolumeSerialNumber) + ":" + std::to_string(i.nFileIndexHigh) + ":" +
              std::to_string(i.nFileIndexLow);
    BCRYPT_HASH_HANDLE h = nullptr;
    std::string out;
    if (BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &h, nullptr, 0, nullptr, 0, 0) == 0) {
        auto buf = std::make_unique<unsigned char[]>(1 << 20);
        DWORD n = 0;
        uint64_t done = 0;
        bool ok = true;
        while (done < limit) {
            if (st.stop_requested() ||
                !ReadFile(f, buf.get(), (DWORD)std::min<uint64_t>(1 << 20, limit - done), &n, nullptr)) {
                ok = false;
                break;
            }
            if (!n) break;
            BCryptHashData(h, buf.get(), n, 0);
            done += n;
        }
        if (ok) {
            out.resize(32);
            BCryptFinishHash(h, (PUCHAR)out.data(), 32, 0);
        }
        BCryptDestroyHash(h);
    }
    CloseHandle(f);
    return out;
}

std::vector<std::vector<BigFile>> FindCopies(const std::vector<BigFile>& files, std::stop_token st) {
    std::vector<std::vector<BigFile>> out;
    std::map<uint64_t, std::vector<const BigFile*>> sizes;
    for (auto& f : files)
        if (f.size) sizes[f.size].push_back(&f);
    for (auto& [size, v] : sizes) {
        if (v.size() < 2) continue;
        std::map<std::string, std::vector<const BigFile*>> quick, full;
        std::map<std::string, bool> seen;
        for (auto* f : v) {
            std::string id, h = Hash(f->path, 1 << 16, st, &id);
            if (!h.empty() && !std::exchange(seen[id], true)) quick[h].push_back(f);
        }  // two names for one file are not copies
        for (auto& [_, q] : quick)
            if (q.size() > 1)
                for (auto* f : q)
                    if (auto h = Hash(f->path, UINT64_MAX, st, nullptr); !h.empty()) full[h].push_back(f);
        for (auto& [_, g] : full)
            if (g.size() > 1) {
                std::vector<BigFile> c;
                for (auto* f : g) c.push_back(*f);
                std::sort(c.begin(), c.end(), [](auto& a, auto& b) { return a.changed < b.changed; });
                out.push_back(c);
            }
    }
    std::sort(out.begin(), out.end(),
              [](auto& a, auto& b) { return a[0].size * (a.size() - 1) > b[0].size * (b.size() - 1); });
    return out;
}

static std::vector<std::wstring> Shell(const std::vector<std::wstring>& files, HWND owner, const std::wstring* to) {
    HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IFileOperation* op = nullptr;
    IShellItem* dest = nullptr;
    if (to && FAILED(SHCreateItemFromParsingName(to->c_str(), nullptr, IID_PPV_ARGS(&dest)))) {
        if (SUCCEEDED(co)) CoUninitialize();
        return {};
    }
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&op)))) {
        op->SetOwnerWindow(owner);
        op->SetOperationFlags(to ? FOF_ALLOWUNDO | FOF_RENAMEONCOLLISION | FOF_NOCONFIRMMKDIR
                                 : FOF_ALLOWUNDO | FOFX_RECYCLEONDELETE | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING |
                                       FOFX_EARLYFAILURE);
        for (auto& f : files) {
            IShellItem* i = nullptr;
            if (SUCCEEDED(SHCreateItemFromParsingName(f.c_str(), nullptr, IID_PPV_ARGS(&i)))) {
                if (to)
                    op->MoveItem(i, dest, nullptr, nullptr);
                else
                    op->DeleteItem(i, nullptr);
                i->Release();
            }
        }
        op->PerformOperations();
        op->Release();
    }
    if (dest) dest->Release();
    if (SUCCEEDED(co)) CoUninitialize();
    std::vector<std::wstring> gone;
    for (auto& f : files)
        if (GetFileAttributesW((L"\\\\?\\" + f).c_str()) == INVALID_FILE_ATTRIBUTES &&
            GetLastError() == ERROR_FILE_NOT_FOUND)
            gone.push_back(f);
    return gone;
}

std::vector<std::wstring> Recycle(const std::vector<std::wstring>& files, HWND owner) {
    return Shell(files, owner, nullptr);
}

std::vector<std::wstring> MoveFiles(const std::vector<std::wstring>& files, const std::wstring& to, HWND owner) {
    return Shell(files, owner, &to);
}

std::wstring UserFolder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr;
    std::wstring s;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DONT_VERIFY, nullptr, &p))) s = p;
    CoTaskMemFree(p);
    return s;
}

std::wstring PickFolder(HWND owner, const wchar_t* title) {
    HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IFileOpenDialog* d = nullptr;
    std::wstring out;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&d)))) {
        d->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
        d->SetTitle(title);
        IShellItem* i = nullptr;
        PWSTR p = nullptr;
        if (d->Show(owner) == S_OK && SUCCEEDED(d->GetResult(&i))) {
            if (SUCCEEDED(i->GetDisplayName(SIGDN_FILESYSPATH, &p))) out = p;
            CoTaskMemFree(p);
            i->Release();
        }
        d->Release();
    }
    if (SUCCEEDED(co)) CoUninitialize();
    return out;
}

std::vector<std::wstring> PickFiles(HWND owner, Pick what) {
    HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IFileOpenDialog* d = nullptr;
    std::vector<std::wstring> out;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&d)))) {
        d->SetOptions((what == Pick::Wallpaper ? 0 : FOS_ALLOWMULTISELECT) | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST |
                      FOS_NODEREFERENCELINKS);
        d->SetTitle(what == Pick::Game        ? L"Choose a game's program"
                    : what == Pick::Wallpaper ? L"Choose your wallpaper"
                                              : L"Choose files to delete");
        COMDLG_FILTERSPEC programs{L"Programs", L"*.exe"},
            moving{L"Videos, GIFs and pictures",
                   L"*.mp4;*.m4v;*.mov;*.wmv;*.webm;*.mkv;*.avi;*.gif;*.png;*.jpg;*.jpeg;*.bmp;*.webp"};
        if (what == Pick::Game) d->SetFileTypes(1, &programs);
        if (what == Pick::Wallpaper) d->SetFileTypes(1, &moving);
        d->SetOkButtonLabel(L"Choose");
        IShellItemArray* items = nullptr;
        if (d->Show(owner) == S_OK && SUCCEEDED(d->GetResults(&items))) {
            DWORD n = 0;
            items->GetCount(&n);
            for (DWORD i = 0; i < n; i++) {
                IShellItem* item = nullptr;
                PWSTR p = nullptr;
                if (FAILED(items->GetItemAt(i, &item))) continue;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) out.push_back(p);
                CoTaskMemFree(p);
                item->Release();
            }
            items->Release();
        }
        d->Release();
    }
    if (SUCCEEDED(co)) CoUninitialize();
    return out;
}

std::vector<BigFile> OldFiles(const std::wstring& dir, std::stop_token st, int days) {
    std::vector<BigFile> o;
    WalkOptions w;
    w.cloudFolders = true;
    w.skipDir = [](const std::wstring& d) {
        std::wstring n = PathFindFileNameW(d.c_str());
        return n == L".git" || n == L"node_modules";
    };
    if (dir.size() > 3)
        Walk(dir, st, w, [&](const FileInfo& f) {
            auto t = std::max(f.created, f.modified);
            if (!(f.attr & (FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS)) &&
                DaysSince(t) >= days)
                o.push_back({f.path, f.size, t, KindOf(f.path)});
        });
    std::sort(o.begin(), o.end(), [](auto& a, auto& b) { return a.size > b.size; });
    return o;
}

// True only when there is nothing but plain folders inside. Anything unreadable or linked counts as "something".
static bool AllEmpty(const std::wstring& dir, std::vector<std::wstring>& found, std::stop_token st) {
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((L"\\\\?\\" + dir + L"\\*").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool empty = true;
    std::vector<std::wstring> kids;
    do {
        if (!wcscmp(d.cFileName, L".") || !wcscmp(d.cFileName, L"..")) continue;
        bool plain =
            (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
            !(d.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_HIDDEN)) &&
            d.cFileName[0] != L'.' && wcscmp(d.cFileName, L"node_modules");
        if (!plain) {
            empty = false;
            continue;
        }
        auto p = dir + L"\\" + d.cFileName;
        if (AllEmpty(p, found, st))
            kids.push_back(p);
        else
            empty = false;
    } while (!st.stop_requested() && FindNextFileW(h, &d));
    FindClose(h);
    if (st.stop_requested()) return false;
    if (!empty) found.insert(found.end(), kids.begin(), kids.end());
    return empty;
}

std::vector<std::wstring> EmptyFolders(const std::vector<std::wstring>& roots, std::stop_token st) {
    std::vector<std::wstring> o;
    for (auto& r : roots)
        if (r.size() > 3) {
            WIN32_FIND_DATAW d;
            HANDLE h = FindFirstFileW((r + L"\\*").c_str(), &d);
            if (h == INVALID_HANDLE_VALUE) continue;
            do
                if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                    !(d.dwFileAttributes &
                      (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_HIDDEN)) &&
                    d.cFileName[0] != L'.') {
                    auto p = r + L"\\" + d.cFileName;
                    if (AllEmpty(p, o, st)) o.push_back(p);
                }
            while (!st.stop_requested() && FindNextFileW(h, &d));
            FindClose(h);
        }
    return o;
}

bool RemoveEmpty(const std::wstring& dir) {
    std::vector<std::wstring> none;
    if (IsLink(dir) || !AllEmpty(dir, none, {})) return false;
    std::vector<std::wstring> dirs;
    WalkOptions o;
    o.dirs = &dirs;
    Walk(dir, {}, o, [](const FileInfo&) {});
    for (auto i = dirs.rbegin(); i != dirs.rend(); ++i) RemoveDirectoryW((L"\\\\?\\" + *i).c_str());
    return RemoveDirectoryW((L"\\\\?\\" + dir).c_str()) != 0;  // Windows refuses if a file has appeared since
}

std::vector<Shortcut> BrokenShortcuts(const std::vector<std::wstring>& dirs, std::stop_token st) {
    std::vector<Shortcut> o;
    HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    for (auto& d : dirs)
        if (d.size() > 3)
            Walk(d, st, {}, [&](const FileInfo& f) {
                if (!Lower(f.path).ends_with(L".lnk")) return;
                IShellLinkW* l = nullptr;
                IPersistFile* p = nullptr;
                wchar_t raw[1024]{}, t[1024]{};
                if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&l))) &&
                    SUCCEEDED(l->QueryInterface(&p)) && SUCCEEDED(p->Load(f.path.c_str(), STGM_READ)) &&
                    l->GetPath(raw, 1024, nullptr, SLGP_RAWPATH) == S_OK) {
                    ExpandEnvironmentStringsW(raw, t, 1024);
                    std::wstring x = t;
                    // Only judge shortcuts to drives that are here now: a USB stick or network folder may just be
                    // unplugged.
                    if (x.size() > 3 && x[1] == L':' && x.find(L'%') == std::wstring::npos &&
                        GetDriveTypeW(x.substr(0, 3).c_str()) == DRIVE_FIXED &&
                        GetFileAttributesW(x.c_str()) == INVALID_FILE_ATTRIBUTES)
                        if (auto e = GetLastError(); e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND)
                            o.push_back({f.path, x});
                }
                if (p) p->Release();
                if (l) l->Release();
            });
    if (SUCCEEDED(co)) CoUninitialize();
    return o;
}
