#pragma once
#include "util.h"
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <thread>

struct OnlineWall {
    std::string name, game, style;
    std::string preview, full;  // the end of each picture's address, such as /ab/cd/abcd....jpg
};

// Sorts any game into a series and a style: "Call of Duty: Black Ops III" is "Call of Duty" and "Shooters"
std::pair<std::string, std::string> SortGame(const std::string& name);
extern const std::vector<const char*> kStyles;

std::vector<OnlineWall> ReadOnlineList(const std::string& text);
bool SafePicture(const std::string& path);   // only the exact kind of address the list should contain
bool AllowedSite(const std::wstring& host);  // the only places the app downloads from
bool Fetch(const std::wstring& url, size_t max, std::stop_token st, std::string* out);
std::string JsonText(std::string_view in, const char* key);  // one piece of text from a list
std::string PlainText(std::string s);                        // without curly quotes and trade mark signs
// Files only get their real name once they are complete
bool WriteWhole(const std::wstring& to, const std::string& data);
bool SavePicture(const std::wstring& url, const std::wstring& to, size_t max, std::stop_token st);
// A place in the downloads folder with a readable name, and eight letters to keep two with the same name apart
std::wstring DownloadName(const std::string& name, const std::string& code, const std::wstring& ending);

/** A few threads that download things, so the interface never waits. */
class Workers {
protected:
    explicit Workers(HWND tell) : tell(tell) {}  // the window to wake when something arrives

    ~Workers() = default;
    void Finish();                                                           // call first when closing
    void Add(std::function<void(std::stop_token)> job, bool first = false);  // call with m held
    HWND tell;
    std::mutex m;

private:
    void Work(std::stop_token st);
    std::condition_variable_any wake;
    std::deque<std::function<void(std::stop_token)>> jobs;
    std::vector<std::jthread> workers;
};

/** The free wallpapers on Xbox's website. Nothing is downloaded until Load is called. */
class OnlineWalls : Workers {
public:
    enum State { Off, Loading, Ready, Failed };

    explicit OnlineWalls(HWND tell) : Workers(tell) {}

    ~OnlineWalls() { Finish(); }

    void Load();
    State Now();

    const std::vector<OnlineWall>& List() const { return list; }  // once Ready

    std::wstring Preview(const OnlineWall& w);  // empty until it has been downloaded
    void Pick(const OnlineWall& w);             // downloads the full picture
    bool Picking(const OnlineWall& w);
    bool TakePicked(std::wstring* file);  // true once, when it has finished. Empty if it failed.

    static std::wstring FullFile(const OnlineWall& w);  // in the downloads folder, with a readable name
    static std::wstring OldFile(const OnlineWall& w);   // where version 1.6 kept it

private:
    std::vector<OnlineWall> list;
    static constexpr uint64_t kWaiting = 1, kDone = 2;
    std::map<std::string, uint64_t> previews;  // one of those, or when to try again after a failure
    std::string picking;
    std::optional<std::wstring> picked;
    State state = Off;
};
