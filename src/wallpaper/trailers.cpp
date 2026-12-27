#include "trailers.h"
#include <algorithm>
#include <cstring>
#include <filesystem>
namespace fs = std::filesystem;

const std::vector<LiveGame> kLiveGames{
    {3240220, "Grand Theft Auto V"},
    {1938090, "Call of Duty"},
    {1091500, "Cyberpunk 2077"},
    {1245620, "Elden Ring"},
    {1174180, "Red Dead Redemption 2"},
    {2807960, "Battlefield 6"},
    {730, "Counter-Strike 2"},
    {292030, "The Witcher 3"},
    {1551360, "Forza Horizon 5"},
    {1240440, "Halo Infinite"},
    {553850, "Helldivers 2"},
    {2767030, "Marvel Rivals"},
    {1086940, "Baldur's Gate 3"},
    {2358720, "Black Myth: Wukong"},
    {1172470, "Apex Legends"},
    {359550, "Rainbow Six Siege"},
    {2215430, "Ghost of Tsushima"},
    {1593500, "God of War"},
    {1817070, "Marvel's Spider-Man"},
    {782330, "DOOM Eternal"},
    {489830, "Skyrim"},
    {377160, "Fallout 4"},
    {1716740, "Starfield"},
    {990080, "Hogwarts Legacy"},
    {2246340, "Monster Hunter Wilds"},
    {2050650, "Resident Evil 4"},
    {1888930, "The Last of Us"},
    {1151640, "Horizon Zero Dawn"},
    {814380, "Sekiro"},
    {374320, "Dark Souls III"},
    {252490, "Rust"},
    {578080, "PUBG"},
    {1085660, "Destiny 2"},
    {230410, "Warframe"},
    {275850, "No Man's Sky"},
    {1172620, "Sea of Thieves"},
    {1623730, "Palworld"},
    {105600, "Terraria"},
    {413150, "Stardew Valley"},
    {892970, "Valheim"},
    {1030300, "Hollow Knight: Silksong"},
    {1145350, "Hades II"},
    {381210, "Dead by Daylight"},
    {1364780, "Street Fighter 6"},
    {1778820, "Tekken 8"},
    {570, "Dota 2"},
};

std::vector<LiveGame> InstalledLive(const std::vector<FoundWall>& art) {
    std::vector<LiveGame> v;
    for (auto& a : art) {  // Steam keeps each game's artwork under its number
        auto cut = a.file.rfind(L"librarycache");
        if (cut == a.file.npos) continue;
        for (auto& p : fs::path(a.file.substr(cut))) {
            auto s = p.wstring();
            int id = (int)wcstol(s.c_str(), nullptr, 10);
            if (id > 0 && (s.find_first_not_of(L"0123456789") == s.npos || s.ends_with(L"_library_hero.jpg"))) {
                v.push_back({id, a.name});
                break;
            }
        }
    }
    return v;
}

bool SafeTrailer(const std::string& a) {
    static const std::string start = "https://video.", site = ".steamstatic.com/store_trailers/";
    if (!a.starts_with(start) || a.size() > 300 || a.find("..") != a.npos) return false;
    auto s = a.find(site);
    if (s == a.npos || a.find_first_not_of("abcdefghijklmnopqrstuvwxyz", start.size()) != s) return false;
    return a.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_/", s + site.size()) == a.npos && a.back() == '/';
}

static long Number(std::string_view t, const char* key) {
    auto k = t.find("\"" + std::string(key) + "\":");
    return k == t.npos ? 0 : strtol(std::string(t.substr(k + strlen(key) + 3, 12)).c_str(), nullptr, 10);
}

std::vector<Trailer> ReadTrailers(const std::string& text) {
    std::vector<Trailer> v;
    auto i = text.find("\"movies\":[");
    while (i != text.npos && (i = text.find("{\"id\":", i)) != text.npos && v.size() < 60) {
        auto e = text.find("{\"id\":", i + 1);
        std::string_view t(text.data() + i, std::min(e, text.size()) - i);
        i = e;
        Trailer w{(int)Number(t, "id"), PlainText(JsonText(t, "name")), JsonText(t, "thumbnail"),
                  JsonText(t, "hls_h264")};
        w.folder = w.folder.substr(0, w.folder.find('?'));
        w.folder = w.folder.substr(0, w.folder.rfind('/') + 1);
        if (w.id > 0 && w.id < 1 << 28 && SafeTrailer(w.folder)) v.push_back(std::move(w));
    }
    return v;
}

std::vector<LiveGame> ReadSearch(const std::string& text) {
    std::vector<LiveGame> v;
    static const char kApp[] = "{\"type\":\"app\"";
    for (auto i = text.find(kApp); i != text.npos;) {
        auto e = text.find(kApp, i + 1);
        std::string_view t(text.data() + i, std::min(e, text.size()) - i);
        LiveGame g{(int)Number(t, "id"), PlainText(JsonText(t, "name"))};
        if (g.id > 0 && !g.name.empty()) v.push_back(std::move(g));
        i = e;
    }
    return v;
}

static std::vector<std::string> Lines(const std::string& text) {
    std::vector<std::string> v;
    for (size_t i = 0, e; i < text.size(); i = e + 1) {
        e = std::min(text.find('\n', i), text.size());
        auto l = text.substr(i, e - i);
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
        if (!l.empty()) v.push_back(l);
    }
    return v;
}

// The names inside the lists must stay inside the trailer's own folder
static bool SafeName(const std::string& n) {
    return !n.empty() && n.size() < 120 && n[0] != '/' && n.find("..") == n.npos &&
           n.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-./") == n.npos;
}

std::string BestVideo(const std::string& text) {
    std::string best;
    int most = 0, tall = 0;
    for (auto& l : Lines(text)) {
        auto r = l.find("RESOLUTION=");
        if (l[0] == '#') {
            if (r != l.npos) tall = atoi(l.c_str() + l.find('x', r) + 1);
        } else if (SafeName(l) && tall <= 1080 && tall > most) {
            most = tall;
            best = l;
        }
    }
    return best;
}

Pieces ReadPieces(const std::string& text, Part part) {
    Pieces p;
    std::vector<double> lengths;
    double next = 0, all = 0;
    for (auto& l : Lines(text)) {
        if (l.starts_with("#EXT-X-MAP:URI=\""))
            p.first = l.substr(16, l.find('"', 16) - 16);
        else if (l.starts_with("#EXTINF:"))
            next = std::clamp(atof(l.c_str() + 8), .1, 60.);
        else if (l[0] != '#') {
            if (!SafeName(l)) return {};
            p.rest.push_back(l);
            lengths.push_back(next);
            all += next;
        }
    }
    if (!SafeName(p.first) || p.rest.empty()) return {};
    // Thirty seconds, leaving out the first and last few, where the age rating and logos usually are
    double want = part == Part::All ? 180 : 30, edge = part == Part::All || all < want + 12 ? 0 : 6;
    double from = part == Part::Middle ? (all - want) / 2 : part == Part::End ? all - want - edge : edge;
    double at = 0, had = 0;
    std::vector<std::string> keep;
    for (size_t i = 0; i < p.rest.size(); at += lengths[i++])
        if (at + lengths[i] / 2 >= from && had < want) {
            keep.push_back(p.rest[i]);
            had += lengths[i];
        }
    p.rest = std::move(keep);
    return p;
}

/* An MP4 is a row of boxes, each starting with its size and a four letter name */
static uint32_t Big(const std::string& d, size_t i) {
    return uint32_t((BYTE)d[i]) << 24 | (BYTE)d[i + 1] << 16 | (BYTE)d[i + 2] << 8 | (BYTE)d[i + 3];
}

static bool Boxes(const std::string& d, size_t i, size_t end,
                  const std::function<bool(const char*, size_t, size_t)>& f) {
    while (i < end) {
        if (end - i < 8) return false;
        size_t n = Big(d, i);
        if (n < 8 || n > end - i) return false;
        if (!f(d.data() + i + 4, i, n)) return false;
        i += n;
    }
    return true;
}

std::string JoinPieces(const std::string& first, const std::vector<std::string>& rest) {
    std::string out;
    bool described = false, ok = Boxes(first, 0, first.size(), [&](const char* name, size_t i, size_t n) {
                                described |= !memcmp(name, "moov", 4);
                                out.append(first, i, n);
                                return true;
                            });
    if (!ok || !described || rest.empty()) return {};
    std::optional<uint64_t> zero;
    for (auto& piece : rest) {
        bool video = false;
        ok = Boxes(piece, 0, piece.size(), [&](const char* name, size_t i, size_t n) {
            bool moof = !memcmp(name, "moof", 4), data = !memcmp(name, "mdat", 4);
            if (!moof && !data) return true;  // indexes that would point to the wrong place now
            size_t put = out.size();
            out.append(piece, i, n);
            video |= data;
            if (!moof) return true;
            return Boxes(piece, i + 8, i + n, [&](const char* name2, size_t j, size_t n2) {
                if (memcmp(name2, "traf", 4)) return true;
                return Boxes(piece, j + 8, j + n2, [&](const char* name3, size_t k, size_t n3) {
                    if (memcmp(name3, "tfdt", 4)) return true;  // when this piece starts
                    bool wide = n3 >= 20 && piece[k + 8] == 1;
                    if (!wide && n3 < 16) return false;
                    uint64_t t = wide ? uint64_t(Big(piece, k + 12)) << 32 | Big(piece, k + 16) : Big(piece, k + 12);
                    if (!zero) zero = t;
                    if (t < *zero) return false;
                    t -= *zero;
                    for (int b = wide ? 7 : 3, x = 0; b >= 0; b--, x++)
                        out[put + (k - i) + 12 + x] = char(t >> (b * 8) & 255);
                    return true;
                });
            });
        });
        if (!ok || !video || !zero) return {};
    }
    return out;
}

std::shared_ptr<const LiveWalls::Found> LiveWalls::Trailers(int game) {
    std::lock_guard l(m);
    auto& [found, again] = games[game];
    if (found && (!found->failed || GetTickCount64() < again)) return found;
    found = std::make_shared<Found>();
    again = ~0ull;
    Add([this, game](std::stop_token st) {
        auto f = std::make_shared<Found>();
        std::string text;
        f->failed = !Fetch(
            L"https://store.steampowered.com/api/appdetails?l=english&filters=movies&appids=" + std::to_wstring(game),
            4'000'000, st, &text);
        f->trailers = ReadTrailers(text);
        f->ready = !f->failed;
        std::lock_guard l2(m);
        games[game] = {f, GetTickCount64() + 30'000};
    });
    return found;
}

std::wstring LiveWalls::Thumb(const Trailer& t) {
    std::lock_guard l(m);
    auto to = Env(L"TEMP") + L"\\Nightsweep previews\\steam-" + std::to_wstring(t.id) + L".jpg";
    auto& p = thumbs[t.id];
    if (p == 2) return to;
    if (p == 1 || GetTickCount64() < p) return {};
    p = 1;
    Add([this, t, to](std::stop_token st) {
        bool ok = SavePicture(W(t.thumb), to, 3'000'000, st);
        std::lock_guard l2(m);
        thumbs[t.id] = ok ? 2 : GetTickCount64() + 15'000;
    });
    return {};
}

void LiveWalls::Search(const std::string& words) {
    std::wstring term;
    for (BYTE c : words) {
        wchar_t x[8];
        swprintf_s(x, isalnum(c) ? L"%c" : L"%%%02X", c);
        term += x;
    }
    std::lock_guard l(m);
    if (term.empty() || words == wanted) return;
    wanted = words;
    searching = true;
    results.clear();
    Add(
        [this, words, term](std::stop_token st) {
            std::string text;
            Fetch(L"https://store.steampowered.com/api/storesearch/?l=english&cc=GB&term=" + term, 2'000'000, st,
                  &text);
            std::lock_guard l2(m);
            if (words != wanted) return;  // something else has been typed since
            results = ReadSearch(text);
            searching = false;
        },
        true);
}

bool LiveWalls::Searching() {
    std::lock_guard l(m);
    return searching;
}

std::vector<LiveGame> LiveWalls::Results() {
    std::lock_guard l(m);
    return results;
}

std::wstring LiveWalls::File(const std::string& game, const Trailer& t, Part part) {
    char code[12];
    snprintf(code, sizeof code, "%08x", unsigned(t.id) | unsigned(part) << 28);
    auto name = t.name;  // many trailers already start with the game's name
    if (_strnicmp(name.c_str(), game.c_str(), game.size())) name = game + (name.empty() ? "" : ": " + name);
    return DownloadName(name, code, L".mp4");
}

void LiveWalls::Pick(const std::string& game, const Trailer& t, Part part) {
    std::lock_guard l(m);
    if (picking) return;  // one at a time
    picking = t.id;
    percent = 0;
    Add(
        [this, game, t, part](std::stop_token st) {
            DownloadFolder(true);
            auto to = File(game, t, part);
            auto get = [&]() -> bool {
                std::error_code e;
                if (fs::is_regular_file(to, e)) return true;
                std::string text, first;
                auto in = W(t.folder);
                if (!SafeTrailer(t.folder) || !Fetch(in + L"hls_264_master.m3u8", 200'000, st, &text)) return false;
                auto best = BestVideo(text);
                if (best.empty() || !Fetch(in + W(best), 500'000, st, &text)) return false;
                auto p = ReadPieces(text, part);
                if (p.rest.empty() || !Fetch(in + W(p.first), 1'000'000, st, &first)) return false;
                std::vector<std::string> all;
                size_t size = 0;
                for (auto& x : p.rest) {
                    std::string one;
                    if (!Fetch(in + W(x), 30'000'000, st, &one) && !Fetch(in + W(x), 30'000'000, st, &one))
                        return false;
                    if ((size += one.size()) > 400'000'000) return false;
                    all.push_back(std::move(one));
                    {
                        std::lock_guard l2(m);
                        percent = int(all.size() * 100 / p.rest.size());
                    }
                    PostMessageW(tell, WM_NULL, 0, 0);
                }
                return WriteWhole(to, JoinPieces(first, all));
            };
            bool ok = get();
            std::lock_guard l2(m);
            picking = 0;
            picked = ok ? to : L"";
        },
        true);
}

int LiveWalls::Progress(const Trailer& t) {
    std::lock_guard l(m);
    return picking == t.id ? percent : -1;
}

bool LiveWalls::TakePicked(std::wstring* file) {
    std::lock_guard l(m);
    if (!picked) return false;
    *file = *picked;
    picked.reset();
    return true;
}
