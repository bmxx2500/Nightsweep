#pragma once
#include "games.h"

struct FoundWall {
    std::string name;
    std::wstring file;
};

// The wide artwork Steam already keeps on this PC for each game. Nothing is copied or sent anywhere.
std::vector<FoundWall> GameArt(const std::wstring& steam);
std::wstring SteamFolder();

/* Downloaded wallpapers go in C:\NightSweep, where they're easy to find */
std::wstring DownloadFolder(bool make = false);  // ends without a backslash
std::vector<FoundWall> Downloads();              // every picture and video in it, newest first
bool IsStill(const std::wstring& file);          // a picture that doesn't move by itself
bool IsWallpaper(const std::wstring& file);
std::string NiceName(const std::wstring& file);  // without the ending or the code that keeps names apart
