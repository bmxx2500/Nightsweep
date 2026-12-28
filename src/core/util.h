#pragma once
#include <windows.h>
#include <cstdint>
#include <functional>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

std::string U8(std::wstring_view s);
std::wstring W(std::string_view s);
std::wstring Lower(std::wstring s);
std::string Bytes(uint64_t n);          // 1.4 GB
std::string Count(uint64_t n);          // 12,345
std::wstring Env(const wchar_t* name);  // empty if it is not set
uint64_t Ticks(FILETIME t);
uint64_t NowTicks();
int DaysSince(uint64_t ticks);
constexpr const char* kVersion = "1.10.0";  // also in res/app.rc and CMakeLists.txt
constexpr uint64_t kHour = 36'000'000'000ull, kDay = kHour * 24;

bool IsAdmin();
bool RelaunchAsAdmin();
bool ProcessRunning(const std::vector<std::wstring>& exes);
// Runs one of Windows' own tools from System32 and waits. Stopping only stops the waiting: the tool finishes its work.
bool RunHidden(const std::wstring& exe, const std::wstring& args, std::stop_token st = {});
bool Open(const std::wstring& target);  // opens a folder, web address or Settings page
void ShowInFolder(const std::wstring& file);

/* Registry */
std::optional<DWORD> RegDword(HKEY root, const wchar_t* key, const wchar_t* name);
std::optional<std::wstring> RegText(HKEY root, const std::wstring& key, const wchar_t* name, REGSAM view = 0);
bool SetRegDword(HKEY root, const wchar_t* key, const wchar_t* name, DWORD v);
bool DelRegValue(HKEY root, const wchar_t* key, const wchar_t* name);
std::vector<std::wstring> RegSubkeys(HKEY root, const std::wstring& key, REGSAM view = 0);

/* Files */
struct FileInfo {
    std::wstring path;
    uint64_t size = 0, created = 0, modified = 0;
    DWORD attr = 0;
};

struct WalkOptions {
    bool cloudFolders = false;  // go into OneDrive folders. Links and junctions are never followed.
    std::function<bool(const std::wstring&)> skipDir;  // full path, lower case
    std::vector<std::wstring>* dirs = nullptr;         // collects folders, parents first
};

void Walk(const std::wstring& root, std::stop_token st, const WalkOptions& o,
          const std::function<void(const FileInfo&)>& f);
bool IsLink(const std::wstring& path);
bool Inside(const std::wstring& path, const std::wstring& root);
