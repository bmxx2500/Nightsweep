#include "discord.h"
#include "games.h"
#include <algorithm>
#include <ctime>

#define KEY L"Software\\Nightsweep\\Discord"
#define RUN L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
static const wchar_t *kMutex = L"Local\\NightsweepDiscord", *kStop = L"Local\\NightsweepDiscordStop",
                     *kChanged = L"Local\\NightsweepDiscordChanged", *kRunName = L"Nightsweep Discord status";

static void SetText(const wchar_t* key, const wchar_t* name, const std::wstring& v) {
    RegSetKeyValueW(HKEY_CURRENT_USER, key, name, REG_SZ, v.c_str(), DWORD(v.size() + 1) * 2);
}

static const std::pair<const wchar_t*, std::string DiscordStatus::*> kTexts[] = {
    {L"App", &DiscordStatus::app},     {L"Details", &DiscordStatus::details},     {L"State", &DiscordStatus::state},
    {L"Image", &DiscordStatus::image}, {L"ImageText", &DiscordStatus::imageText}, {L"Label1", &DiscordStatus::label1},
    {L"Url1", &DiscordStatus::url1},   {L"Label2", &DiscordStatus::label2},       {L"Url2", &DiscordStatus::url2}};

DiscordStatus LoadDiscord() {
    DiscordStatus s;
    s.details = "Now: {game}";
    s.state = "Processor {cpu}, memory {ram}";
    for (auto& [name, field] : kTexts)
        if (auto v = RegText(HKEY_CURRENT_USER, KEY, name)) s.*field = U8(*v);
    int type = (int)RegDword(HKEY_CURRENT_USER, KEY, L"Type").value_or(0);
    s.type = type == 2 || type == 3 || type == 5 ? type : 0;
    s.timer = std::clamp((int)RegDword(HKEY_CURRENT_USER, KEY, L"Timer").value_or(1), 0, 2);
    return s;
}

void SaveDiscord(const DiscordStatus& s) {
    for (auto& [name, field] : kTexts) SetText(KEY, name, W(s.*field));
    SetRegDword(HKEY_CURRENT_USER, KEY, L"Type", s.type);
    SetRegDword(HKEY_CURRENT_USER, KEY, L"Timer", s.timer);
}

bool ValidApp(const std::string& id) {
    return id.size() >= 17 && id.size() <= 20 && id.find_first_not_of("0123456789") == id.npos;
}

static bool Address(const std::string& u, bool secure) {
    auto rest = u.starts_with("https://") ? 8 : !secure && u.starts_with("http://") ? 7 : 0;
    return rest && u.size() > size_t(rest) + 3 && u.size() <= (secure ? 256 : 512) && u.find('.', rest) != u.npos &&
           std::none_of(u.begin(), u.end(), [](char c) { return (unsigned char)c <= ' ' || c == '"'; });
}

static size_t Letters(const std::string& s) {
    return std::count_if(s.begin(), s.end(), [](char c) { return (c & 0xC0) != 0x80; });
}

std::string DiscordTrouble(const DiscordStatus& s) {
    if (s.app.empty()) return "Add your application ID first.";
    if (!ValidApp(s.app)) return "The application ID should be 17 to 20 digits.";
    for (auto* t : {&s.details, &s.state, &s.imageText})
        if (Letters(*t) == 1) return "Discord needs at least two letters on each line.";
    if (s.image.find(':') != s.image.npos && !Address(s.image, true))
        return "The picture's address must start with https://";
    for (auto& [label, url] : {std::pair{&s.label1, &s.url1}, std::pair{&s.label2, &s.url2}}) {
        if (label->empty() && url->empty()) continue;
        if (label->empty() || url->empty()) return "Each button needs both a name and a web address.";
        if (Letters(*label) > 32) return "Button names can be up to 32 letters.";
        if (!Address(*url, false)) return "Button addresses must start with https://";
    }
    return "";
}

std::string FillIn(std::string t, const LiveFacts& f) {
    for (auto& [name, value] :
         {std::pair<std::string, std::string>{"{game}", f.game.empty() ? "between games" : f.game},
          {"{cpu}", std::to_string(f.cpu) + "%"},
          {"{ram}", std::to_string(f.ram) + "%"}})
        for (size_t i = 0; (i = t.find(name, i)) != t.npos; i += value.size()) t.replace(i, name.size(), value);
    return t;
}

static std::string Text(const std::string& s, size_t most) {  // as JSON, cut between letters
    std::string o = "\"";
    size_t n = 0;
    for (unsigned char c : s) {
        if ((c & 0xC0) != 0x80 && n++ == most) break;
        char x[8];
        if (c < 32) {
            snprintf(x, sizeof x, "\\u%04x", c);
            o += x;
        } else {
            if (c == '"' || c == '\\') o += '\\';
            o += (char)c;
        }
    }
    return o + "\"";
}

std::string ActivityJson(const DiscordStatus& s, const LiveFacts& f, unsigned pid, long long start,
                         long long midnight) {
    std::string a = "{\"type\":" + std::to_string(s.type);
    auto line = [&](const char* key, const std::string& t) {
        auto v = FillIn(t, f);
        if (Letters(v) > 1) a += std::string(",\"") + key + "\":" + Text(v, 128);
    };
    line("details", s.details);
    line("state", s.state);
    if (s.timer) a += ",\"timestamps\":{\"start\":" + std::to_string(s.timer == 2 ? midnight : start) + "}";
    if (!s.image.empty()) {
        a += ",\"assets\":{\"large_image\":" + Text(s.image, 256);
        if (Letters(s.imageText) > 1) a += ",\"large_text\":" + Text(FillIn(s.imageText, f), 128);
        a += "}";
    }
    std::string b;
    for (auto& [label, url] : {std::pair{&s.label1, &s.url1}, std::pair{&s.label2, &s.url2}})
        if (!label->empty() && Address(*url, false))
            b += (b.empty() ? "" : ",") + std::string("{\"label\":") + Text(*label, 32) +
                 ",\"url\":" + Text(*url, 512) + "}";
    if (!b.empty()) a += ",\"buttons\":[" + b + "]";
    return "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + std::to_string(pid) + ",\"activity\":" + a +
           "}},\"nonce\":\"nightsweep\"}";
}

std::string RunningSteamGame() {
    auto id = RegDword(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"RunningAppID").value_or(0);
    if (!id) return "";
    static DWORD last = 0;
    static std::string name;
    if (id != last) {
        name.clear();
        for (auto& g : SteamGames(RegText(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath").value_or(L"")))
            if (g.uninstall.substr(g.uninstall.rfind(L'/') + 1) == std::to_wstring(id)) name = g.name;
        last = id;
    }
    return name;
}

bool DiscordPipe::Open(const std::wstring& name) {
    Close();
    for (int i = 0; i < 10 && pipe == INVALID_HANDLE_VALUE; i++)
        // Whatever answers may see who we are, but can't act as us
        pipe = CreateFileW((name + std::to_wstring(i)).c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                           FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
    return pipe != INVALID_HANDLE_VALUE;
}

void DiscordPipe::Close() {
    if (pipe != INVALID_HANDLE_VALUE) CloseHandle(pipe);
    pipe = INVALID_HANDLE_VALUE;
}

// Gives up after three seconds, so a frozen Discord can't freeze this too
bool DiscordPipe::Move(void* data, DWORD size, bool write) {
    OVERLAPPED o{};
    o.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    auto* at = (char*)data;
    bool ok = o.hEvent != nullptr;
    while (ok && size) {
        DWORD n = 0;
        ResetEvent(o.hEvent);
        ok = (write ? WriteFile(pipe, at, size, nullptr, &o) : ReadFile(pipe, at, size, nullptr, &o)) ||
             GetLastError() == ERROR_IO_PENDING;
        if (!ok) break;
        if (WaitForSingleObject(o.hEvent, 3000) != WAIT_OBJECT_0) CancelIoEx(pipe, &o);
        ok = GetOverlappedResult(pipe, &o, &n, TRUE) && n;
        at += n;
        size -= n;
    }
    if (o.hEvent) CloseHandle(o.hEvent);
    return ok;
}

bool DiscordPipe::Send(int kind, const std::string& json) {
    if (pipe == INVALID_HANDLE_VALUE) return false;
    uint32_t top[2]{(uint32_t)kind, (uint32_t)json.size()};
    auto all = std::string((char*)top, sizeof top) + json;
    return Move(all.data(), (DWORD)all.size(), true);
}

int DiscordPipe::Read(std::string* json, int ms) {
    json->clear();
    if (pipe == INVALID_HANDLE_VALUE) return -2;
    for (auto until = GetTickCount64() + ms;; Sleep(20)) {
        DWORD n = 0;
        if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &n, nullptr)) return -2;
        if (n >= 8) break;
        if (GetTickCount64() >= until) return -1;
    }
    uint32_t top[2];
    if (!Move(top, sizeof top, false) || top[0] > 4 || top[1] > 256 * 1024) return -2;
    json->resize(top[1]);
    if (top[1] && !Move(json->data(), top[1], false)) return -2;
    return (int)top[0];
}

enum { kHello, kFrame, kClosing, kPing, kPong };

std::string DiscordHello(DiscordPipe& p, const std::string& app) {
    std::string json;
    if (!ValidApp(app) || !p.Send(kHello, "{\"v\":1,\"client_id\":\"" + app + "\"}")) return "Discord didn't answer.";
    int r = p.Read(&json, 8000);
    if (r == kFrame && json.find("\"READY\"") != json.npos) return "";
    if (json.find("4000") != json.npos || json.find("nvalid Client") != json.npos)
        return "Discord doesn't recognise that application ID.";
    auto why = Quoted(json, "message");
    return why.empty() ? "Discord didn't answer." : "Discord said: " + why;
}

/* The second copy */

static std::wstring Command() {
    std::wstring p(32768, 0);
    p.resize(GetModuleFileNameW(nullptr, p.data(), (DWORD)p.size()));
    return L"\"" + p + L"\" --discord";
}

bool DiscordOn() {
    HANDLE m = OpenMutexW(SYNCHRONIZE, FALSE, kMutex);
    if (m) CloseHandle(m);
    return m != nullptr;
}

static bool Signal(const wchar_t* name) {
    HANDLE e = OpenEventW(EVENT_MODIFY_STATE, FALSE, name);
    bool ok = e && SetEvent(e);
    if (e) CloseHandle(e);
    return ok;
}

bool DiscordStop() {
    if (!DiscordOn()) return true;
    Signal(kStop);
    for (int i = 0; i < 100 && DiscordOn(); i++) Sleep(50);
    return !DiscordOn();
}

bool DiscordStart() {
    if (DiscordAtLogin()) SetDiscordAtLogin(true);  // in case Nightsweep has been moved
    if (DiscordOn()) {
        if (RegText(HKEY_CURRENT_USER, KEY, L"Running").value_or(L"") == Command() + W(kVersion))
            return Signal(kChanged);
        if (!DiscordStop()) return false;  // an older copy
    }
    SetText(KEY, L"Now", L"Connecting to Discord...");
    auto cmd = Command();
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

bool DiscordAtLogin() { return RegText(HKEY_CURRENT_USER, RUN, kRunName).has_value(); }

bool SetDiscordAtLogin(bool on) {
    if (!on) return DelRegValue(HKEY_CURRENT_USER, RUN, kRunName);
    SetText(RUN, kRunName, Command());
    return DiscordAtLogin();
}

std::string DiscordState() { return U8(RegText(HKEY_CURRENT_USER, KEY, L"Now").value_or(L"")); }

static int Processor() {  // percent since the last time it was asked
    static uint64_t was[2];
    FILETIME idle, kernel, user;
    if (!GetSystemTimes(&idle, &kernel, &user)) return 0;
    uint64_t i = Ticks(idle), all = Ticks(kernel) + Ticks(user), di = i - was[0], da = all - was[1];
    bool first = !was[1];
    was[0] = i;
    was[1] = all;
    return first || !da ? 0 : (int)std::clamp<int64_t>(100 - int64_t(di * 100 / da), 0, 100);
}

int DiscordMain() {
    HANDLE one = CreateMutexW(nullptr, FALSE, kMutex);
    if (!one || GetLastError() == ERROR_ALREADY_EXISTS) return 0;
    HANDLE wait[]{CreateEventW(nullptr, TRUE, FALSE, kStop), CreateEventW(nullptr, FALSE, FALSE, kChanged)};
    ResetEvent(wait[0]);
    SetText(KEY, L"Running", Command() + W(kVersion));
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    auto say = [last = std::string()](const std::string& s) mutable {
        if (s != last) SetText(KEY, L"Now", W(s));
        last = s;
    };
    DiscordPipe pipe;
    auto set = LoadDiscord();
    long long start = time(nullptr);
    std::string sent, connected;  // the app it's connected as
    Processor();
    for (ULONGLONG next = 0, shown = 0;;) {
        auto now = GetTickCount64();
        if (connected.empty() && now >= next) {
            next = now + 10'000;
            if (auto wrong = DiscordTrouble(set); !wrong.empty())
                say(wrong);
            else if (!pipe.Open(L"\\\\.\\pipe\\discord-ipc-"))
                say("Waiting for the Discord app to open.");
            else if (auto why = DiscordHello(pipe, set.app); !why.empty()) {
                say(why);
                pipe.Close();
            } else {
                connected = set.app;
                sent.clear();
                shown = 0;
            }
        }
        if (!connected.empty() && (!shown || now - shown >= 15'000)) {  // Discord allows five changes every 20 seconds
            shown = now;
            MEMORYSTATUSEX mem{sizeof mem};
            GlobalMemoryStatusEx(&mem);
            time_t t = time(nullptr);
            tm day{};
            localtime_s(&day, &t);
            day.tm_hour = day.tm_min = day.tm_sec = 0;
            day.tm_isdst = -1;
            auto json = ActivityJson(set, {RunningSteamGame(), Processor(), (int)mem.dwMemoryLoad},
                                     GetCurrentProcessId(), start, mktime(&day));
            if (json != sent && pipe.Send(kFrame, json)) sent = json;
        }
        std::string json;
        for (int r; !connected.empty() && (r = pipe.Read(&json, 0)) != -1;) {
            if (r == kPing) pipe.Send(kPong, json);
            if (r == kFrame) {
                bool wrong = json.find("\"evt\":\"ERROR\"") != json.npos;
                say(wrong ? "Discord said: " + Quoted(json, "message") : "Showing on your Discord profile.");
            }
            if (r == kClosing || r == -2) {
                pipe.Close();
                connected.clear();
                say("Waiting for the Discord app to open.");
            }
        }
        auto w = WaitForMultipleObjects(2, wait, FALSE, 1000);
        if (w == WAIT_OBJECT_0 || w == WAIT_FAILED) break;
        if (w == WAIT_OBJECT_0 + 1) {
            set = LoadDiscord();
            next = 0;
            shown = shown && GetTickCount64() - shown > 4000 ? 0 : shown ? GetTickCount64() - 11'000 : 0;
            if (set.app != connected || !DiscordTrouble(set).empty()) {
                pipe.Close();  // Discord clears the status when the channel closes
                connected.clear();
            }
        }
    }
    pipe.Close();
    SetText(KEY, L"Now", L"");
    for (auto h : wait) CloseHandle(h);
    CloseHandle(one);
    return 0;
}
