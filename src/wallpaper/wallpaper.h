#pragma once
#include "util.h"

/** Animated wallpaper. It runs as a second, small copy of Nightsweep, so it carries on after the window is closed. */
constexpr int kFile = -1, kArt = -2;
constexpr int kFromScenes = 0, kFromDownloads = 1, kFromGames = 2;

struct WallSettings {
    int scene = 0;      // one of kScenes, or kFile or kArt
    std::wstring file;  // a video, GIF or picture, or game artwork
    bool restOnBattery = true;
    int speed = 100, light = 100;  // percent
    int change = 0;                // minutes before moving to the next one, or 0 to stay
    bool smooth = false;           // 60 pictures a second instead of 30
    int from = 0;                  // what it changes between: kFromScenes, kFromDownloads or kFromGames
    bool motion = true;            // add movement to still pictures
    int effect = 0;                // one of kEffects, drawn over the wallpaper
    bool follow = false;           // pictures and videos lean towards the mouse
};

WallSettings LoadWall();
void SaveWall(const WallSettings& s);
bool WallRunning();
bool WallStart();  // starts it, or tells it the settings have changed
bool WallStop();
bool WallAtLogin();
bool SetWallAtLogin(bool on);
std::string WallProblem();  // why the chosen file couldn't be shown, if it couldn't

// The wallpaper to change to, or false if there is nothing else to show
bool NextWall(WallSettings& s, const std::vector<std::wstring>& files);

int WallpaperMain(bool neverRest = false);  // what "Nightsweep.exe --wallpaper" does
