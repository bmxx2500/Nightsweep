#pragma once
#include "util.h"

struct InfoCard {
    std::string title;
    int column = 0;
    std::vector<std::pair<std::string, std::string>> rows;
};

struct Busy {
    std::string name;
    uint64_t memory = 0;
    int count = 0;
};

// From the PC's own hardware table
struct Hardware {
    bool laptop = false, sodimm = false;
    int sticks = 0, slots = 0;
    unsigned speed = 0;
    std::string memoryType;
};

Hardware ReadHardware();
bool WindowsOnHardDrive();

std::vector<InfoCard> SystemInfo();  // no user name, PC name or serial numbers, so it is safe to share
std::string InfoText(const std::vector<InfoCard>& c);
std::string Uptime();
bool RestartNeeded();                       // Windows Update is waiting for a restart
std::vector<Busy> TopMemory(size_t n = 6);  // apps using the most memory, grouped by name
