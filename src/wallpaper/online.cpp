#include "online.h"
#include "library.h"
#include <winhttp.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
namespace fs = std::filesystem;

const std::vector<const char*> kStyles{"Shooters", "Racing", "Fantasy", "Sci-fi",          "Building",
                                       "Sport",    "Horror", "Calm",    "Adventure & more"};

struct Series {
    const char *start, *name;  // what the title starts with, and the series if it is called something else
    const char* style;
};

static const Series kSeries[] = {
    {"R6 ", "Rainbow Six", "Shooters"},
    {"VALORANT", 0, "Shooters"},
    {"ARC Raiders", 0, "Shooters"},
    {"Helldivers", 0, "Shooters"},
    {"Ready or Not", 0, "Shooters"},
    {"Marvel Rivals", 0, "Shooters"},
    {"Deep Rock", "Deep Rock Galactic", "Shooters"},
    {"Space Marine", "Space Marine", "Shooters"},
    {"Mecha BREAK", 0, "Sci-fi"},
    {"ARMORED CORE", 0, "Sci-fi"},
    {"EA College", "EA SPORTS", "Sport"},
    {"MLB", 0, "Sport"},
    {"skate", 0, "Sport"},
    {"WoW ", "World of Warcraft", "Fantasy"},
    {"A Minecraft", "Minecraft", "Building"},
    {"New World", 0, "Fantasy"},
    {"Monster Hunter", 0, "Fantasy"},
    {"Hades", 0, "Fantasy"},
    {"Little Nightmares", 0, "Horror"},
    {"PowerWash", "PowerWash Simulator", "Calm"},
    {"NINJA GAIDEN", 0, "Adventure & more"},
    {"Candy Crush", 0, "Adventure & more"},
    {"Call of Duty", 0, "Shooters"},
    {"Battlefield", 0, "Shooters"},
    {"Halo", 0, "Shooters"},
    {"Gears", "Gears of War", "Shooters"},
    {"Tom Clancy's Rainbow Six", "Rainbow Six", "Shooters"},
    {"Rainbow Six", 0, "Shooters"},
    {"Tom Clancy", 0, "Shooters"},
    {"The Division", 0, "Shooters"},
    {"Overwatch", 0, "Shooters"},
    {"Apex Legends", 0, "Shooters"},
    {"Destiny", 0, "Shooters"},
    {"DOOM", 0, "Shooters"},
    {"Wolfenstein", 0, "Shooters"},
    {"Titanfall", 0, "Shooters"},
    {"Delta Force", 0, "Shooters"},
    {"Fortnite", 0, "Shooters"},
    {"PUBG", 0, "Shooters"},
    {"PLAYERUNKNOWN", "PUBG", "Shooters"},
    {"Counter-Strike", 0, "Shooters"},
    {"Far Cry", 0, "Shooters"},
    {"Borderlands", 0, "Shooters"},
    {"Quake", 0, "Shooters"},
    {"High On Life", 0, "Shooters"},
    {"Sniper Elite", 0, "Shooters"},
    {"Marathon", 0, "Shooters"},
    {"Forza Horizon", 0, "Racing"},
    {"Forza", "Forza Motorsport", "Racing"},
    {"Need for Speed", 0, "Racing"},
    {"The Crew", 0, "Racing"},
    {"F1", 0, "Racing"},
    {"DiRT", 0, "Racing"},
    {"Crash Team R", "Crash Bandicoot", "Racing"},
    {"Hot Wheels", 0, "Racing"},
    {"Euro Truck", 0, "Racing"},
    {"Assetto Corsa", 0, "Racing"},
    {"BeamNG", 0, "Racing"},
    {"Diablo", 0, "Fantasy"},
    {"The Elder Scrolls", "The Elder Scrolls", "Fantasy"},
    {"Elder Scrolls", "The Elder Scrolls", "Fantasy"},
    {"Skyrim", "The Elder Scrolls", "Fantasy"},
    {"The Witcher", 0, "Fantasy"},
    {"World of Warcraft", 0, "Fantasy"},
    {"Hogwarts", "Hogwarts Legacy", "Fantasy"},
    {"Dragon Age", 0, "Fantasy"},
    {"DRAGON BALL", "Dragon Ball", 0},
    {"Middle-earth", 0, "Fantasy"},
    {"Fable", 0, "Fantasy"},
    {"Ori and", "Ori", "Fantasy"},
    {"Path of Exile", 0, "Fantasy"},
    {"Avowed", 0, "Fantasy"},
    {"Final Fantasy", 0, "Fantasy"},
    {"Elden Ring", 0, "Fantasy"},
    {"Dark Souls", 0, "Fantasy"},
    {"Baldur", "Baldur's Gate", "Fantasy"},
    {"Hellblade", "Hellblade", "Fantasy"},
    {"Senua", "Hellblade", "Fantasy"},
    {"Age of Mythology", 0, "Fantasy"},
    {"Terraria", 0, "Building"},
    {"Starfield", 0, "Sci-fi"},
    {"Fallout", 0, "Sci-fi"},
    {"Cyberpunk", "Cyberpunk 2077", "Sci-fi"},
    {"Star Wars", 0, "Sci-fi"},
    {"Mass Effect", 0, "Sci-fi"},
    {"The Outer Worlds", 0, "Sci-fi"},
    {"Deus Ex", 0, "Sci-fi"},
    {"Avatar", 0, "Sci-fi"},
    {"No Man's Sky", 0, "Sci-fi"},
    {"Dune", 0, "Sci-fi"},
    {"Warframe", 0, "Sci-fi"},
    {"Metro ", "Metro", "Sci-fi"},
    {"Prey", 0, "Sci-fi"},
    {"Crackdown", 0, "Sci-fi"},
    {"Titan Quest", 0, "Fantasy"},
    {"Minecraft", 0, "Building"},
    {"Roblox", 0, "Building"},
    {"Lego", "LEGO", "Building"},
    {"Grounded", 0, "Building"},
    {"Palworld", 0, "Building"},
    {"Age of Empires", 0, "Building"},
    {"Cities", "Cities: Skylines", "Building"},
    {"Satisfactory", 0, "Building"},
    {"Farming Simulator", 0, "Building"},
    {"Stardew Valley", 0, "Building"},
    {"Rust", 0, "Building"},
    {"EA SPORTS FC", 0, "Sport"},
    {"FIFA", 0, "Sport"},
    {"EA SPORTS", 0, "Sport"},
    {"EA Sports", "EA SPORTS", "Sport"},
    {"Madden", 0, "Sport"},
    {"NBA", "NBA 2K", "Sport"},
    {"NHL", 0, "Sport"},
    {"WWE", 0, "Sport"},
    {"UFC", 0, "Sport"},
    {"Football Manager", 0, "Sport"},
    {"PGA", 0, "Sport"},
    {"Rocket League", 0, "Sport"},
    {"Tony Hawk", 0, "Sport"},
    {"Resident Evil", 0, "Horror"},
    {"Dead Rising", 0, "Horror"},
    {"Dead by Daylight", 0, "Horror"},
    {"Dying Light", 0, "Horror"},
    {"Dead Space", 0, "Horror"},
    {"Silent Hill", 0, "Horror"},
    {"Alan Wake", 0, "Horror"},
    {"State of Decay", 0, "Horror"},
    {"The Evil Within", 0, "Horror"},
    {"Back 4 Blood", 0, "Horror"},
    {"S.T.A.L.K.E.R", "S.T.A.L.K.E.R. 2", "Horror"},
    {"Assassin's Creed", 0, 0},
    {"Sea of Thieves", 0, 0},
    {"Microsoft Flight Sim", "Microsoft Flight Simulator", "Calm"},
    {"Grand Theft Auto", 0, 0},
    {"Red Dead", "Red Dead Redemption", 0},
};

// Curly quotes and dashes become plain ones, and trade mark signs go, so names match however they are written
std::string PlainText(std::string s) {
    static const std::pair<const char*, const char*> swaps[] = {
        {"\xC2\xAE", ""},       {"\xE2\x84\xA2", ""},  {"\xC2\xA0", " "},     {"\xE2\x80\x99", "'"},
        {"\xE2\x80\x98", "'"},  {"\xE2\x80\x93", "-"}, {"\xE2\x80\x94", "-"}, {"\xE2\x80\x9C", "\""},
        {"\xE2\x80\x9D", "\""}, {"\xEF\xBF\xBD", ""},  {"&amp;", "&"}};
    for (auto& [a, b] : swaps)
        for (size_t i; (i = s.find(a)) != s.npos;) s.replace(i, strlen(a), b);
    for (size_t i; (i = s.find("  ")) != s.npos;) s.erase(i, 1);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    while (!s.empty() && s.front() == ' ') s.erase(0, 1);
    return s;
}

std::pair<std::string, std::string> SortGame(const std::string& raw) {
    auto name = PlainText(raw);
    const char* other = kStyles.back();
    for (auto& s : kSeries)
        if (!_strnicmp(name.c_str(), s.start, strlen(s.start)))
            return {s.name ? s.name : s.start, s.style ? s.style : other};
    auto cut = name.size();
    for (auto* x : {":", " - ", " (", ", Season", " Launch", " Season "}) cut = std::min(cut, name.find(x));
    auto game = PlainText(name.substr(0, cut));
    return {game.empty() ? name : game, other};
}

bool SafePicture(const std::string& p) {
    // /ab/cd/abcdxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx.jpg
    if (p.size() != 47 || (!p.ends_with(".jpg") && !p.ends_with(".png"))) return false;
    for (int i = 0; i < 43; i++) {
        bool slash = i == 0 || i == 3 || i == 6, dash = i == 15 || i == 20 || i == 25 || i == 30;
        if (slash ? p[i] != '/' : dash ? p[i] != '-' : !strchr("0123456789abcdef", p[i]) || !p[i]) return false;
    }
    return true;
}

// One piece of text from the list, with its \ codes turned back into letters
std::string JsonText(std::string_view t, const char* key) {
    auto k = t.find("\"" + std::string(key) + "\"");
    if (k == t.npos || (k = t.find(':', k)) == t.npos || (k = t.find('"', k)) == t.npos) return {};
    std::string o;
    for (k++; k < t.size() && t[k] != '"'; k++) {
        if (t[k] != '\\' || k + 1 >= t.size()) {
            o += t[k];
            continue;
        }
        if (t[++k] == 'u' && k + 4 < t.size()) {
            o += U8(std::wstring(1, (wchar_t)strtoul(std::string(t.substr(k + 1, 4)).c_str(), nullptr, 16)));
            k += 4;
        } else
            o += t[k];
    }
    return o;
}

std::vector<OnlineWall> ReadOnlineList(const std::string& text) {
    std::vector<OnlineWall> v;
    std::set<std::string> clean;  // names that also come without a logo, which looks better behind icons
    static const char kNoLogo[] = " (Logoless)";
    for (size_t i = 0; (i = text.find('{', i)) != text.npos && v.size() < 3000;) {
        // Find the end of this entry, skipping anything inside quotes
        size_t e = i + 1;
        for (bool in = false; e < text.size() && (in || text[e] != '}'); e++) {
            if (in && text[e] == '\\')
                e++;
            else if (text[e] == '"')
                in = !in;
        }
        if (e >= text.size()) break;
        std::string_view t(text.data() + i, e - i);
        i = e;
        auto path = [&](const char* key) {
            auto p = JsonText(t, key);
            return p.substr(0, p.find('?'));
        };
        OnlineWall w{PlainText(JsonText(t, "title")), "", "", path("preview"), path("widescreen")};
        if (w.name.empty() || JsonText(t, "category").find("games") == std::string::npos || !SafePicture(w.preview) ||
            !SafePicture(w.full))
            continue;
        bool advert = false;  // Xbox's own promotions, not games
        for (auto* x : {"XBOX", "Jump In", "Power Your Dreams", "Power On", "Creator Series", "Women in", "ZOA",
                        "25th Anniversary", "International", "Presenting"})
            advert |= !_strnicmp(w.name.c_str(), x, strlen(x));
        if (advert) continue;
        if (w.name.starts_with("Title: ")) w.name.erase(0, 7);  // a slip on Xbox's side
        if (w.name.size() > sizeof kNoLogo && !_stricmp(w.name.c_str() + w.name.size() - sizeof kNoLogo + 1, kNoLogo)) {
            w.name.resize(w.name.size() - sizeof kNoLogo + 1);
            clean.insert(w.name);
            w.style = "clean";
        }
        std::tie(w.game, w.style) = std::pair{SortGame(w.name).first, w.style};
        v.push_back(w);
    }
    std::erase_if(v, [&](auto& w) { return w.style.empty() && clean.contains(w.name); });
    for (auto& w : v) w.style = SortGame(w.name).second;
    return v;
}

bool AllowedSite(const std::wstring& host) {
    // Steam's pictures and trailers come from whichever of its own servers is nearest, such as video.akamai
    return host == L"www.xbox.com" || host == L"assets.xboxservices.com" || host == L"store.steampowered.com" ||
           ((host.starts_with(L"shared.") || host.starts_with(L"video.")) && host.ends_with(L".steamstatic.com"));
}

bool Fetch(const std::wstring& url, size_t max, std::stop_token st, std::string* out) {
    out->clear();
    URL_COMPONENTS u{sizeof u};
    u.dwHostNameLength = u.dwUrlPathLength = u.dwExtraInfoLength = (DWORD)-1;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &u) || u.nScheme != INTERNET_SCHEME_HTTPS) return false;
    std::wstring host(u.lpszHostName, u.dwHostNameLength), path(u.lpszUrlPath, u.dwUrlPathLength + u.dwExtraInfoLength);
    if (!AllowedSite(host)) return false;

    struct Net {
        HINTERNET h;

        ~Net() {
            if (h) WinHttpCloseHandle(h);
        }
    };

    Net s{WinHttpOpen(L"Nightsweep", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0)};
    if (!s.h) return false;
    WinHttpSetTimeouts(s.h, 5000, 5000, 5000, 5000);
    Net c{WinHttpConnect(s.h, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!c.h) return false;
    Net r{WinHttpOpenRequest(c.h, L"GET", path.c_str(), nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE)};
    if (!r.h) return false;
    DWORD never = WINHTTP_OPTION_REDIRECT_POLICY_NEVER, off = WINHTTP_DISABLE_COOKIES, code = 0, n = sizeof code;
    WinHttpSetOption(r.h, WINHTTP_OPTION_REDIRECT_POLICY, &never, sizeof never);
    WinHttpSetOption(r.h, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off);
    if (st.stop_requested() || !WinHttpSendRequest(r.h, nullptr, 0, nullptr, 0, 0, 0) ||
        !WinHttpReceiveResponse(r.h, nullptr) ||
        !WinHttpQueryHeaders(r.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &n, nullptr) ||
        code != 200)
        return false;
    std::string part(64 * 1024, 0);
    while (!st.stop_requested()) {
        DWORD got = 0;
        if (!WinHttpReadData(r.h, part.data(), (DWORD)part.size(), &got)) return false;
        if (!got) {
            // A dropped connection can look like the end, so compare with the promised length
            DWORD len = 0;
            n = sizeof len;
            return !WinHttpQueryHeaders(r.h, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &len,
                                        &n, nullptr) ||
                   len == out->size();
        }
        if (out->size() + got > max) return false;
        out->append(part, 0, got);
    }
    return false;
}

static std::wstring PreviewFile(const OnlineWall& w) {
    auto t = Env(L"TEMP");
    return t.empty() ? t : t + L"\\Nightsweep previews\\" + W(w.preview.substr(7));
}

std::wstring OnlineWalls::OldFile(const OnlineWall& w) {
    return Env(L"LOCALAPPDATA") + L"\\Nightsweep\\Wallpapers\\" + W(w.full.substr(7));
}

std::wstring DownloadName(const std::string& from, const std::string& code, const std::wstring& ending) {
    std::wstring name;
    for (wchar_t c : W(from)) {
        if (c == L':' || c == L'|')
            name += L" -";
        else if (c >= 32 && !wcschr(L"<>\"/\\|?*", c))
            name += c;
    }
    for (size_t i; (i = name.find(L"  ")) != name.npos;) name.erase(i, 1);
    if (name.size() > 80) name.resize(80);
    if (!name.empty() && name.back() >= 0xD800 && name.back() < 0xDC00) name.pop_back();  // half a letter
    while (!name.empty() && name.back() == L' ') name.pop_back();
    return DownloadFolder() + L"\\" + name + L" (" + W(code) + L")" + ending;
}

std::wstring OnlineWalls::FullFile(const OnlineWall& w) {
    return DownloadName(w.name, w.full.substr(7, 8), W(w.full.substr(43)));  // the start of its address
}

bool WriteWhole(const std::wstring& to, const std::string& data) {
    std::error_code e;
    if (to.empty() || data.empty()) return false;
    fs::create_directories(fs::path(to).parent_path(), e);
    auto part = to + L"." + std::to_wstring(GetCurrentProcessId()) + L".part";  // two copies may be open
    {
        std::ofstream f(fs::path(part), std::ios::binary);
        f.write(data.data(), (std::streamsize)data.size());
        f.close();
        if (!f) {
            fs::remove(part, e);
            return false;
        }
    }
    fs::rename(part, to, e);
    if (!e) return true;
    fs::remove(part, e);
    return fs::is_regular_file(to, e);
}

// Downloads a picture unless it is already there
bool SavePicture(const std::wstring& url, const std::wstring& to, size_t max, std::stop_token st) {
    std::error_code e;
    if (fs::is_regular_file(to, e)) return true;
    std::string data;
    return Fetch(url, max, st, &data) && (data.starts_with("\xFF\xD8\xFF") || data.starts_with("\x89PNG")) &&
           WriteWhole(to, data);
}

static bool Save(const std::string& from, const std::wstring& to, size_t max, std::stop_token st) {
    return !to.empty() && SafePicture(from) &&
           SavePicture(L"https://assets.xboxservices.com/assets" + W(from), to, max, st);
}

void Workers::Finish() {
    for (auto& w : workers) w.request_stop();
    workers.clear();  // waits for them
}

void Workers::Work(std::stop_token st) {
    while (true) {
        std::function<void(std::stop_token)> job;
        {
            std::unique_lock l(m);
            if (!wake.wait(l, st, [&] { return !jobs.empty(); })) return;
            job = std::move(jobs.front());
            jobs.pop_front();
        }
        job(st);
        PostMessageW(tell, WM_NULL, 0, 0);
    }
}

void Workers::Add(std::function<void(std::stop_token)> job, bool first) {
    first ? jobs.push_front(std::move(job)) : jobs.push_back(std::move(job));
    while (workers.size() < 4) workers.emplace_back([this](std::stop_token st) { Work(st); });
    wake.notify_one();
}

OnlineWalls::State OnlineWalls::Now() {
    std::lock_guard l(m);
    return state;
}

void OnlineWalls::Load() {
    std::lock_guard l(m);
    if (state == Loading || state == Ready) return;
    state = Loading;
    Add([this](std::stop_token st) {
        std::string text;
        std::vector<OnlineWall> v;
        if (Fetch(L"https://www.xbox.com/en-US/wallpapers/JS/wallpapers-Sheet.js", 8'000'000, st, &text))
            v = ReadOnlineList(text);
        std::lock_guard l2(m);
        list = std::move(v);
        state = list.empty() ? Failed : Ready;
    });
}

std::wstring OnlineWalls::Preview(const OnlineWall& w) {
    std::lock_guard l(m);
    auto& p = previews[w.preview];
    if (p == kDone) return PreviewFile(w);
    if (p == kWaiting || GetTickCount64() < p) return {};
    p = kWaiting;
    Add([this, w](std::stop_token st) {
        bool ok = Save(w.preview, PreviewFile(w), 5'000'000, st);
        std::lock_guard l2(m);
        previews[w.preview] = ok ? kDone : GetTickCount64() + 15'000;
    });
    return {};
}

void OnlineWalls::Pick(const OnlineWall& w) {
    std::lock_guard l(m);
    if (picking == w.full) return;
    picking = w.full;
    Add(
        [this, w](std::stop_token st) {
            DownloadFolder(true);
            bool ok = Save(w.full, FullFile(w), 40'000'000, st);
            std::lock_guard l2(m);
            if (picking != w.full) return;  // a different one was picked since
            picking.clear();
            picked = ok ? FullFile(w) : L"";
        },
        true);
}

bool OnlineWalls::Picking(const OnlineWall& w) {
    std::lock_guard l(m);
    return picking == w.full;
}

bool OnlineWalls::TakePicked(std::wstring* file) {
    std::lock_guard l(m);
    if (!picked) return false;
    *file = *picked;
    picked.reset();
    return true;
}
