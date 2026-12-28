// Everything here happens inside one dummy folder that the test makes for itself. Your real files and settings are
// never touched.
#include "clean.h"
#include "debloat.h"
#include "games.h"
#include "history.h"
#include "important.h"
#include "laptop.h"
#include "library.h"
#include "online.h"
#include "tools.h"
#include "discord.h"
#include "trailers.h"
#include "media.h"
#include "misc.h"
#include "parts.h"
#include "startup.h"
#include "storage.h"
#include "sysinfo.h"
#include "tweaks.h"
#include "usb.h"
#include "wallpaper.h"
#include <unknwn.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Management.Deployment.h>
#include <algorithm>
#include <set>
#include <thread>
#include <filesystem>
#include <fstream>
#include <iostream>
namespace fs = std::filesystem;
static int bad, good;
#define OK(name, x) ((x) ? (void)good++ : (void)(bad++, std::cout << "FAIL " << name << "\n"))

static void Put(const fs::path& p, const std::string& s) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << s;
}

static void Age(const fs::path& p, int days) {
    bool d = fs::is_directory(p);
    HANDLE h = CreateFileW(p.c_str(), FILE_WRITE_ATTRIBUTES, 7, nullptr, OPEN_EXISTING,
                           d ? FILE_FLAG_BACKUP_SEMANTICS : 0, nullptr);
    auto t = NowTicks() - days * kDay;
    FILETIME f{(DWORD)t, (DWORD)(t >> 32)};
    SetFileTime(h, &f, &f, &f);
    CloseHandle(h);
}

// Draws the wallpaper scenes and a tiny GIF into memory, using Windows' own software graphics
static void Pictures(const fs::path& T) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                      D3D11_SDK_VERSION, &dev, nullptr, &ctx);
    OK("software graphics", dev != nullptr);
    if (!dev) return;
    const int w = 160, h = 90;
    D3D11_TEXTURE2D_DESC d{};
    d.Width = w;
    d.Height = h;
    d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1;
    d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.BindFlags = D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> tex, copy;
    ComPtr<ID3D11RenderTargetView> to;
    dev->CreateTexture2D(&d, nullptr, &tex);
    dev->CreateRenderTargetView(tex.Get(), nullptr, &to);
    d.Usage = D3D11_USAGE_STAGING;
    d.BindFlags = 0;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    dev->CreateTexture2D(&d, nullptr, &copy);
    auto read = [&] {
        std::vector<uint32_t> v;
        D3D11_MAPPED_SUBRESOURCE m;
        ctx->CopyResource(copy.Get(), tex.Get());
        if (FAILED(ctx->Map(copy.Get(), 0, D3D11_MAP_READ, 0, &m))) return v;
        for (int y = 0; y < h; y++) {
            auto* row = (uint32_t*)((BYTE*)m.pData + y * m.RowPitch);
            v.insert(v.end(), row, row + w);
        }
        ctx->Unmap(copy.Get(), 0);
        return v;
    };
    Painter p(dev.Get(), ctx.Get());
    for (int i = 0; i < (int)kScenes.size(); i++) {
        std::string name = kScenes[i].name;
        OK("draws " + name + " " + p.error, p.DrawScene(i, 20, to.Get(), w, h));
        auto a = read();
        p.DrawScene(i, 23, to.Get(), w, h);
        auto b = read();
        std::set<uint32_t> colours(a.begin(), a.end());
        int moved = 0;
        for (size_t k = 0; k < a.size() && k < b.size(); k++) moved += a[k] != b[k];
        OK(name + " has a picture", colours.size() > 200);
        OK(name + " moves", moved > w * h / 50);
    }
    for (int i = 1; i < (int)kEffects.size(); i++) {
        p.DrawScene(0, 20, to.Get(), w, h);
        auto plain = read();
        std::string name = kEffects[i].name;
        OK("draws " + name + " " + p.error, p.DrawEffect(i, 20, to.Get(), w, h));
        auto a = read();
        p.DrawScene(0, 20, to.Get(), w, h);
        p.DrawEffect(i, 21, to.Get(), w, h);
        OK(name + " shows over a wallpaper and moves", a != plain && a != read());
    }
    OK("no effect draws nothing", !p.DrawEffect(0, 1, to.Get(), w, h) && !p.DrawEffect(99, 1, to.Get(), w, h));
    p.light = .5f;
    p.DrawScene(0, 20, to.Get(), w, h);
    auto dim = read();
    p.light = 1;
    p.DrawScene(0, 20, to.Get(), w, h);
    auto full = read();
    uint64_t sum[2]{};
    for (size_t k = 0; k < full.size(); k++) sum[0] += dim[k] >> 16 & 255, sum[1] += full[k] >> 16 & 255;
    OK("dims the picture", sum[0] > sum[1] * 4 / 10 && sum[0] < sum[1] * 6 / 10);
    OK("ignores a scene that isn't there", !p.DrawScene(-1, 0, to.Get(), w, h) && !p.DrawScene(99, 0, to.Get(), w, h));

    // One pixel, two frames: red for 0.1 seconds, then green
    const unsigned char gif[] = {'G', 'I', 'F',  '8',  '9', 'a',  1,  0, 1,    0,    0x80, 0,    0,  255, 0,   0, 0,
                                 255, 0,   0x21, 0xF9, 4,   4,    10, 0, 0,    0,    0x2C, 0,    0,  0,   0,   1, 0,
                                 1,   0,   0,    2,    2,   0x44, 1,  0, 0x21, 0xF9, 4,    4,    10, 0,   0,   0, 0x2C,
                                 0,   0,   0,    0,    1,   0,    1,  0, 0,    2,    2,    0x4C, 1,  0,   0x3B};
    Put(T / "wall/two.gif", std::string((const char*)gif, sizeof gif));
    std::string why;
    auto m = OpenMedia((T / "wall/two.gif").wstring(), dev.Get(), ctx.Get(), why);
    OK("opens a GIF " + why, m && m->w == 1 && m->h == 1);
    if (m) {
        auto show = [&](double t) {
            m->Update(t);
            p.DrawPicture(m->view.Get(), m->w, m->h, to.Get(), w, h);
            auto v = read();
            return v.empty() ? 0u : v[v.size() / 2] & 0xffffff;
        };
        OK("shows the first frame", show(0) == 0x0000ff);
        OK("waits before the next frame", show(.05) == 0x0000ff);
        OK("shows the second frame", show(.11) == 0x00ff00);
        OK("starts again", show(.22) == 0x0000ff);
    }
    if (m) {
        OK("draws game artwork " + p.error, p.DrawArt(m->view.Get(), m->w, m->h, 20, to.Get(), w, h));
        auto a = read();
        p.DrawArt(m->view.Get(), m->w, m->h, 23, to.Get(), w, h);
        OK("game artwork moves", a != read());
    }

    // A dummy Steam folder with artwork in the places Steam has used
    auto steam = T / "wallsteam";
    for (auto* id : {"11", "12", "13", "14"})
        Put(steam / "steamapps" / (std::string("appmanifest_") + id + ".acf"),
            std::string("\"AppState\" { \"appid\" \"") + id + "\" \"name\" \"Game " + id +
                "\" \"installdir\" \"g\" \"SizeOnDisk\" \"5\" }");
    Put(steam / "appcache/librarycache/11/library_hero.jpg", "x");
    Put(steam / "appcache/librarycache/12/ab12/library_hero.jpg", "x");
    Put(steam / "appcache/librarycache/13_library_hero.jpg", "x");
    auto art = GameArt(steam.wstring());
    OK("finds artwork for each game", art.size() == 3 && art[0].name == "Game 11" && art[2].name == "Game 13");
    OK("copes without Steam", GameArt(L"").empty());
    auto lives = InstalledLive(art);
    OK("knows each game's number", lives.size() == 3 && lives[0].id == 11 && lives[1].id == 12 && lives[2].id == 13);

    // Steam's trailers, with made-up lists
    const std::string where = "https://video.akamai.steamstatic.com/store_trailers/5/6/ab12/99/";
    auto movies = ReadTrailers(
        "{\"5\":{\"success\":true,\"data\":{\"movies\":[{\"id\":77,\"name\":\"Launch \\u2122 {x}\","
        "\"thumbnail\":\"https:\\/\\/shared.akamai.steamstatic.com\\/t.jpg\",\"hls_h264\":\"" +
        where +
        "hls_264_master.m3u8?t=1\"},{\"id\":78,\"name\":\"Bad\",\"hls_h264\":"
        "\"https://example.com/store_trailers/5/hls_264_master.m3u8\"}]}}}");
    OK("reads the trailers", movies.size() == 1 && movies[0].id == 77 && movies[0].name == "Launch {x}" &&
                                 movies[0].folder == where && movies[0].thumb.starts_with("https://shared."));
    OK("copes with no trailers", ReadTrailers("{\"5\":{\"success\":false}}").empty() && ReadTrailers("").empty());
    OK("only trusts Steam's trailer addresses",
       SafeTrailer(where) && !SafeTrailer("https://video.evil.com/.steamstatic.com/store_trailers/1/") &&
           !SafeTrailer("https://video.akamai.steamstatic.com/store_trailers/../x/") &&
           !SafeTrailer("http://video.akamai.steamstatic.com/store_trailers/1/"));
    auto hits = ReadSearch(
        "{\"total\":2,\"items\":[{\"type\":\"app\",\"name\":\"Halo: One\",\"id\":41,\"price\":{\"id\":1}},"
        "{\"type\":\"app\",\"name\":\"Halo 2\",\"id\":42}]}");
    OK("reads a search", hits.size() == 2 && hits[0].id == 41 && hits[1].name == "Halo 2");
    OK("picks the best video up to 1080p",
       BestVideo(
           "#EXTM3U\r\n#EXT-X-STREAM-INF:RESOLUTION=3840x2160\r\nbig.m3u8\n#EXT-X-STREAM-INF:RESOLUTION=1920x1080\n"
           "good.m3u8\n#EXT-X-STREAM-INF:RESOLUTION=1280x720\nsmall.m3u8\n") == "good.m3u8" &&
           BestVideo("#EXT-X-STREAM-INF:RESOLUTION=1920x1080\nhttps://example.com/x.m3u8").empty());
    std::string pieces = "#EXTM3U\n#EXT-X-MAP:URI=\"v/init.m4s\"\n";
    for (int i = 0; i < 40; i++) pieces += "#EXTINF:3,\nv/" + std::to_string(i) + ".m4s\n";
    auto middle = ReadPieces(pieces, Part::Middle), begin = ReadPieces(pieces, Part::Start);
    auto end = ReadPieces(pieces, Part::End), whole = ReadPieces(pieces, Part::All);
    OK("cuts thirty seconds from the middle",
       middle.first == "v/init.m4s" && middle.rest.size() == 10 && middle.rest[0] == "v/15.m4s");
    OK("cuts the start, the end or all of it", begin.rest.size() == 10 && begin.rest[0] == "v/2.m4s" &&
                                                   end.rest.size() == 10 && end.rest[0] == "v/28.m4s" &&
                                                   whole.rest.size() == 40);
    OK("a short trailer is used whole",
       ReadPieces("#EXT-X-MAP:URI=\"i\"\n#EXTINF:3\na\n#EXTINF:3\nb", Part::End).rest.size() == 2);
    OK("won't leave the trailer's folder",
       ReadPieces("#EXT-X-MAP:URI=\"i\"\n#EXTINF:3\n../a", Part::All).rest.empty() &&
           ReadPieces("#EXT-X-MAP:URI=\"//x.com/i\"\n#EXTINF:3\na", Part::All).rest.empty());
    auto box = [](std::string name, std::string in) {
        std::string n(4, 0);
        n[2] = char((in.size() + 8) >> 8), n[3] = char(in.size() + 8);
        return n + name + in;
    };
    auto piece = [&](char at) {
        return box("sidx", "old") +
               box("moof", box("traf", box("tfdt", std::string("\1\0\0\0\0\0\0\0\0\0\1", 11) + at))) +
               box("mdat", "video");
    };
    auto moov = box("ftyp", "x") + box("moov", "y"), joined = JoinPieces(moov, {piece(5), piece(9)});
    auto starts = [&](size_t from) { return joined.substr(joined.find("tfdt", from) + 4, 12); };
    OK("joins a clip that starts at zero",
       joined.starts_with(moov) && joined.find("sidx") == joined.npos &&
           starts(0) == std::string("\1\0\0\0\0\0\0\0\0\0\0\0", 12) &&
           starts(joined.find("tfdt") + 1) == std::string("\1\0\0\0\0\0\0\0\0\0\0\4", 12));
    OK("refuses a broken clip", JoinPieces(moov, {piece(5).substr(0, 30)}).empty() &&
                                    JoinPieces("junk", {piece(5)}).empty() && JoinPieces(moov, {"<html>"}).empty() &&
                                    JoinPieces(moov, {}).empty());
    OK("names clips after the game",
       fs::path(LiveWalls::File("Halo", movies.at(0), Part::Middle)).filename() ==
               L"Halo - Launch {x} (1000004d).mp4" &&
           NiceName(LiveWalls::File("Halo", movies.at(0), Part::End)) == "Halo - Launch {x}");

    // The online list, with dummy entries: a pair with and without a logo, an advert, an event and two bad addresses
    auto entry = [](std::string title, std::string cat, char id, std::string end = ".jpg") {
        auto pic = [&](char k) {
            std::string a(2, id), b(2, k);
            return "/" + a + "/" + b + "/" + a + b + "0000-1111-2222-3333-444444444444" + end + "?n=x.jpg";
        };
        return "{\"title\": \"" + title + "\", \"category\": \"" + cat + "\", \"preview\": \"" + pic('0') +
               "\", \"widescreen\": \"" + pic('1') + "\"},\n";
    };
    auto list = ReadOnlineList("wallpapers = [" + entry("Call of Duty\\u00ae: Test Ops", "games", 'a') +
                               entry("Call of Duty\xC2\xAE: Test Ops (Logoless)", "games", 'b') +
                               entry("My \\\"Odd} Game\\\" - Part 2", "games, events", 'c', ".png") +
                               entry("XBOX Design Lab", "games", 'd') + entry("A meeting", "events", 'e') +
                               entry("Halo", "games", 'f', ".exe") + entry("Halo", "games", 'z') + "{\"title\": \"cut");
    OK("reads the online list", list.size() == 2 && list[0].name == "Call of Duty: Test Ops" &&
                                    list[0].preview.starts_with("/bb/00/bb00") && list[0].full.starts_with("/bb/11/"));
    OK("sorts online games", list.size() == 2 && list[0].game == "Call of Duty" && list[0].style == "Shooters" &&
                                 list[1].game == "My \"Odd} Game\"");
    OK("matches games however they're written",
       SortGame("Call of Duty\xC2\xAE: Black Ops III").first == "Call of Duty" &&
           SortGame("Forza Horizon 6: Series 4").first == "Forza Horizon" &&
           SortGame("Assassin\xE2\x80\x99s Creed Valhalla").first == "Assassin's Creed");
    OK("copes with a broken list", ReadOnlineList("").empty() && ReadOnlineList("<html>{\"").empty());
    auto address = "/bb/00/bb000000-1111-2222-3333-444444444444.jpg";
    OK("only accepts real picture addresses",
       SafePicture(address) && !SafePicture("/../../..000000-1111-2222-3333-444444444444.jpg") &&
           !SafePicture("/bb/00/bb000000-1111-2222-3333-444444444444.exe") && !SafePicture(""));
    std::string page;
    OK("only downloads from Xbox", !Fetch(L"https://example.com/", 1000, {}, &page) &&
                                       !Fetch(L"http://www.xbox.com/", 1000, {}, &page) &&
                                       !Fetch(L"https://www.xbox.com.example.com/", 1000, {}, &page) &&
                                       !Fetch(L"https://user@example.com/www.xbox.com", 1000, {}, &page));
    for (auto& sc : kScenes)
        OK(std::string(sc.name) + " can be filtered",
           std::any_of(kStyles.begin(), kStyles.end(), [&](auto* k) { return !strcmp(k, sc.style); }));

    // Downloads go in a folder on the main drive, which is a dummy one here
    auto realDrive = Env(L"SystemDrive"), realLocal = Env(L"LOCALAPPDATA");
    auto drive = T / "walldrive", spare = T / "walllocal";
    fs::remove_all(drive);
    fs::create_directories(drive);
    fs::create_directories(spare);
    SetEnvironmentVariableW(L"SystemDrive", drive.c_str());
    SetEnvironmentVariableW(L"LOCALAPPDATA", spare.c_str());
    OK("doesn't make the downloads folder just by looking", DownloadFolder() == drive.wstring() + L"\\NightSweep" &&
                                                                Downloads().empty() &&
                                                                !fs::exists(drive / "NightSweep"));
    OK("makes the downloads folder when needed", fs::is_directory(DownloadFolder(true)));
    if (list.size() == 2) {
        auto one = OnlineWalls::FullFile(list[0]), two = OnlineWalls::FullFile(list[1]);
        OK("gives downloads readable names", one == DownloadFolder() + L"\\Call of Duty - Test Ops (bb110000).jpg" &&
                                                 two == DownloadFolder() + L"\\My Odd} Game - Part 2 (cc110000).png");
        OK("reads the name back", NiceName(one) == "Call of Duty - Test Ops" &&
                                      SortGame(NiceName(one)).first == "Call of Duty" &&
                                      NiceName(L"C:\\a\\Trip (2024).jpg") == "Trip (2024)");
        auto odd = list[0];
        odd.name = "..\\..\\a/b*?" + std::string(300, 'x');
        auto path = fs::path(OnlineWalls::FullFile(odd));
        OK("a strange name can't leave the folder",
           path.parent_path() == fs::path(DownloadFolder()) && path.filename().wstring().size() < 110);
        Put(one, "x");
    }
    Put(drive / "NightSweep/clip.mp4", "x");
    Put(drive / "NightSweep/notes.txt", "x");
    auto have = Downloads();
    OK("lists pictures and videos only",
       have.size() == 2 && std::none_of(have.begin(), have.end(), [](auto& f) { return f.file.ends_with(L".txt"); }));
    fs::remove_all(drive);
    Put(drive / "NightSweep", "a file is in the way");
    OK("uses another folder if it has to", DownloadFolder(true) == spare.wstring() + L"\\Nightsweep\\Downloads");
    SetEnvironmentVariableW(L"SystemDrive", realDrive.c_str());
    SetEnvironmentVariableW(L"LOCALAPPDATA", realLocal.c_str());

    WallSettings turn;
    std::vector<std::wstring> three{L"C:\\1.jpg", L"C:\\2.mp4", L"C:\\3.png"};
    turn.scene = (int)kScenes.size() - 1;
    OK("scenes go round", NextWall(turn, {}) && turn.scene == 0);
    turn.from = kFromDownloads;
    OK("changes to a download", NextWall(turn, three) && turn.scene == kArt && turn.file == three[0]);
    OK("changes to a video", NextWall(turn, three) && turn.scene == kFile && turn.file == three[1]);
    NextWall(turn, three);
    OK("downloads go round", NextWall(turn, three) && turn.file == three[0]);
    OK("stays put with nothing to change to", !NextWall(turn, {}) && !NextWall(turn, {three[0]}));

    // Discord, with a pretend Discord app
    DiscordStatus ds;
    OK("asks for an application ID",
       !DiscordTrouble(ds).empty() && !ValidApp("123") && !ValidApp("12345678901234567x"));
    ds.app = "123456789012345678";
    ds.details = "In \"{game}\"\\";
    ds.state = "{cpu} and {ram}";
    ds.image = "https://example.com/a.png";
    ds.label1 = "Watch";
    ds.url1 = "https://example.com/live";
    OK("accepts a good status " + DiscordTrouble(ds), DiscordTrouble(ds).empty());
    auto bad1 = ds, bad2 = ds, bad3 = ds;
    bad1.url1 = "javascript:alert(1)";
    bad2.url1.clear();
    bad3.image = "http://example.com/a.png";
    OK("explains what's wrong",
       !DiscordTrouble(bad1).empty() && !DiscordTrouble(bad2).empty() && !DiscordTrouble(bad3).empty());
    auto json = ActivityJson(ds, {"Halo", 12, 34}, 7, 1000, 500);
    OK("writes the status",
       json ==
           "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":7,\"activity\":{\"type\":0,\"details\":\"In \\\"Halo\\\"\\\\\","
           "\"state\":\"12% and 34%\",\"timestamps\":{\"start\":1000},\"assets\":{\"large_image\":"
           "\"https://example.com/a.png\"},\"buttons\":[{\"label\":\"Watch\",\"url\":\"https://example.com/live\"}]}},"
           "\"nonce\":\"nightsweep\"}");
    OK("fills in no game", FillIn("Now: {game}", {}) == "Now: between games");
    const std::wstring channel = L"\\\\.\\pipe\\nightsweep-test-" + std::to_wstring(GetCurrentProcessId()) + L"-";
    HANDLE server =
        CreateNamedPipeW((channel + L"3").c_str(), PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE, 1, 4096, 4096, 0, nullptr);
    std::string heard;
    std::thread discord([&] {
        ConnectNamedPipe(server, nullptr);
        for (auto* answer : {"{\"cmd\":\"DISPATCH\",\"evt\":\"READY\"}", "{\"cmd\":\"SET_ACTIVITY\",\"evt\":null}"}) {
            uint32_t top[2]{};
            DWORD n = 0;
            std::string in(4096, 0);
            ReadFile(server, top, 8, &n, nullptr);
            ReadFile(server, in.data(), std::min(top[1], 4096u), &n, nullptr);
            heard += std::to_string(top[0]) + in.substr(0, n) + "\n";
            uint32_t back[2]{1, (uint32_t)strlen(answer)};
            WriteFile(server, back, 8, &n, nullptr);
            WriteFile(server, answer, back[1], &n, nullptr);
        }
        FlushFileBuffers(server);
        DisconnectNamedPipe(server);
    });
    {
        DiscordPipe pipe;
        std::string answer;
        OK("finds Discord on any of its channels", pipe.Open(channel));
        auto why2 = DiscordHello(pipe, ds.app);
        OK("says hello to Discord " + why2, why2.empty());
        OK("sends the status",
           pipe.Send(1, json) && pipe.Read(&answer, 3000) == 1 && answer.find("SET_ACTIVITY") != answer.npos);
        if (!why2.empty()) pipe.Close();  // or the pretend Discord would wait for ever
        discord.join();
        OK("notices when Discord closes", pipe.Read(&answer, 1000) == -2);
        OK("sends exactly what Discord expects",
           heard == "0{\"v\":1,\"client_id\":\"123456789012345678\"}\n1" + json + "\n");
    }
    CloseHandle(server);

    // Connection test, with made-up results
    auto results = PingTargets();
    OK("knows what to test", results.size() == 3 && results[1].address && results[2].address);
    results[0].address = 1;
    auto advise = [&](std::vector<int> router, std::vector<int> net) {
        results[0].times = router;
        results[1].times = results[2].times = net;
        return PingAdvice(results);
    };
    OK("works out ping", (advise({1, 1}, {10, 20, -1, 30}),
                          results[1].Average() == 20 && results[1].Lost() == 25 && results[1].Jitter() == 10));
    OK("spots a good connection", advise({1, 2, 1}, {12, 13, 12}).starts_with("Great"));
    OK("mentions spikes", advise({1, 1}, {10, 20, 10, 20}).find("spikes") != std::string::npos);
    OK("spots a weak Wi-Fi link", advise({40, 90, 20}, {60, 99, 50}).find("your router") != std::string::npos);
    OK("spots lost messages", advise({1, 1}, {12, -1, 12}).find("lost") != std::string::npos);
    OK("doesn't blame a silent router", advise({-1, -1}, {12, 12}).starts_with("Great"));
    OK("spots being offline", advise({1, 1}, {-1, -1}).starts_with("Nothing"));
    OK("a missing address counts as lost", PingOnce(0) == -1);
    OK("can reach this PC", PingOnce(0x0100007F) >= 0);
    if (Env(L"GITHUB_ACTIONS") == L"true" && GetShellWindow()) {
        DWORD before = 0, after = 0;
        GetWindowThreadProcessId(GetShellWindow(), &before);
        OK("restarts File Explorer",
           RestartExplorer() && GetWindowThreadProcessId(GetShellWindow(), &after) && after != before);
        std::cout << "NOTE restarted File Explorer for real\n";
    }
    Put(T / "wall/bad.gif", "not a picture");
    OK("refuses a broken file", !OpenMedia((T / "wall/bad.gif").wstring(), dev.Get(), ctx.Get(), why) && !why.empty());
    OK("refuses a missing file",
       !OpenMedia((T / "wall/none.mp4").wstring(), dev.Get(), ctx.Get(), why) && !why.empty());
}

// Registers a dummy app, so removal can be tested without touching a real one. Needs developer mode, which GitHub's
// build machines have on. Returns its family name, or nothing if Windows won't allow it.
static std::wstring DummyApp(const fs::path& dir) {
    wchar_t me[MAX_PATH];
    GetModuleFileNameW(nullptr, me, MAX_PATH);
    fs::create_directories(dir);
    fs::copy_file(me, dir / "dummy.exe");
    for (auto* n : {"a.png", "b.png", "c.png"}) Put(dir / n, "x");
    Put(dir / "AppxManifest.xml", R"(<?xml version="1.0" encoding="utf-8"?>
<Package xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10"
 xmlns:uap="http://schemas.microsoft.com/appx/manifest/uap/windows10"
 xmlns:rescap="http://schemas.microsoft.com/appx/manifest/foundation/windows10/restrictedcapabilities"
 IgnorableNamespaces="uap rescap">
 <Identity Name="NightsweepTest.Dummy" Publisher="CN=NightsweepTest" Version="1.0.0.0" ProcessorArchitecture="x64"/>
 <Properties><DisplayName>Nightsweep dummy</DisplayName><PublisherDisplayName>Test</PublisherDisplayName>
  <Logo>a.png</Logo></Properties>
 <Dependencies><TargetDeviceFamily Name="Windows.Desktop" MinVersion="10.0.17763.0" MaxVersionTested="10.0.26100.0"/>
 </Dependencies>
 <Resources><Resource Language="en-us"/></Resources>
 <Applications><Application Id="App" Executable="dummy.exe" EntryPoint="Windows.FullTrustApplication">
  <uap:VisualElements DisplayName="Nightsweep dummy" Description="Dummy" BackgroundColor="transparent"
   Square150x150Logo="b.png" Square44x44Logo="c.png"/></Application></Applications>
 <Capabilities><rescap:Capability Name="runFullTrust"/></Capabilities>
</Package>)");
    std::wstring family;
    std::thread([&] {
        winrt::init_apartment();
        try {
            namespace dep = winrt::Windows::Management::Deployment;
            dep::PackageManager pm;
            auto uri = L"file:///" + (dir / "AppxManifest.xml").generic_wstring();
            auto r = pm.RegisterPackageAsync(winrt::Windows::Foundation::Uri(uri), nullptr,
                                             dep::DeploymentOptions::DevelopmentMode)
                         .get();
            (void)r;
            for (auto&& p : pm.FindPackagesForUser(L"", L"NightsweepTest.Dummy", L"CN=NightsweepTest"))
                family = p.Id().FamilyName();
        } catch (const winrt::hresult_error& e) {
            std::cout << "NOTE dummy app: " << U8(e.message()) << "\n";
        }
    }).join();
    return family;
}

// USB drives. The real ones are only ever looked at. On GitHub's machines a dummy disk is made, checked and formatted.
static void Usb(const fs::path& T) {
    std::stop_token st;
    auto drives = UsbDrives();
    wchar_t win[MAX_PATH]{};
    GetWindowsDirectoryW(win, MAX_PATH);
    bool safe = true;
    for (auto& d : drives) safe &= d.root[0] != win[0];
    OK("never lists Windows' own drive", safe);
    UsbDrive c{std::wstring(win, 3), "Windows", "NTFS"};
    c.volume = L"x";
    OK("knows Windows' drive is in use", !InUse(c).empty());
    FormatPlan plan{c};
    OK("won't format Windows' drive", !FormatTrouble(plan).empty() && !FormatDrive(plan, st).empty());
    OK("won't repair or defragment it either", !RepairErrors(c, st) && !Defragment(c, st) && !SameAgain(c));
    for (auto& d : drives) {
        OK("recognises a drive again", SameAgain(d).has_value());
        auto other = d;
        other.serial += "x";
        OK("notices a swapped drive", !SameAgain(other));
    }
    UsbDrive e{L"Q:\\", "Stick", "exFAT"};
    e.volume = L"v";
    e.total = 64ull << 30;
    auto says = [&](FormatPlan p, const char* part) { return FormatTrouble(p).find(part) != std::string::npos; };
    OK("explains why FAT32 won't fit", says({e, "FAT32", ""}, "32 GB"));
    OK("refuses a long name", says({e, "exFAT", "twelve chars"}, "11 letters"));
    OK("refuses a name that could change the command", says({e, "NTFS", "a\" /Q"}, "letters, numbers"));
    OK("refuses an odd format", says({e, "x /P:9", ""}, "Choose a format"));
    auto lock = e;
    lock.locked = true;
    OK("notices write protection", says({lock}, "write protected"));
    e.media = UsbKind::Flash;
    OK("won't wear out a USB stick by defragmenting", !WhyNoDefrag(e).empty());
    e.media = UsbKind::HardDisk;
    OK("can't defragment exFAT", !WhyNoDefrag(e).empty());
    e.format = "NTFS";
    OK("can defragment a hard drive", WhyNoDefrag(e).empty());

    fs::path D = T / "usb", B = T / "usb backups";
    fs::create_directories(B);
    Put(D / "photo.jpg", std::string(3 << 20, 'p'));
    Put(D / "._photo.jpg", "icon");
    Put(D / "._alone.jpg", "no real file beside it");
    Put(D / "Thumbs.db", "thumbs");
    Put(D / "my Thumbs.db notes.txt", "mine");
    Put(D / "deep/er/.DS_Store", "mac");
    Put(D / "deep/er/empty.txt", "");
    Put(D / ".Trashes/501/old.doc", "deleted on a Mac");
    Put(D / ".Spotlight-V100/index", "index");
    std::wstring root = D.wstring() + L"\\";
    UsbDrive d{root, "My: stick?", "exFAT"};
    d.total = 100 << 20;
    d.free = 90 << 20;
    Progress prog;
    auto b = BackupDrive(d, B.wstring(), true, st, prog);
    OK("backs up every file", b.Whole() && b.files == 9 && prog.files == 9 && prog.bytes == b.bytes);
    OK("backup is identical", fs::file_size(b.folder + L"\\photo.jpg") == 3 << 20 &&
                                  fs::exists(b.folder + L"\\deep\\er\\empty.txt") &&
                                  fs::path(b.folder).filename().wstring().starts_with(L"My stick backup "));
    OK("won't back a drive up onto itself", !BackupDrive(d, root + L"deep", true, st, prog).error.empty());
    OK("won't back up to nowhere", !BackupDrive(d, (T / "none").wstring(), true, st, prog).error.empty());
    auto huge = d;
    huge.total = 1ull << 60;
    OK("checks there's space", BackupDrive(huge, B.wstring(), true, st, prog).error.find("space") != std::string::npos);
    {
        HANDLE h = CreateFileW((D / "photo.jpg").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        Sleep(1100);  // the folder is named to the second
        auto part = BackupDrive(d, B.wstring(), true, st, prog);
        CloseHandle(h);
        OK("owns up to a file it couldn't copy", !part.Whole() && part.failed == 1 && part.files == 8 &&
                                                     part.problems.size() == 1 && part.folder != b.folder);
        std::stop_source stop;
        stop.request_stop();
        Sleep(1100);
        OK("a stopped backup isn't called whole", !BackupDrive(d, B.wstring(), true, stop.get_token(), prog).Whole());
    }
    auto t = TestReading(root, st, 3);
    OK("reads files to test them", t.files == 1 && !t.failed && t.bytes == 3 << 20);
    auto speed = TestSpeed(root, st, 16ull << 20, 3);
    OK("tests speed " + speed.error, speed.error.empty() && speed.read > 0 && speed.write > 0);
    bool left = false;
    for (auto& x : fs::directory_iterator(D)) left |= x.path().filename().wstring().starts_with(L"nightsweep speed");
    OK("deletes the speed test file", !left);
    OK("won't fill a drive to test it", !TestSpeed(root, st, 1ull << 60).error.empty());
    for (auto& x : drives) OK("reads the write setting", FastWrites(x).has_value());
    OK("won't change Windows' drive", !SetFastWrites(c, true) && !SetFastWrites(c, false));
    auto j = FindUsbJunk(root, st);
    OK("finds only leftovers", j.files.size() == 4 && j.binned.size() == 1);
    auto outside = j;
    outside.files = {{(T / "precious/photo.jpg").wstring(), 1}, {root + L"..\\precious\\photo.jpg", 1}};
    outside.binned.clear();
    OK("never cleans outside the drive",
       !CleanUsb(root, outside, false, st).deleted && fs::exists(T / "precious/photo.jpg"));
    auto r = CleanUsb(root, j, false, st);
    OK("clears the leftovers", r.deleted == 4 && !r.skipped && !fs::exists(D / "Thumbs.db"));
    OK("keeps your files", fs::exists(D / "photo.jpg") && fs::exists(D / "._alone.jpg") &&
                               fs::exists(D / "my Thumbs.db notes.txt") && fs::exists(D / ".Trashes/501/old.doc"));
    OK("empties a Mac's bin only when asked",
       CleanUsb(root, j, true, st).deleted == 1 && !fs::exists(D / ".Trashes/501/old.doc"));

    if (Env(L"GITHUB_ACTIONS") != L"true" || !IsAdmin()) return;  // only on a machine that is thrown away
    auto disk = (T / "dummy.vhdx").wstring(), script = (T / "disk.txt").wstring();
    auto part = [&](const std::string& s) {
        Put(script, s);
        return _wsystem((L"diskpart /s \"" + script + L"\" >nul").c_str()) == 0;
    };
    bool made =
        part("create vdisk file=\"" + U8(disk) + "\" maximum=600 type=expandable\nselect vdisk file=\"" + U8(disk) +
             "\"\nattach vdisk\ncreate partition primary\nformat fs=ntfs quick label=Dummy\nassign\n");
    OK("makes a dummy disk", made);
    UsbDrive v;
    for (auto& x : UsbDrives(true))
        if (x.pretend && x.label == "Dummy") v = x;
    OK("sees the dummy disk", !v.root.empty() && v.format == "NTFS");
    if (v.root.empty()) return;
    OK("doesn't offer it as a USB drive", [&] {
        for (auto& x : UsbDrives())
            if (x.root == v.root) return false;
        return true;
    }());
    Put(v.root + L"file.bin", std::string(8 << 20, 'x'));
    auto h = CheckHealth(v, st);
    OK("checks health: " + h.summary, h.verdict == UsbHealth::Good && h.facts.size() >= 3);
    for (auto& [k, x] : h.facts) std::cout << "NOTE health " << k << ": " << x << "\n";
    OK("checks for errors", ScanForErrors(v, st) == Scan::Clean);
    OK("repairs", RepairErrors(v, st));
    if (WhyNoDefrag(v).empty()) OK("defragments", Defragment(v, st));
    if (auto was = FastWrites(v)) {
        bool set = SetFastWrites(v, !*was);
        auto after = FastWrites(v);
        std::cout << "NOTE faster writing was " << *was << ", change " << set << ", now " << after.value_or(*was)
                  << "\n";
        OK("puts the write setting back", !set || (SetFastWrites(v, *was) && FastWrites(v) == was));
    }
    auto awake = UsbTweaks();
    bool was = awake[0].get(), ok1 = awake[0].set(!was), flipped = awake[0].get() != was, ok2 = awake[0].set(was);
    OK("keeps USB ports awake, and undoes it", ok1 && flipped && ok2 && awake[0].get() == was);
    auto wrong = v;
    wrong.disk++;
    OK("won't format a different disk",
       !FormatDrive({wrong, "exFAT", "NEW"}, st).empty() && fs::exists(v.root + L"file.bin"));
    auto now = SameAgain(v);
    for (auto [fmt, name] : {std::pair{"exFAT", "NEW NAME"}, {"FAT32", ""}, {"NTFS", "Back again"}}) {
        if (!now) break;
        auto what = FormatDrive({*now, fmt, name}, st);
        now.reset();
        for (auto& x : UsbDrives(true))
            if (x.root == v.root) now = x;
        std::cout << "NOTE formatted: " << (now ? now->format + " [" + now->label + "]" : "not found") << "\n";
        OK(std::string("formats as ") + fmt + " " + what, what.empty() && now && now->format == fmt &&
                                                              !_stricmp(now->label.c_str(), name) &&
                                                              !fs::exists(v.root + L"file.bin"));
    }
    std::cout << "NOTE formatted a dummy disk for real\n";
    auto threats = ScanForThreats(v, st);
    std::cout << "NOTE virus scan result " << (int)threats << "\n";
    part("select vdisk file=\"" + U8(disk) + "\"\ndetach vdisk\n");
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return std::cout << "Give an empty folder to test in\n", 2;
    fs::path T = fs::path(argv[1]) / (L"t" + std::to_wstring(GetCurrentProcessId()));
    T.make_preferred();
    fs::create_directories(T);
    std::stop_token st;

    fs::path C = T / "cache", keep = T / "precious";
    Put(keep / "photo.jpg", "irreplaceable");
    Age(keep / "photo.jpg", 400);
    Put(C / "old.tmp", std::string(1000, 'a'));
    Age(C / "old.tmp", 10);
    Put(C / "new.tmp", "new");
    Put(C / "sub/deep/old2.tmp", std::string(500, 'b'));
    Age(C / "sub/deep/old2.tmp", 10);
    Age(C / "sub/deep", 10);
    Age(C / "sub", 10);
    Put(C / "justmade/unpacked.dll", "old date, new file");
    {
        HANDLE h = CreateFileW((C / "justmade/unpacked.dll").c_str(), FILE_WRITE_ATTRIBUTES, 7, nullptr, OPEN_EXISTING,
                               0, nullptr);
        auto t = NowTicks() - 900 * kDay;
        FILETIME f{(DWORD)t, (DWORD)(t >> 32)};
        SetFileTime(h, nullptr, nullptr, &f);
        CloseHandle(h);
    }
    Put(C / "locked.tmp", "in use");
    Age(C / "locked.tmp", 10);
    HANDLE lock =
        CreateFileW((C / "locked.tmp").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    Put(C / "readonly.tmp", "ro");
    Age(C / "readonly.tmp", 10);
    SetFileAttributesW((C / "readonly.tmp").c_str(), FILE_ATTRIBUTE_READONLY);
    RunHidden(L"cmd.exe", L"/c mklink /J \"" + (C / "trap").wstring() + L"\" \"" + keep.wstring() + L"\"");
    OK("junction made", IsLink((C / "trap").wstring()));
    JunkPlace p{C.wstring(), L"*", 72};
    auto r = CleanPlace(p, st);
    OK("old files gone", !fs::exists(C / "old.tmp") && !fs::exists(C / "sub"));
    OK("read-only junk gone", !fs::exists(C / "readonly.tmp"));
    OK("recent file kept", fs::exists(C / "new.tmp"));
    OK("fresh file with an old date kept", fs::exists(C / "justmade/unpacked.dll"));
    OK("file in use kept and counted", fs::exists(C / "locked.tmp") && r.skipped == 1);
    OK("never follows a link out", fs::exists(keep / "photo.jpg") && fs::exists(C / "trap"));
    OK("counts are right", r.deleted == 3 && r.freed == 1502);
    CloseHandle(lock);
    OK("a linked folder is refused",
       (CleanPlace({(C / "trap").wstring()}, st).deleted == 0 && fs::exists(keep / "photo.jpg")));
    Put(C / "thumbcache_1.db", "x");
    Put(C / "notes.db", "y");
    CleanPlace({C.wstring(), L"thumbcache_*.db"}, st);
    OK("only matching names go", !fs::exists(C / "thumbcache_1.db") && fs::exists(C / "notes.db"));

    auto L = Env(L"LOCALAPPDATA"), U = Env(L"USERPROFILE"), Win = Env(L"SystemRoot");
    for (auto x :
         {std::wstring(), std::wstring(L"C:\\"), L, U, U + L"\\Documents", U + L"\\Downloads", Win, Win + L"\\System32",
          L + L"\\Temp\\..", L + L"\\Microsoft", L + L"\\Google\\Chrome\\User Data", T.wstring()})
        OK("refuses to clean " + U8(x), !SafeRoot(x));
    OK("allows the temp folder", SafeRoot(L + L"\\Temp"));
    for (auto& g : JunkGroups())
        for (auto& x : g.places)
            OK("listed place is allowed: " + U8(x.root), !fs::exists(x.root) || SafeRoot(x.root) || IsLink(x.root));
    OK("inside", Inside(L"C:\\a b\\c", L"C:\\a b") && !Inside(L"C:\\a bc\\d", L"C:\\a b") &&
                     !Inside(L"C:\\a b\\..\\x", L"C:\\a b"));

    fs::path F = T / "files";
    std::string big(300000, 'v');
    Put(F / "film.mp4", big);
    Put(F / "copy/film copy.mp4", big);
    auto diff = big;
    diff.back() = 'x';
    Put(F / "nearly.mp4", diff);
    Put(F / "small.txt", "hi");
    Put(F / "AppData/hidden.bin", big);
    Put(F / "steamapps/game.pak", big);
    fs::create_hard_link(F / "film.mp4", F / "same file.mp4");
    Progress pr;
    auto s = ScanStorage({F.wstring()}, st, pr, 100000);
    OK("finds big files, skips app and game folders", s.big.size() == 4);
    OK("sorts by type", s.kinds[Video] == 1200000 && s.kinds[Document] == 2);
    OK("one pair of copies; near match and hard link left out", s.copies.size() == 1 && s.copies[0].size() == 2);
    Progress p3;
    auto fm = FolderSizes({F.wstring()}, st, p3);
    auto& in = fm[F.wstring()];
    OK("folder sizes",
       in.size() == 3 && in[0].size == 300000 && fm[T.wstring()].size() == 1 && fm[T.wstring()][0].size == 1800002);
    std::stop_source stop;
    stop.request_stop();
    Progress p2;
    OK("stops when asked", ScanStorage({F.wstring()}, stop.get_token(), p2, 1).big.empty());

    fs::path D = T / "dl";
    Put(D / "old.zip", "1234");
    Age(D / "old.zip", 60);
    Put(D / "new.zip", "x");
    Put(D / "sub/older.pdf", "123456");
    Age(D / "sub" / "older.pdf", 400);
    auto of = OldFiles(D.wstring(), st);
    OK("old downloads only", of.size() == 2 && of[0].size == 6 && of[0].kind == Document);
    fs::path E = T / "folders";
    fs::create_directories(E / "a/b/c");
    fs::create_directories(E / "mix/empty");
    Put(E / "mix/file.txt", "x");
    fs::create_directories(E / ".git/x");
    fs::create_directories(E / "proj/.git");
    fs::create_directories(E / "linked");
    RunHidden(L"cmd.exe", L"/c mklink /J \"" + (E / "linked" / "j").wstring() + L"\" \"" + keep.wstring() + L"\"");
    auto em = EmptyFolders({E.wstring()}, st);
    std::sort(em.begin(), em.end());
    OK("finds only truly empty folders",
       em.size() == 2 && em[0] == (E / "a").wstring() && em[1] == (E / "mix" / "empty").wstring());
    OK("removes an empty tree", RemoveEmpty((E / "a").wstring()) && !fs::exists(E / "a"));
    OK("won't remove a folder with a file or link in it",
       !RemoveEmpty((E / "mix").wstring()) && !RemoveEmpty((E / "linked").wstring()) &&
           fs::exists(E / "mix/file.txt") && fs::exists(keep / "photo.jpg"));
    // Built-in apps: only ones from the list, and never anything Windows relies on
    std::set<std::string> names;
    std::set<std::wstring> families;
    bool shaped = true, safe = true;
    size_t parts = 0;
    for (auto& b : kBuiltIn) {
        names.insert(b.name);
        shaped &= !b.parts.empty() && *b.about;
        for (std::wstring f : b.parts) {
            parts++;
            families.insert(Lower(f));
            auto cut = f.find(L'_');
            shaped &= cut != f.npos && f.size() - cut == 14;  // a publisher id is always 13 characters
            for (auto* no : {L"windowsstore",
                             L"desktopappinstaller",
                             L"storepurchase",
                             L"sechealth",
                             L"webview",
                             L"xboxidentity",
                             L"xbox.tcui",
                             L"gamingservices",
                             L"extension",
                             L"appruntime",
                             L"vclibs",
                             L"ui.xaml",
                             L"net.native",
                             L"shellexperience",
                             L"startmenu",
                             L"client.cbs",
                             L"client.core",
                             L"photos",
                             L"calculator",
                             L"notepad",
                             L"screensketch",
                             L"terminal",
                             L"languageexperience",
                             L"immersivecontrol",
                             L"systemeventutility",
                             L"nvidia",
                             L"winget"})
                safe &= Lower(f).find(no) == std::wstring::npos;
        }
    }
    OK("every built-in app is complete", shaped);
    OK("no built-in app is listed twice", names.size() == kBuiltIn.size() && families.size() == parts);
    OK("apps Windows relies on are never listed", safe);
    BuiltIn stranger = kBuiltIn[0];
    stranger.parts = {L"NightsweepTest.Nothing_0000000000000"};
    OK("refuses an app that isn't on the list", !RemoveBuiltIn(stranger).empty());
    OK("an app that isn't installed isn't found", !HasFamily(L"NightsweepTest.Nothing_0000000000000"));
    bool listed = true;
    for (auto& f : FindBuiltIn(st)) listed &= f.app >= &kBuiltIn.front() && f.app <= &kBuiltIn.back() && !f.picked;
    OK("nothing starts ticked", listed);
    auto bloat = [](const char* name, const char* maker = "") {
        Program p;
        p.name = name;
        p.maker = maker;
        return IsBloat(p);
    };
    OK("knows other companies' antivirus", bloat("McAfee LiveSafe") == Bloat::Antivirus &&
                                               bloat("Norton 360") == Bloat::Antivirus &&
                                               bloat("AVG AntiVirus FREE") == Bloat::Antivirus &&
                                               bloat("Malwarebytes version 5.8.3.438") == Bloat::Antivirus &&
                                               bloat("ThreatDown OneView agent") == Bloat::Antivirus);
    OK("knows common preinstalled programs", bloat("WildTangent Games") == Bloat::Extra);
    OK("leaves ordinary programs out of it",
       bloat("Steam", "Valve Corporation") == Bloat::No && bloat("NVIDIA Graphics Driver 621.47") == Bloat::No &&
           bloat("Microsoft Edge WebView2 Runtime") == Bloat::No && bloat("Reset Tool") == Bloat::No &&
           bloat("Windows Security") == Bloat::No);
    std::wstring exe, args;
    Put(T / "my app/remove it.exe", "x");
    auto remover = (T / "my app" / "remove it.exe").wstring();
    OK("reads a quoted uninstaller", SplitCommand(L"\"" + remover + L"\" /uninstall /arp", exe, args) &&
                                         exe == remover && args == L"/uninstall /arp");
    OK("reads one without quotes", SplitCommand(remover + L" /S", exe, args) && exe == remover && args == L"/S");
    OK("asks Windows Installer to remove, not repair",
       SplitCommand(L"MsiExec.exe /I{1851460E-0E63-4117-B5BA-25A2F045801B}", exe, args) &&
           Lower(exe).ends_with(L"\\system32\\msiexec.exe") && args == L"/X{1851460E-0E63-4117-B5BA-25A2F045801B}");
    OK("won't run a missing or unknown uninstaller", !SplitCommand((T / "gone.exe").wstring(), exe, args) &&
                                                         !SplitCommand(L"something.exe /x", exe, args) &&
                                                         !SplitCommand(L"", exe, args));

    if (auto dummy = DummyApp(T / "dummy app"); !dummy.empty()) {
        OK("finds the dummy app", HasFamily(dummy));
        auto reason = RemoveFamily(dummy);
        OK("removes the dummy app " + reason, reason.empty() && !HasFamily(dummy));
        std::cout << "NOTE removed a real dummy app\n";
        // Another program puts it back once, as HP's does
        if (DummyApp(T / "dummy app 2") == dummy) {
            bool returned = false;
            std::thread other([&] {
                for (int i = 0; i < 100 && HasFamily(dummy); i++) Sleep(50);
                returned = !DummyApp(T / "dummy app 3").empty();
            });
            auto still = RemoveForGood(dummy);
            other.join();
            OK("removes an app that gets put back " + still, returned && still.empty() && !HasFamily(dummy));
            std::cout << "NOTE removed an app that was put back\n";
        }
    }

    // Parts: recognised from the names Windows gives them
    auto cpu = [](const char* n) { return std::string(FindCpu(n) ? FindCpu(n)->name : ""); };
    auto gpu = [](const char* n, uint64_t gb = 0) {
        return std::string(FindGpu(n, gb << 30) ? FindGpu(n, gb << 30)->name : "");
    };
    OK("knows an i5-9400F", cpu("Intel(R) Core(TM) i5-9400F CPU @ 2.90GHz") == "i5-9400F");
    OK("treats an i5-9400 the same", cpu("Intel(R) Core(TM) i5-9400 CPU @ 2.90GHz") == "i5-9400F");
    OK("treats a KF like a K", cpu("Intel(R) Core(TM) i7-9700KF CPU @ 3.60GHz") == "i7-9700K");
    OK("tells a 5800X3D from a 5800X", cpu("AMD Ryzen 7 5800X3D 8-Core Processor") == "Ryzen 7 5800X3D" &&
                                           cpu("AMD Ryzen 7 5800X 8-Core Processor") == "Ryzen 7 5800X");
    OK("knows a Core Ultra", cpu("Intel(R) Core(TM) Ultra 7 265K") == "Ultra 7 265K");
    OK("doesn't guess a laptop processor", cpu("12th Gen Intel(R) Core(TM) i5-12450H").empty());
    OK("tells a 3060 Ti from a 3060",
       gpu("NVIDIA GeForce RTX 3060 Ti") == "RTX 3060 Ti" && gpu("NVIDIA GeForce RTX 3060") == "RTX 3060");
    OK("uses memory to tell cards apart", gpu("NVIDIA GeForce RTX 5060 Ti", 16) == "RTX 5060 Ti 16GB" &&
                                              gpu("NVIDIA GeForce RTX 5060 Ti", 8) == "RTX 5060 Ti 8GB");
    OK("doesn't take a laptop chip for a card", gpu("NVIDIA GeForce RTX 3050 Laptop GPU").empty());
    OK("a laptop chip scores below the card", LaptopGpu("NVIDIA GeForce RTX 3050 Laptop GPU").score < 40 &&
                                                  LaptopGpu("NVIDIA GeForce RTX 3050 Laptop GPU").score > 25);

    // Only parts that fit
    auto ups = [](const char* n, const char* board) {
        std::string o;
        for (auto* c : CpuUpgrades(*FindCpu(n), board)) o += std::string(c->name) + ",";
        return o;
    };
    bool fits = true;
    for (auto& c : kCpus)
        for (auto* u : CpuUpgrades(c, "")) fits &= !strcmp(u->socket, c.socket) && u->score > c.score;
    OK("every processor offered fits the socket and is faster", fits);
    auto nine = ups("i5-9400F", "PRIME B365M-A");
    OK("an i5-9400F is offered an i7-9700K", nine.find("i7-9700K,") != std::string::npos);
    OK("but not a 7th or 10th generation chip",
       nine.find("7700") == std::string::npos && nine.find("-10") == std::string::npos);
    OK("B460 boards aren't offered 11th generation",
       ups("i5-10400F", "PRIME B460M-A").find("-11") == std::string::npos &&
           ups("i5-10400F", "PRIME B560M-A").find("-11") != std::string::npos);
    OK("the fastest chip has nothing above it", ups("Ryzen 7 9850X3D", "").empty());
    bool current = true;
    for (auto* g : GpuUpgrades(*FindGpu("RTX 2060"))) current &= g->watts > 0 && g->floor > 0;
    OK("only cards still on sale are offered", current);

    // FPS estimates against published results, nearly all of them not used to make the curves
    struct Real {
        const char *game, *cpu, *gpu;
        float fps;
    };

    for (auto& x : std::vector<Real>{{"Counter-Strike 2", "Ryzen 7 9800X3D", "RTX 4060", 381},
                                     {"Counter-Strike 2", "i5-12400F", "RTX 4090", 331},
                                     {"Cyberpunk 2077", "Ryzen 7 9800X3D", "RTX 4060", 78},
                                     {"Cyberpunk 2077", "Ryzen 7 9800X3D", "RTX 5060", 100},
                                     {"Cyberpunk 2077", "i5-14600K", "RTX 4090", 160},
                                     {"Hogwarts Legacy", "Ryzen 7 9800X3D", "RTX 5060", 101},
                                     {"Hogwarts Legacy", "Ryzen 5 7600", "RTX 4090", 111},
                                     {"Space Marine 2", "Ryzen 7 9800X3D", "RTX 4060", 81},
                                     {"Space Marine 2", "i7-12700K", "RTX 4090", 97},
                                     {"Starfield", "Ryzen 7 9800X3D", "RTX 5060", 55},
                                     {"Starfield", "Ryzen 5 7600", "RTX 4090", 98},
                                     {"Rainbow Six Siege X", "Ryzen 5 5600", "RTX 5080", 282},
                                     {"Rainbow Six Siege X", "Ryzen 7 5800X3D", "RX 9070", 301},
                                     {"Marvel Rivals", "Ryzen 5 7600X", "RTX 5090", 175},
                                     {"Marvel Rivals", "Ryzen 5 5600", "RX 9060 XT 16GB", 115},
                                     {"Kingdom Come 2", "Ryzen 5 7600X", "RTX 5080", 257}}) {
        const Gpu* g = nullptr;
        for (auto& y : kGpus)
            if (!strcmp(y.name, x.gpu)) g = &y;
        for (auto& t : kGameTests)
            if (!strcmp(t.name, x.game)) {
                float e = Fps(t, (float)FindCpu(x.cpu)->score, *g, false);
                OK(std::string(x.game) + " with " + x.cpu + " and " + x.gpu + ": estimate " + std::to_string((int)e) +
                       ", measured " + std::to_string((int)x.fps),
                   std::abs(e / x.fps - 1) < .2f);
            }
    }
    bool sane = true;
    for (auto& t : kGameTests)
        for (auto& g : kGpus) {
            sane &= Fps(t, 206, g, true) <= Fps(t, 206, g, false) + .01f;
            sane &= Fps(t, 85, g, false) <= Fps(t, 206, g, false);
            sane &= Fps(t, 119, g, false) > 0;
        }
    OK("a faster part or lower resolution never lowers FPS", sane);
    auto links = ShopLinks(PartKind::Processor, "Intel Core i7-9700K & more", 60);
    OK("shop links are for new parts, cheapest first",
       links[0].url ==
           "https://www.ebay.co.uk/sch/164/i.html?_nkw=Intel+Core+i7-9700K+more&LH_ItemCondition=1000&LH_BIN=1&"
           "LH_PrefLoc=1&_sop=15&_udlo=60");

    // Important files: each one must be spotted, with a reason that fits
    auto why = [&](const std::wstring& x) { return WhyImportant(x).value_or(""); };
    auto PF = Env(L"ProgramFiles");

    struct Case {
        std::wstring path;
        const char* says;
    };

    for (auto& c : std::vector<Case>{{Win + L"\\System32\\kernel32.dll", "part of Windows"},
                                     {Win + L"\\System32\\config\\SYSTEM", "won't start"},
                                     {Win + L"\\System32\\drivers\\disk.sys", "driver"},
                                     {Win + L"\\WinSxS\\x.dll", "updates"},
                                     {Lower(Win) + L"\\EXPLORER.EXE", "part of Windows"},
                                     {L"C:\\pagefile.sys", "extra memory"},
                                     {L"C:\\bootmgr", "start Windows"},
                                     {U + L"\\NTUSER.DAT", "sign in"},
                                     {PF + L"\\Cool App\\data.bin", "Cool App"},
                                     {L + L"\\Programs\\Tool\\x.bin", "Tool"},
                                     {L + L"\\Something\\y.bin", "settings"},
                                     {U + L"\\Documents\\Passwords.KDBX", "password"},
                                     {U + L"\\.ssh\\id_ed25519", "security key"},
                                     {U + L"\\Documents\\mail.pst", "emails"},
                                     {U + L"\\Documents\\old.vhdx", "virtual PC"},
                                     {U + L"\\Saved Games\\a\\slot1.sav", "progress"},
                                     {U + L"\\Documents\\site\\.git\\objects\\pack\\p.pack", "history"},
                                     {U + L"\\Documents\\shop.sqlite", "database"}})
        OK("explains why it matters: " + U8(c.path), why(c.path).find(c.says) != std::string::npos);
    for (auto x : {U + L"\\Videos\\holiday.mp4", U + L"\\Downloads\\setup.exe", U + L"\\Documents\\notes.txt",
                   U + L"\\Downloads\\windows wallpaper.zip", U + L"\\Desktop\\Game.lnk"})
        OK("no warning for " + U8(x), why(x).empty());
    if (T.wstring().find(L"AppData") == std::wstring::npos) {  // where the dummy folder isn't already app data
        Put(T / "prog" / "run.exe", "x");
        OK("a lone program is fine", why((T / "prog" / "run.exe").wstring()).empty());
        Put(T / "prog" / "lib.dll", "x");
        OK("a program with its parts is not", !why((T / "prog" / "run.exe").wstring()).empty());
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    auto link = [&](const char* n, const std::wstring& to) {
        IShellLinkW* l;
        IPersistFile* pf;
        (void)CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&l));
        l->SetPath(to.c_str());
        l->QueryInterface(&pf);
        fs::create_directories(T / "lnk");
        pf->Save((T / "lnk" / n).c_str(), TRUE);
        pf->Release();
        l->Release();
    };
    link("good.lnk", (E / "mix" / "file.txt").wstring());
    link("broken.lnk", (T / "nowhere" / "gone.exe").wstring());
    link("usb.lnk", L"Q:\\game.exe");
    auto bs = BrokenShortcuts({(T / "lnk").wstring()}, st);
    OK("only the broken shortcut", bs.size() == 1 && bs[0].path.ends_with(L"broken.lnk"));
    fs::create_directories(T / "to");
    Put(T / "to/m.txt", "already here");
    Put(T / "from/m.txt", "moving");
    auto mv = MoveFiles({(T / "from" / "m.txt").wstring()}, (T / "to").wstring(), nullptr);
    int cnt = 0;
    for (auto& x : fs::directory_iterator(T / "to")) {
        (void)x;
        cnt++;
    }
    OK("moves without replacing a file of the same name",
       mv.size() == 1 && cnt == 2 && fs::file_size(T / "to/m.txt") == 12);
    for (auto& jg : JunkGroups())
        if (jg.aged) {
            SetAge(jg, 0);
            for (auto& x : jg.places) OK("never keeps less than a day", x.minAgeHours == 24);
        }
    auto logf = (T / "log" / "history.log").wstring();
    {
        History hs(logf);
        OK("log starts empty", hs.entries.empty());
        LogEntry one{0, "Cleared", "Temp\tfiles\n", 500, 3, 1, "", {"C:\\é\\a.tmp", "b"}};
        OK("log saves", hs.Add(one) && hs.Add({0, "Turned on", "Game Mode"}));
    }
    {
        std::ofstream(logf, std::ios::app) << "damaged line\nE\tx\ty\n";
    }
    {
        History hs(logf);
        OK("log reads back, newest first, skipping damage",
           hs.entries.size() == 2 && hs.entries[0].what == "Game Mode" && hs.entries[1].what == "Temp files " &&
               hs.entries[1].bytes == 500 && hs.entries[1].skipped == 1 && hs.entries[1].paths.size() == 2 &&
               hs.entries[1].paths[0] == "C:\\é\\a.tmp");
        OK("log clears", hs.Clear() && !fs::exists(logf));
    }
    Put(C / "a.log", "1");
    auto cr = CleanPlace({C.wstring(), L"a.log"}, st);
    OK("clean-up lists what it deleted", cr.paths.size() == 1 && cr.paths[0].ends_with("a.log"));
    auto si = SystemInfo();
    auto it = InfoText(si);
    OK("system info", si.size() >= 5 && it.find("Model") != it.npos && it.find("Edition") != it.npos);
    wchar_t pc[256];
    DWORD pn = 256;
    GetComputerNameW(pc, &pn);
    OK("system info leaves out the PC and user name",
       it.find(U8(pc)) == it.npos && it.find(U8(Env(L"USERNAME"))) == it.npos);
    OK("memory list", TopMemory().size() == 6);

    fs::path G = T / "Steam";
    auto esc = [](std::string x) {
        std::string o;
        for (char c : x) {
            if (c == '\\') o += c;
            o += c;
        }
        return o;
    };
    fs::path lib2 = T / "Lib2";
    Put(G / "steamapps/libraryfolders.vdf", "\"libraryfolders\"\n{\n\"0\"{\"path\"\t\t\"" + esc(G.string()) +
                                                "\"}\n\"1\"{\"path\"\t\t\"" + esc(lib2.string()) + "\"}}");
    auto old = std::to_string(time(nullptr) - 200 * 86400);
    Put(G / "steamapps/appmanifest_10.acf",
        "\"AppState\"{\"appid\"\t\"10\"\n\"name\"\t\"Old "
        "\\\"Quest\\\"\"\n\"installdir\"\t\"Quest\"\n\"SizeOnDisk\"\t\"5000\"\n\"LastPlayed\"\t\"" +
            old + "\"}");
    Put(G / "steamapps/appmanifest_228980.acf", "\"appid\"\t\"228980\"\n\"name\"\t\"Steamworks\"");
    Put(lib2 / "steamapps/appmanifest_20.acf", "\"appid\"\t\"20\"\n\"name\"\t\"Never\"\n\"LastPlayed\"\t\"0\"");
    Put(lib2 / "steamapps/appmanifest_30.acf", "broken {{{");
    auto g = SteamGames(G.wstring());
    OK("reads both Steam libraries", g.size() == 2);
    for (auto& x : g)
        if (x.size)
            OK("game details", x.name == "Old \"Quest\"" && x.size == 5000 && DaysSince(x.lastPlayed) == 200 &&
                                   x.uninstall == L"steam://uninstall/10");
        else
            OK("never played", x.lastPlayed == 0);
    Put(T / "Epic/a.item",
        "{\n\"DisplayName\": \"Epic One\",\n\"InstallLocation\": \"C:\\\\Games\\\\One\",\n\"InstallSize\": "
        "7000,\n\"AppName\": \"one\",\n\"MainGameAppName\": \"one\"}");
    Put(T / "Epic/b.item", "{\"DisplayName\": \"Extra\", \"AppName\": \"dlc\", \"MainGameAppName\": \"one\"}");
    auto e = EpicGames((T / "Epic").wstring());
    OK("Epic game, not its extra", e.size() == 1 && e[0].size == 7000 && e[0].folder == L"C:\\Games\\One");

    // Settings: point "current user" at an empty dummy key, so real settings are never touched.
    HKEY fake;
    // Each run gets its own, so two can run at once
    const auto sandbox = L"Software\\NightsweepTest" + std::to_wstring(GetCurrentProcessId());
    RegCreateKeyExW(HKEY_CURRENT_USER, sandbox.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &fake, nullptr);
    RegOverridePredefKey(HKEY_CURRENT_USER, fake);
    auto tw = Tweaks();
    int tried = 0;
    for (auto& t : tw)
        if (t.id == "gamemode" || t.id == "dvr" || t.id == "suggested") {
            tried++;
            bool was = t.on;
            OK("turns " + t.id + " over", Apply(t, !was) && t.get() == !was);
            OK("remembers " + t.id, Changed(tw) == 1);
            OK("puts " + t.id + " back", PutBack(tw) && t.get() == was && Changed(tw) == 0);
        }
    OK("tried three settings", tried == 3);
    auto extra = MiscTweaks();
    tried = 0;
    for (auto& t : extra) {
        if (t.id == "mouse" || t.id == "sticky") continue;  // these are real settings even here
        tried++;
        bool was = t.on;
        OK("turns " + t.id + " over", Apply(t, !was) && t.get() == !was);
        OK("puts " + t.id + " back", PutBack(extra) && t.get() == was && Changed(extra) == 0);
    }
    OK("tried the extra settings", tried >= 3);
    OK("no turn-off timer to start with", ShutdownSecondsLeft() == 0 && !ShutdownIn(0) && !ShutdownIn(5000));
    if (GetEnvironmentVariableW(L"GITHUB_ACTIONS", nullptr, 0)) {  // only on a machine that is thrown away
        bool set = ShutdownIn(60);
        int left = ShutdownSecondsLeft();
        OK("cancels the turn-off timer", StopShutdown() && ShutdownSecondsLeft() == 0);
        OK("sets the turn-off timer", set && left > 3500 && left <= 3600);
        std::cout << "NOTE set and cancelled a real turn-off timer\n";
    }

    // Wallpaper settings are remembered, and bad ones fall back to a built-in scene
    OK("starts with the first scene", LoadWall().scene == 0 && LoadWall().restOnBattery);
    SaveWall({3, L"C:\\a.mp4", false});
    OK("remembers the wallpaper",
       LoadWall().scene == 3 && LoadWall().file == L"C:\\a.mp4" && !LoadWall().restOnBattery);
    SaveWall({99, L"", true});
    OK("ignores a scene that doesn't exist", LoadWall().scene == 0);
    SaveWall({-1, L"", true});
    OK("ignores an empty file", LoadWall().scene == 0);
    OK("ignores missing game artwork", (SaveWall({kArt, L"", true}), LoadWall().scene == 0));
    WallSettings all{kArt, L"C:\\h.jpg", true, 50, 45, 30, true};
    SaveWall(all);
    auto back = LoadWall();
    OK("remembers every wallpaper option", back.scene == kArt && back.speed == 50 && back.light == 45 &&
                                               back.change == 30 && back.smooth && back.file == all.file);
    all.speed = 9999;
    all.light = 0;
    SaveWall(all);
    OK("keeps options sensible", LoadWall().speed == 200 && LoadWall().light == 25);
    const wchar_t* searchKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Search";
    SetRegDword(HKEY_CURRENT_USER, searchKey, L"SearchboxTaskbarMode", 3);
    for (auto& t : extra)
        if (t.id == "search")
            OK("puts back the exact search box style",
               Apply(t, true) && RegDword(HKEY_CURRENT_USER, searchKey, L"SearchboxTaskbarMode") == 0u &&
                   PutBack(extra) && RegDword(HKEY_CURRENT_USER, searchKey, L"SearchboxTaskbarMode") == 3u);
    OK("wallpaper starts with Windows only when asked",
       !WallAtLogin() && SetWallAtLogin(true) && WallAtLogin() && SetWallAtLogin(false) && !WallAtLogin());

    // Windows hands back what was asked for before, so this shows the request really registered
    KeepAwake(true);
    auto asked = SetThreadExecutionState(ES_CONTINUOUS);
    OK("keeps the screen and PC awake", (asked & ES_SYSTEM_REQUIRED) && (asked & ES_DISPLAY_REQUIRED));
    KeepAwake(true);
    KeepAwake(false);
    OK("lets them sleep again", !(SetThreadExecutionState(ES_CONTINUOUS) & (ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED)));

    // Laptop game mode: picks the game itself, and puts back exactly what was there
    OK("changes one graphics setting and keeps the rest",
       WithField(L"A=1;GpuPreference=1;B=2;", L"GpuPreference", L"2") == L"A=1;B=2;GpuPreference=2;" &&
           WithField(L"", L"GpuPreference", L"2") == L"GpuPreference=2;");
    for (auto* n : {"Game/bin/game.exe", "Game/launcher.exe", "Game/_redist/vc.exe", "Game/CrashReporter.exe",
                    "Game/unins000.exe", "Game/EasyAntiCheat/eac.exe"})
        Put(T / n, std::string(200'000, 'x'));
    Put(T / "Game/tiny.exe", "x");
    auto exes = GameExes((T / "Game").wstring(), st);
    OK("finds the game and not its helpers", exes.size() == 2);
    const std::wstring gfx = L"Software\\Microsoft\\DirectX\\UserGpuPreferences";
    auto pref = [&](const wchar_t* n) { return RegText(HKEY_CURRENT_USER, gfx, n).value_or(L"none"); };
    auto text = [&](const wchar_t* n, const std::wstring& v) {
        RegSetKeyValueW(HKEY_CURRENT_USER, gfx.c_str(), n, REG_SZ, v.c_str(), DWORD(v.size() + 1) * 2);
    };
    text(L"mine.exe", L"GpuPreference=1;AutoHDREnable=1;");
    text(L"already.exe", L"GpuPreference=2;");
    text(L"DirectXUserGlobalSettings", L"SwapEffectUpgradeEnable=0;VRROptimizeEnable=1;");
    std::vector<Tweak> some;  // without the power plan, which is a real setting even here
    for (auto& t : Tweaks())
        if (t.id == "gamemode" || t.id == "dvr") some.push_back(t);
    Tweak power;  // a stand-in for it
    static bool plan = false;
    power.id = "power";
    power.get = [] { return plan; };
    power.set = [](bool on) {
        plan = on;
        return true;
    };
    some.push_back(power);
    SetRegDword(HKEY_CURRENT_USER, L"Software\\Microsoft\\GameBar", L"AutoGameModeEnabled", 1);
    OK("game mode starts", !GameModeOn() && GameModeStart(some) && GameModeOn() && plan && some[1].get());
    for (auto* n : {L"new.exe", L"mine.exe", L"already.exe"}) OK("uses the fast graphics chip", UseFastGraphics(n));
    UseFastGraphics(L"mine.exe");  // twice, to be sure the first value is the one remembered
    OK("sets each game", pref(L"new.exe") == L"GpuPreference=2;" &&
                             pref(L"mine.exe") == L"AutoHDREnable=1;GpuPreference=2;" && FastGraphicsCount() == 2);
    OK("sets windowed games", pref(L"DirectXUserGlobalSettings") == L"VRROptimizeEnable=1;SwapEffectUpgradeEnable=1;");
    OK("game mode stops and puts everything back",
       GameModeStop(some) && !GameModeOn() && !plan && some[0].get() && !some[1].get() && pref(L"new.exe") == L"none" &&
           pref(L"mine.exe") == L"GpuPreference=1;AutoHDREnable=1;" && pref(L"already.exe") == L"GpuPreference=2;" &&
           pref(L"DirectXUserGlobalSettings") == L"SwapEffectUpgradeEnable=0;VRROptimizeEnable=1;" &&
           FastGraphicsCount() == 0);
    const wchar_t* run = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    for (auto n : {L"Dummy App", L"SecurityHealth"}) RegSetKeyValueW(HKEY_CURRENT_USER, run, n, REG_SZ, L"x.exe", 12);
    auto find = [] {
        for (auto& a : StartupApps())
            if (a.value == L"Dummy App") return a;
        return StartupApp{};
    };
    auto sa = find();
    OK("startup app off and on again",
       sa.on && SetStartup(sa, false) && !find().on && SetStartup(sa, true) && find().on);
    bool sec = false;
    for (auto& a : StartupApps()) sec |= a.name == "SecurityHealth";
    OK("Windows Security is never offered", !sec);
    RegOverridePredefKey(HKEY_CURRENT_USER, nullptr);
    RegCloseKey(fake);
    RegDeleteTreeW(HKEY_CURRENT_USER, sandbox.c_str());

    Usb(T);
    Pictures(T);
    OK("sizes", Bytes(0) == "0 B" && Bytes(1536) == "1.50 KB" && Bytes(5ull << 30) == "5.00 GB" &&
                    Count(1234567) == "1,234,567");
    Put(T / "bin/nightsweep test file.txt", "recycle me");
    auto gone = Recycle({(T / "bin" / "nightsweep test file.txt").wstring()}, nullptr);
    OK("moves a file to the Recycle Bin", gone.size() == 1);
    // Only on GitHub's build machines, which are thrown away afterwards
    if (Env(L"GITHUB_ACTIONS") == L"true" && IsAdmin() && HasEdge()) {
        auto edge = RemoveEdge(st);
        OK("removes Edge " + edge, edge.empty() && !HasEdge() && EdgeRemoved());
        OK("leaves no trace of the setting it needs",
           !RegText(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Microsoft\\EdgeUpdateDev", L"AllowUninstall"));
        OK("leaves WebView2 alone", fs::exists(Env(L"ProgramFiles(x86)") + L"\\Microsoft\\EdgeWebView\\Application"));
        std::cout << "NOTE removed Edge for real\n";
    } else if (!IsAdmin())
        OK("won't remove Edge without administrator access", !RemoveEdge(st).empty());
    std::cout << good << " passed, " << bad << " failed\n";
    return bad != 0;
}
