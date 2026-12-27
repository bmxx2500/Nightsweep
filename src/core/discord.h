#pragma once
#include "util.h"

/** A custom status for Discord. A second, small copy of Nightsweep keeps it showing after the window is closed.
    It talks to the Discord app on this PC through the channel Discord provides, and never sees your account. */
struct DiscordStatus {
    std::string app;                         // the number of the user's own app on Discord's developer site
    int type = 0;                            // 0 playing, 2 listening, 3 watching, 5 competing
    std::string details, state;              // the two lines. {game}, {cpu} and {ram} are filled in.
    std::string image, imageText;            // an https address, or the name of a picture uploaded to the app
    std::string label1, url1, label2, url2;  // buttons
    int timer = 1;                           // 0 none, 1 counts up, 2 the time of day
};

DiscordStatus LoadDiscord();
void SaveDiscord(const DiscordStatus& s);
bool ValidApp(const std::string& id);
std::string DiscordTrouble(const DiscordStatus& s);  // what needs fixing first, or nothing

struct LiveFacts {
    std::string game;  // the Steam game that's running, if any
    int cpu = 0, ram = 0;
};

std::string FillIn(std::string text, const LiveFacts& f);
// The message Discord expects. "start" and "midnight" are in seconds since 1970.
std::string ActivityJson(const DiscordStatus& s, const LiveFacts& f, unsigned pid, long long start, long long midnight);
std::string RunningSteamGame();

/* The channel to the Discord app */
class DiscordPipe {
public:
    ~DiscordPipe() { Close(); }

    bool Open(const std::wstring& name);  // without the number on the end
    bool Send(int kind, const std::string& json);
    int Read(std::string* json, int ms);  // the kind of message, -1 for nothing yet, or -2 if it has closed
    void Close();

private:
    bool Move(void* data, DWORD size, bool write);
    HANDLE pipe = INVALID_HANDLE_VALUE;
};

// Says hello and waits for the answer. Gives the reason if Discord refuses.
std::string DiscordHello(DiscordPipe& p, const std::string& app);

bool DiscordOn();
bool DiscordStart();  // starts it, or tells it the settings have changed
bool DiscordStop();
bool DiscordAtLogin();
bool SetDiscordAtLogin(bool on);
std::string DiscordState();  // what the second copy last said
int DiscordMain();           // what "Nightsweep.exe --discord" does
