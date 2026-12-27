#pragma once
#include "library.h"
#include "online.h"
#include <memory>

/* Moving wallpapers cut from the official trailers on Steam's store pages */
struct LiveGame {
    int id;  // Steam's number for it
    std::string name;
};

struct Trailer {
    int id = 0;
    std::string name, thumb;
    std::string folder;  // the web address its pieces are in
};

enum class Part { Start, Middle, End, All };

extern const std::vector<LiveGame> kLiveGames;                           // popular ones, to start with
std::vector<LiveGame> InstalledLive(const std::vector<FoundWall>& art);  // your own Steam games

std::vector<Trailer> ReadTrailers(const std::string& text);
std::vector<LiveGame> ReadSearch(const std::string& text);
bool SafeTrailer(const std::string& address);  // only the exact kind of address Steam uses

struct Pieces {
    std::string first;              // describes the video
    std::vector<std::string> rest;  // about three seconds each
};

std::string BestVideo(const std::string& text);  // the 1080p list, or the best there is
Pieces ReadPieces(const std::string& text, Part part);
// Makes one ordinary MP4 that starts at zero. Empty if the pieces aren't what was expected.
std::string JoinPieces(const std::string& first, const std::vector<std::string>& rest);

/** Nothing is downloaded until something is asked for. */
class LiveWalls : Workers {
public:
    explicit LiveWalls(HWND tell) : Workers(tell) {}

    ~LiveWalls() { Finish(); }

    struct Found {
        bool ready = false, failed = false;
        std::vector<Trailer> trailers;
    };

    std::shared_ptr<const Found> Trailers(int game);
    std::wstring Thumb(const Trailer& t);  // empty until it has been downloaded
    void Search(const std::string& words);
    bool Searching();
    std::vector<LiveGame> Results();

    void Pick(const std::string& game, const Trailer& t, Part part);
    int Progress(const Trailer& t);  // percent, or -1 if it isn't being downloaded
    bool TakePicked(std::wstring* file);
    static std::wstring File(const std::string& game, const Trailer& t, Part part);

private:
    std::map<int, std::pair<std::shared_ptr<const Found>, uint64_t>> games;  // with when to try again
    std::map<int, uint64_t> thumbs;
    std::string wanted;
    bool searching = false;
    std::vector<LiveGame> results;
    int picking = 0, percent = 0;
    std::optional<std::wstring> picked;
};
