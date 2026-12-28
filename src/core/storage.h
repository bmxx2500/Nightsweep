#pragma once
#include "util.h"
#include <shlobj.h>
#include <atomic>
#include <unordered_map>

enum Kind { Video, Picture, Music, Archive, Installer, Document, OtherKind, KindCount };

extern const char* const kKindNames[KindCount];

struct BigFile {
    std::wstring path;
    uint64_t size = 0, changed = 0;
    Kind kind = OtherKind;
    bool picked = false;
};

struct Drive {
    std::wstring root;
    std::string label;
    uint64_t total = 0, free = 0;
    bool system = false;
};

struct StorageScan {
    std::vector<BigFile> big;                  // biggest first
    std::vector<std::vector<BigFile>> copies;  // groups of identical files
    uint64_t kinds[KindCount]{}, files = 0, bytes = 0;
};

/** Every folder's size, a few levels deep. Look up a folder to get what's inside it, biggest first. For looking only.
 */
struct SubFolder {
    std::wstring path;
    uint64_t size = 0;
};

using FolderMap = std::unordered_map<std::wstring, std::vector<SubFolder>>;

struct Progress {
    std::atomic<uint64_t> files = 0, bytes = 0;
};

std::vector<Drive> Drives();
Kind KindOf(const std::wstring& path);
/** Looks through personal folders only: Windows, programs, app data and game libraries are left out. */
StorageScan ScanStorage(const std::vector<std::wstring>& roots, std::stop_token st, Progress& p,
                        uint64_t bigFrom = 10ull << 20);
FolderMap FolderSizes(const std::vector<std::wstring>& roots, std::stop_token st, Progress& p, int depth = 6);
std::vector<std::vector<BigFile>> FindCopies(const std::vector<BigFile>& files, std::stop_token st);
/** Moves files to the Recycle Bin. Windows asks before anything too big for the bin. Returns the files that moved. */
std::vector<std::wstring> Recycle(const std::vector<std::wstring>& files, HWND owner);
std::vector<BigFile> OldFiles(const std::wstring& dir, std::stop_token st, int days = 30);  // for Downloads
std::vector<std::wstring> EmptyFolders(const std::vector<std::wstring>& roots,
                                       std::stop_token st);  // the outermost ones only
bool RemoveEmpty(const std::wstring& dir);                   // stops if anything is inside

struct Shortcut {
    std::wstring path, target;
    bool picked = false;
};

std::vector<Shortcut> BrokenShortcuts(const std::vector<std::wstring>& dirs, std::stop_token st);
std::wstring PickFolder(HWND owner, const wchar_t* title = L"Move files to");
enum class Pick { ToDelete, Game, Wallpaper };
std::vector<std::wstring> PickFiles(HWND owner, Pick what = Pick::ToDelete);
std::vector<std::wstring> MoveFiles(const std::vector<std::wstring>& files, const std::wstring& to, HWND owner);
std::wstring UserFolder(REFKNOWNFOLDERID id);
