#pragma once
#include "util.h"

/** Animated wallpaper. It runs as a second, small copy of Nightsweep, so it carries on after the window is closed. */
struct WallSettings {
    int scene = 0;      // one of kScenes, or -1 for the file
    std::wstring file;  // a video, GIF or picture
    bool restOnBattery = true;
};

WallSettings LoadWall();
void SaveWall(const WallSettings& s);
bool WallRunning();
bool WallStart();  // starts it, or tells it the settings have changed
bool WallStop();
bool WallAtLogin();
bool SetWallAtLogin(bool on);
std::string WallProblem();  // why the chosen file couldn't be shown, if it couldn't

int WallpaperMain(bool neverRest = false);  // what "Nightsweep.exe --wallpaper" does
