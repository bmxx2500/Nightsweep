#include "library.h"
#include <algorithm>
#include <filesystem>
namespace fs = std::filesystem;

std::wstring SteamFolder() { return RegText(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath").value_or(L""); }

static std::vector<fs::path> Folders(const fs::path& in) {
    std::vector<fs::path> v;
    std::error_code e, e2;
    for (fs::directory_iterator i(in, fs::directory_options::skip_permission_denied, e), end; !e && i != end;
         i.increment(e))
        if (i->is_directory(e2)) v.push_back(i->path());
    return v;
}

std::vector<FoundWall> GameArt(const std::wstring& steam) {
    std::vector<FoundWall> v;
    std::error_code e;
    if (steam.empty()) return v;
    auto cache = fs::path(steam).make_preferred() / L"appcache" / L"librarycache";
    for (auto& g : SteamGames(steam)) {
        auto id = g.uninstall.substr(g.uninstall.rfind(L'/') + 1);
        std::vector<fs::path> places{cache / id / L"library_hero.jpg", cache / (id + L"_library_hero.jpg")};
        for (auto& d : Folders(cache / id)) places.push_back(d / L"library_hero.jpg");  // Steam has moved it over time
        for (auto& p : places)
            if (fs::is_regular_file(p, e)) {
                v.push_back({g.name, p.wstring()});
                break;
            }
    }
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.name < b.name; });
    return v;
}

static bool Ends(const std::wstring& file, std::initializer_list<const wchar_t*> with) {
    auto ext = Lower(fs::path(file).extension().wstring());
    return std::any_of(with.begin(), with.end(), [&](auto* x) { return ext == x; });
}

bool IsStill(const std::wstring& f) { return Ends(f, {L".jpg", L".jpeg", L".png", L".bmp", L".webp"}); }

bool IsWallpaper(const std::wstring& f) {
    return IsStill(f) || Ends(f, {L".gif", L".mp4", L".m4v", L".mov", L".wmv", L".avi", L".webm", L".mkv"});
}

std::wstring DownloadFolder(bool make) {
    auto drive = Env(L"SystemDrive"), local = Env(L"LOCALAPPDATA");
    auto usable = [&](const std::wstring& d) {
        if (make) CreateDirectoryW(d.c_str(), nullptr);
        auto a = GetFileAttributesW(d.c_str());
        if (a == INVALID_FILE_ATTRIBUTES) return !make && GetLastError() == ERROR_FILE_NOT_FOUND;
        // A link could send downloads somewhere unexpected
        return (a & FILE_ATTRIBUTE_DIRECTORY) && !(a & FILE_ATTRIBUTE_REPARSE_POINT);
    };
    auto main = (drive.empty() ? L"C:" : drive) + L"\\NightSweep";
    if (usable(main) || local.empty()) return main;
    auto spare = local + L"\\Nightsweep";  // for PCs where the drive itself is locked down
    if (make) CreateDirectoryW(spare.c_str(), nullptr);
    return spare + L"\\Downloads";
}

std::string NiceName(const std::wstring& file) {
    auto n = fs::path(file).stem().wstring();
    if (n.size() > 11 && n.ends_with(L')') && n.compare(n.size() - 11, 2, L" (") == 0 &&
        n.find_first_not_of(L"0123456789abcdef", n.size() - 9) == n.size() - 1)
        n.resize(n.size() - 11);
    return U8(n);
}

std::vector<FoundWall> Downloads() {
    std::vector<std::pair<fs::file_time_type, FoundWall>> v;
    std::error_code e, e2;
    for (fs::directory_iterator i(DownloadFolder(), fs::directory_options::skip_permission_denied, e), end;
         !e && i != end && v.size() < 2000; i.increment(e)) {
        auto f = i->path().wstring();
        if (i->is_regular_file(e2) && IsWallpaper(f)) v.push_back({i->last_write_time(e2), {NiceName(f), f}});
    }
    std::sort(v.begin(), v.end(),
              [](auto& a, auto& b) { return a.first != b.first ? a.first > b.first : a.second.file < b.second.file; });
    std::vector<FoundWall> o;
    for (auto& x : v) o.push_back(std::move(x.second));
    return o;
}
