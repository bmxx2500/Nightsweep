#include "sysinfo.h"
#include "storage.h"
#include <dxgi.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <winioctl.h>
#include <algorithm>
#include <map>
#include <set>

static std::string Trim(std::string s) {
    auto a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    if (a == s.npos) return {};
    s = s.substr(a, b - a + 1);
    for (size_t i; (i = s.find("  ")) != s.npos;) s.erase(i, 1);
    return s;
}

static std::string Reg(const std::wstring& k, const wchar_t* n) {
    return Trim(U8(RegText(HKEY_LOCAL_MACHINE, k, n).value_or(L"")));
}

std::string Uptime() {
    auto m = GetTickCount64() / 60000, h = m / 60, d = h / 24;
    auto p = [](uint64_t n, const char* w) { return std::to_string(n) + " " + w + (n == 1 ? "" : "s"); };
    return d ? p(d, "day") + ", " + p(h % 24, "hour") : h ? p(h, "hour") + ", " + p(m % 60, "minute") : p(m, "minute");
}

bool RestartNeeded() {
    HKEY h;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                      L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\WindowsUpdate\\Auto Update\\RebootRequired", 0,
                      KEY_READ | KEY_WOW64_64KEY, &h))
        return false;
    RegCloseKey(h);
    return true;
}

static void Processor(InfoCard& c) {
    c.rows.push_back({"Model", Reg(L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString")});
    DWORD n = 0;
    GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &n);
    std::vector<BYTE> b(n);
    int cores = 0;
    if (n &&
        GetLogicalProcessorInformationEx(RelationProcessorCore, (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)b.data(), &n))
        for (DWORD i = 0; i < n; i += ((PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)(b.data() + i))->Size) cores++;
    c.rows.push_back({"Cores", std::to_string(cores) + " cores, " +
                                   std::to_string(GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)) + " threads"});
    if (auto m = RegDword(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"~MHz")) {
        char s[32];
        snprintf(s, sizeof s, "%.2f GHz", *m / 1000.0);
        c.rows.push_back({"Base speed", s});
    }
}

Hardware ReadHardware() {
    Hardware h;
    UINT n = GetSystemFirmwareTable('RSMB', 0, nullptr, 0);
    std::vector<BYTE> b(n);
    if (n < 8 || GetSystemFirmwareTable('RSMB', 0, b.data(), n) != n) return h;
    for (size_t i = 8; i + 4 <= n;) {
        BYTE t = b[i], len = b[i + 1];
        if (len < 4 || i + len > n) break;
        auto w = [&](size_t o) { return o + 2 <= len ? unsigned(b[i + o] | b[i + o + 1] << 8) : 0u; };
        if (t == 3 && len > 5) {  // the case
            int k = b[i + 5] & 0x7F;
            for (int x : {8, 9, 10, 11, 14, 30, 31, 32}) h.laptop |= k == x;
        }
        if (t == 17) {  // a memory slot
            h.slots++;
            if (w(0x0C)) {
                h.sticks++;
                if (len > 0x0E) h.sodimm |= b[i + 0x0E] == 0x0D;
                if (auto s = w(0x20) ? w(0x20) : w(0x15)) h.speed = h.speed ? std::min(h.speed, s) : s;
                if (len > 0x12) switch (b[i + 0x12]) {
                        case 0x18:
                            h.memoryType = "DDR3";
                            break;
                        case 0x1A:
                            h.memoryType = "DDR4";
                            break;
                        case 0x1E:
                            h.memoryType = "LPDDR4";
                            break;
                        case 0x22:
                            h.memoryType = "DDR5";
                            break;
                        case 0x23:
                            h.memoryType = "LPDDR5";
                            break;
                    }
            }
        }
        i += len;
        while (i + 1 < n && (b[i] || b[i + 1])) i++;
        i += 2;
    }
    return h;
}

static void Memory(InfoCard& c) {
    ULONGLONG kb = 0;
    GetPhysicallyInstalledSystemMemory(&kb);
    if (kb) c.rows.push_back({"Installed", Bytes(kb * 1024)});
    auto h = ReadHardware();
    if (!h.memoryType.empty() || h.speed)
        c.rows.push_back({"Type", Trim(h.memoryType + (h.speed ? " at " + std::to_string(h.speed) + " MT/s" : ""))});
    if (h.slots) c.rows.push_back({"Slots used", std::to_string(h.sticks) + " of " + std::to_string(h.slots)});
}

static void Graphics(InfoCard& c) {
    IDXGIFactory1* f = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&f)))) return;
    IDXGIAdapter1* a = nullptr;
    std::set<std::pair<UINT, UINT>> seen;
    for (UINT i = 0; f->EnumAdapters1(i, &a) == S_OK; i++) {
        DXGI_ADAPTER_DESC1 d;
        a->GetDesc1(&d);
        LARGE_INTEGER v{};
        if (!(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && seen.insert({d.VendorId, d.DeviceId}).second) {
            c.rows.push_back({"Model", Trim(U8(d.Description))});
            if (d.DedicatedVideoMemory > (256ull << 20))
                c.rows.push_back({"Own memory", Bytes(d.DedicatedVideoMemory)});
            if (SUCCEEDED(a->CheckInterfaceSupport(__uuidof(IDXGIDevice), &v)))
                c.rows.push_back(
                    {"Driver", std::to_string(HIWORD(v.HighPart)) + "." + std::to_string(LOWORD(v.HighPart)) + "." +
                                   std::to_string(HIWORD(v.LowPart)) + "." + std::to_string(LOWORD(v.LowPart))});
        }
        a->Release();
    }
    f->Release();
    DISPLAY_DEVICEW dd{sizeof dd};
    int k = 0;
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &dd, 0); i++) {
        DEVMODEW m{};
        m.dmSize = sizeof m;
        if ((dd.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) &&
            EnumDisplaySettingsW(dd.DeviceName, ENUM_CURRENT_SETTINGS, &m))
            c.rows.push_back({"Screen " + std::to_string(++k), std::to_string(m.dmPelsWidth) + " × " +
                                                                   std::to_string(m.dmPelsHeight) + " at " +
                                                                   std::to_string(m.dmDisplayFrequency) + " Hz"});
    }
}

static std::string DiskKind(wchar_t letter, std::string& model) {
    HANDLE h = CreateFileW((std::wstring(L"\\\\.\\") + letter + L":").c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    STORAGE_PROPERTY_QUERY q{StorageDeviceProperty, PropertyStandardQuery, {}};
    alignas(8) BYTE b[2048]{};
    DWORD n;
    std::string kind;
    bool nvme = false;
    if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, b, sizeof b - 1, &n, nullptr)) {
        auto* d = (STORAGE_DEVICE_DESCRIPTOR*)b;
        if (d->ProductIdOffset && d->ProductIdOffset < sizeof b) model = Trim((char*)b + d->ProductIdOffset);
        nvme = d->BusType == BusTypeNvme;
    }
    q.PropertyId = StorageDeviceSeekPenaltyProperty;
    DEVICE_SEEK_PENALTY_DESCRIPTOR s{};
    if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, &s, sizeof s, &n, nullptr))
        kind = s.IncursSeekPenalty ? "Hard drive" : nvme ? "NVMe SSD" : "SSD";
    CloseHandle(h);
    return kind;
}

bool WindowsOnHardDrive() {
    std::string model;
    auto w = Env(L"SystemDrive");
    return !w.empty() && DiskKind(w[0], model) == "Hard drive";
}

std::vector<InfoCard> SystemInfo() {
    std::vector<InfoCard> o;
    auto card = [&](const char* t, int col) -> InfoCard& {
        o.push_back({t, col, {}});
        return o.back();
    };
    const std::wstring nt = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
                       bios = L"HARDWARE\\DESCRIPTION\\System\\BIOS";
    {
        auto& c = card("Windows", 0);
        auto name = Reg(nt, L"ProductName"), build = Reg(nt, L"CurrentBuild");
        if (atoi(build.c_str()) >= 22000)
            if (auto p = name.find("Windows 10"); p != name.npos)
                name.replace(p, 10, "Windows 11");  // Windows 11 still calls itself 10 here
        c.rows.push_back({"Edition", name});
        c.rows.push_back({"Version", Reg(nt, L"DisplayVersion") + " (build " + build + "." +
                                         std::to_string(RegDword(HKEY_LOCAL_MACHINE, nt.c_str(), L"UBR").value_or(0)) +
                                         ")"});
        if (auto d = RegDword(HKEY_LOCAL_MACHINE, nt.c_str(), L"InstallDate"))
            c.rows.push_back(
                {"Installed", Count(DaysSince(*d * 10'000'000ull + 116'444'736'000'000'000ull)) + " days ago"});
        c.rows.push_back({"On for", Uptime()});
        if (auto s = RegDword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\SecureBoot\\State",
                              L"UEFISecureBootEnabled"))
            c.rows.push_back({"Secure Boot", *s ? "On" : "Off"});
    }
    Processor(card("Processor", 0));
    Memory(card("Memory", 0));
    Graphics(card("Graphics and screens", 1));
    {
        auto& c = card("Drives", 1);
        for (auto& d : Drives()) {
            std::string model, kind = DiskKind(d.root[0], model);
            c.rows.push_back({U8(d.root.substr(0, 2)) + " " + (kind.empty() ? "drive" : kind),
                              Bytes(d.free) + " free of " + Bytes(d.total)});
            if (!model.empty()) c.rows.push_back({"Model", model});
        }
    }
    {
        auto& c = card("This PC", 1);
        auto mk = Reg(bios, L"SystemManufacturer"), md = Reg(bios, L"SystemProductName");
        if (!md.empty()) c.rows.push_back({"Model", md.starts_with(mk) ? md : Trim(mk + " " + md)});
        auto bm = Reg(bios, L"BaseBoardManufacturer"), bp = Reg(bios, L"BaseBoardProduct");
        if (!bp.empty()) c.rows.push_back({"Motherboard", Trim(bm + " " + bp)});
        if (auto v = Reg(bios, L"BIOSVersion"); !v.empty())
            c.rows.push_back({"BIOS", v + " (" + Reg(bios, L"BIOSReleaseDate") + ")"});
        SYSTEM_POWER_STATUS p{};
        if (GetSystemPowerStatus(&p) && !(p.BatteryFlag & 128) && p.BatteryLifePercent <= 100)
            c.rows.push_back({"Battery", std::to_string(p.BatteryLifePercent) + "%" +
                                             (p.ACLineStatus == 1 ? ", plugged in" : ", not plugged in")});
    }
    for (auto& c : o) std::erase_if(c.rows, [](auto& r) { return r.second.empty(); });
    std::erase_if(o, [](auto& c) { return c.rows.empty(); });
    return o;
}

std::string InfoText(const std::vector<InfoCard>& c) {
    std::string s;
    for (auto& x : c) {
        s += x.title + "\r\n";
        for (auto& r : x.rows) s += "  " + r.first + ": " + r.second + "\r\n";
    }
    return s;
}

std::vector<Busy> TopMemory(size_t n) {
    std::map<std::wstring, Busy> m;
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (s == INVALID_HANDLE_VALUE) return {};
    PROCESSENTRY32W e{sizeof e};
    for (BOOL ok = Process32FirstW(s, &e); ok; ok = Process32NextW(s, &e))
        if (HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID)) {
            PROCESS_MEMORY_COUNTERS_EX2 c{};
            c.cb = sizeof c;
            PROCESS_MEMORY_COUNTERS b{};
            uint64_t v = GetProcessMemoryInfo(h, (PROCESS_MEMORY_COUNTERS*)&c, sizeof c) ? c.PrivateWorkingSetSize
                         : GetProcessMemoryInfo(h, &b, sizeof b)                         ? b.WorkingSetSize
                                                                                         : 0;
            CloseHandle(h);
            auto& x = m[Lower(e.szExeFile)];
            if (x.name.empty()) {
                x.name = U8(e.szExeFile);
                if (Lower(e.szExeFile).ends_with(L".exe")) x.name.resize(x.name.size() - 4);
            }
            x.memory += v;
            x.count++;
        }
    CloseHandle(s);
    std::vector<Busy> o;
    for (auto& [_, x] : m) o.push_back(x);
    std::sort(o.begin(), o.end(), [](auto& a, auto& b) { return a.memory > b.memory; });
    if (o.size() > n) o.resize(n);
    return o;
}
