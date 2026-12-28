#pragma once
#include "clean.h"
#include "storage.h"
#include "tweaks.h"
#include <optional>

/* Drives plugged in by USB. Windows' own drive, and anything Windows or Nightsweep is using, can be looked at but
   never formatted. */
enum class UsbKind { Unknown, Flash, HardDisk, Ssd };

struct UsbDrive {
    std::wstring root;                       // E:
    std::string label, format, model;        // format: NTFS, exFAT... or empty if Windows can't read it
    uint64_t total = 0, free = 0, disk = 0;  // disk: the size of the whole device
    UsbKind media = UsbKind::Unknown;
    bool trim = false, locked = false;  // locked: write protected
    DWORD number = 0;                   // Windows' number for the device
    std::wstring volume;                // Windows' permanent name for this part of it
    std::string serial;                 // only used to recognise it, never shown or logged
    bool pretend = false;               // a disk made by the tests

    std::string Name() const;  // "Holiday photos (E:)"
};

std::vector<UsbDrive> UsbDrives(bool pretend = false);
bool SameDrive(const UsbDrive& a, const UsbDrive& b);
std::optional<UsbDrive> SameAgain(const UsbDrive& d);  // the same drive as it is now, if still plugged in
std::string InUse(const UsbDrive& d);                  // why it mustn't be formatted, or nothing

/* Health */
struct UsbHealth {
    enum { Unknown, Good, Watch, Bad } verdict = Unknown;

    std::string summary;
    std::vector<std::pair<std::string, std::string>> facts;
    uint64_t when = 0;
};

UsbHealth CheckHealth(const UsbDrive& d, std::stop_token st);

struct ReadTest {
    int files = 0, failed = 0;
    uint64_t bytes = 0;
    double seconds = 0;
};

ReadTest TestReading(const std::wstring& root, std::stop_token st, double seconds = 15);  // reads some of the files

/* Speed */
struct UsbLink {
    enum { Unknown, Usb1, Usb2, Usb3, Usb3Plus } now = Unknown;

    bool faster = false;    // the drive can go faster than this
    bool fastPort = false;  // and so can the port, which leaves the cable or a loose plug
};

UsbLink Connection(const UsbDrive& d);

struct SpeedTest {
    double read = 0, write = 0;  // MB a second
    std::string error;
};

/** Writes one temporary file, reads it back and deletes it. Nothing else is touched. */
SpeedTest TestSpeed(const std::wstring& root, std::stop_token st, uint64_t size = 256ull << 20, double seconds = 8);

/** Windows' "Better performance" setting: finished writes wait in memory, so the drive must be ejected before it's
    unplugged. Nothing when Windows won't say. */
std::optional<bool> FastWrites(const UsbDrive& d);
bool SetFastWrites(const UsbDrive& d, bool on);
std::vector<Tweak> UsbTweaks();

/* Scan, repair and defragment, using Windows' own tools */
struct ToolResult {
    bool ran = false;
    DWORD code = 0;
    std::string text;
};

enum class Scan { Clean, Problems, Failed, Stopped };

Scan ScanForThreats(const UsbDrive& d, std::stop_token st);
Scan ScanForErrors(const UsbDrive& d, std::stop_token st);  // changes nothing
bool RepairErrors(const UsbDrive& d, std::stop_token st);
std::string WhyNoDefrag(const UsbDrive& d);  // or nothing if it can be done
bool Defragment(const UsbDrive& d, std::stop_token st);

/* Clean-up: only leftovers that Windows and Macs make for themselves, and the drive's own Recycle Bin */
struct UsbJunk {
    std::vector<std::pair<std::wstring, uint64_t>> files, binned;  // binned: files deleted on a Mac
    uint64_t size = 0, binSize = 0, binFiles = 0;
};

UsbJunk FindUsbJunk(const std::wstring& root, std::stop_token st);
CleanResult CleanUsb(const std::wstring& root, const UsbJunk& j, bool bin, std::stop_token st);

/* Backup */
struct BackupResult {
    std::wstring folder;
    uint64_t files = 0, bytes = 0, failed = 0;
    std::vector<std::string> problems;  // the first few hundred
    std::string error;                  // why it couldn't start
    bool stopped = false;

    bool Whole() const { return error.empty() && !stopped && !failed; }
};

BackupResult BackupDrive(const UsbDrive& d, const std::wstring& to, bool check, std::stop_token st, Progress& p);

/* Formatting erases everything */
struct FormatPlan {
    UsbDrive drive;
    std::string format = "exFAT", label;
    bool full = false;  // writes over the whole drive, which can take hours
};

std::string FormatTrouble(const FormatPlan& p);                    // why it can't be done, or nothing
std::string FormatDrive(const FormatPlan& p, std::stop_token st);  // what went wrong, or nothing
