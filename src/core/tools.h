#pragma once
#include "util.h"
#include <mutex>

/* Connection test. Sends a few small "are you there?" messages, the same as Windows' ping command. */
struct PingTarget {
    const char *name, *about;
    uint32_t address = 0;    // as Windows stores it, or 0 if it couldn't be found
    std::vector<int> times;  // milliseconds, or -1 for a lost one

    int Lost() const;  // percent
    double Average() const;
    double Jitter() const;  // how much it varies from one to the next
};

std::vector<PingTarget> PingTargets();  // your router, then two well-known internet services
int PingOnce(uint32_t address, int patience = 1000);
std::string PingAdvice(const std::vector<PingTarget>& t);

bool RestartExplorer(std::stop_token st = {});  // Windows brings the taskbar and desktop back
bool ClearClipboard(HWND wnd);                  // including Windows' clipboard history
void TurnScreenOff(HWND wnd);
