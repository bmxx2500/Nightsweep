#pragma once
#include "games.h"

struct FoundWall {
    std::string name;
    std::wstring file;
};

// The wide artwork Steam already keeps on this PC for each game. Nothing is copied or sent anywhere.
std::vector<FoundWall> GameArt(const std::wstring& steam);
std::wstring SteamFolder();
