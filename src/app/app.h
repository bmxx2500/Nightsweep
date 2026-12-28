#pragma once
#include "clean.h"
#include "debloat.h"
#include "games.h"
#include "history.h"
#include "important.h"
#include "laptop.h"
#include "misc.h"
#include "parts.h"
#include "startup.h"
#include "storage.h"
#include "sysinfo.h"
#include "tweaks.h"
#include "usb.h"
#include <map>
#include <mutex>
#include <thread>

struct Confirm {
    std::string title, text, button;
    bool danger = false;
    std::function<void()> yes;
    std::function<void()> no;  // Cancel, or keeping the file
    std::string keep;          // set for a warning: the safe button comes first, with this label
    std::string why;           // the reason, shown in its own box
    std::string whyTitle = "Why it's important";
    std::string others;  // a third button
    std::function<void()> other;
};

struct UsbPage {
    struct Notes {  // what the last job on a drive found
        std::string threats, errors, backup;
        bool broken = false;
    };

    std::vector<UsbDrive> drives;
    bool done = false, stoppable = false, pretend = false;  // pretend: made-up drives, for pictures
    std::wstring chosen, formatFor;
    std::map<std::wstring, UsbHealth> health;  // by the drive's permanent name
    std::map<std::wstring, UsbJunk> junk;
    std::map<std::wstring, Notes> notes;
    std::map<std::wstring, UsbLink> links;
    std::map<std::wstring, std::optional<bool>> fast;
    std::map<std::wstring, SpeedTest> speeds;
    std::vector<Tweak> tweaks;
    bool bin = false, check = true, full = false, sure = false;
    int format = 0;
    char name[33]{};
    std::atomic<bool> looking = false;
    std::jthread look;
};

struct App {
    HWND wnd = nullptr;
    std::mutex m;  // held by the interface while drawing, and by jobs only to hand over results
    std::jthread job;
    std::atomic<bool> busy = false;
    std::string jobName;
    Progress prog;
    std::atomic<uint64_t> freed = 0;
    int page = 0, tab = 0;
    std::vector<JunkGroup> junk;
    bool junkDone = false, filesDone = false, gamesDone = false;
    StorageScan files;
    FolderMap folders;
    std::wstring inside;
    bool foldersDone = false;
    std::vector<BigFile> downloads;
    std::vector<std::pair<std::wstring, bool>> empties;
    std::vector<Shortcut> shortcuts;
    bool extrasDone = false;
    std::vector<InfoCard> info;
    std::vector<Busy> busiest;
    Rig rig;
    int rigCpu = -1, rigGpu = -1;  // another PC chosen on the Upgrades page, or -1 for this one
    std::vector<FoundApp> builtIn;
    std::vector<const BuiltIn*> removed;
    bool edge = false, edgeGone = false, otherBrowser = false;
    std::vector<Program> bundled;  // antivirus and other programs PCs often come with
    bool oneDrive = false, debloatDone = false;
    std::jthread look;  // finds built-in apps without holding up a scan
    History history;
    int tempDays = 3;
    std::vector<Game> games;
    std::vector<Program> programs;
    std::vector<StartupApp> startup;
    std::vector<Tweak> tweaks, misc;
    std::vector<Drive> drives;
    float cpu[60]{}, mem[60]{};
    int at = 0;
    uint64_t memTotal = 0, memUsed = 0;
    std::string toast;
    double toastUntil = 0;
    bool toastBad = false;
    std::optional<Confirm> ask;
    bool admin = false;
    bool gameMode = false;  // laptop game mode
    bool stayAwake = false;
    UsbPage usb;

    void Init(HWND h);
    void Start(std::string name, std::function<void(std::stop_token)> f);
    void ScanAll(bool filesToo = true);

    void Log(LogEntry e) { history.Add(std::move(e)); }  // call with m held

    void ScanJunkOnly();
    void Say(std::string s, bool bad = false);
    void Sample();  // processor and memory use, once a second
    void Draw();
};

struct ID3D11Device;
struct ID3D11DeviceContext;
ID3D11Device* Graphics();
ID3D11DeviceContext* GraphicsContext();
bool WindowButtonsHit(POINT client);  // true where the window can be dragged
