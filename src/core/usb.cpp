#include "usb.h"
#include <initguid.h>
#include <cfgmgr32.h>
#include <powrprof.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wbemidl.h>
#include <winioctl.h>
#include <usbiodef.h>
#include <usbioctl.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <memory>
#include <set>
using Microsoft::WRL::ComPtr;

struct Handle {
    HANDLE h;

    ~Handle() {
        if (*this) CloseHandle(h);
    }

    explicit operator bool() const { return h && h != INVALID_HANDLE_VALUE; }
};

static std::wstring Long(const std::wstring& p) { return L"\\\\?\\" + p; }

static HANDLE OpenVolume(const std::wstring& root, DWORD access) {
    return CreateFileW((L"\\\\.\\" + root.substr(0, 2)).c_str(), access, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                       OPEN_EXISTING, 0, nullptr);
}

static bool DiskNumber(const std::wstring& root, DWORD* n) {
    Handle v{OpenVolume(root, 0)};
    STORAGE_DEVICE_NUMBER s{};
    DWORD got = 0;
    if (!v || !DeviceIoControl(v.h, IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0, &s, sizeof s, &got, nullptr) ||
        s.DeviceType != FILE_DEVICE_DISK)
        return false;
    *n = s.DeviceNumber;
    return true;
}

static std::string Trim(std::string s) {
    while (!s.empty() && (unsigned char)s.back() <= ' ') s.pop_back();
    while (!s.empty() && (unsigned char)s.front() <= ' ') s.erase(0, 1);
    return s;
}

std::string UsbDrive::Name() const {
    return (label.empty() ? "USB drive" : label) + " (" + U8(root.substr(0, 2)) + ")";
}

std::vector<UsbDrive> UsbDrives(bool pretend) {
    std::vector<UsbDrive> out;
    DWORD windows = MAXDWORD;
    wchar_t win[MAX_PATH]{};
    GetWindowsDirectoryW(win, MAX_PATH);
    if (!DiskNumber(win, &windows)) return out;  // without knowing which drive Windows is on, offer nothing
    for (DWORD all = GetLogicalDrives(), i = 0; i < 26; i++) {
        if (!(all >> i & 1)) continue;
        UsbDrive d;
        d.root = {wchar_t(L'A' + i), L':', L'\\'};
        auto type = GetDriveTypeW(d.root.c_str());
        if (type != DRIVE_REMOVABLE && type != DRIVE_FIXED) continue;
        if (!DiskNumber(d.root, &d.number) || d.number == windows) continue;
        Handle v{OpenVolume(d.root, 0)};
        DWORD got = 0;
        STORAGE_PROPERTY_QUERY q{StorageDeviceProperty, PropertyStandardQuery, {}};
        alignas(8) char b[4096]{};
        if (!DeviceIoControl(v.h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, b, sizeof b - 1, &got, nullptr)) continue;
        auto* s = (STORAGE_DEVICE_DESCRIPTOR*)b;
        d.pretend = s->BusType == BusTypeFileBackedVirtual;
        if (s->BusType != BusTypeUsb && !(pretend && d.pretend)) continue;
        if (!DeviceIoControl(v.h, IOCTL_STORAGE_CHECK_VERIFY2, nullptr, 0, nullptr, 0, &got, nullptr))
            continue;  // an empty card reader
        auto text = [&](DWORD at) { return at && at < sizeof b ? Trim(b + at) : std::string(); };
        d.model = Trim(text(s->VendorIdOffset) + " " + text(s->ProductIdOffset));
        d.serial = text(s->SerialNumberOffset);
        DEVICE_SEEK_PENALTY_DESCRIPTOR seek{};
        q.PropertyId = StorageDeviceSeekPenaltyProperty;
        if (s->RemovableMedia)
            d.media = UsbKind::Flash;
        else if (DeviceIoControl(v.h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, &seek, sizeof seek, &got, nullptr))
            d.media = seek.IncursSeekPenalty ? UsbKind::HardDisk : UsbKind::Ssd;
        DEVICE_TRIM_DESCRIPTOR trim{};
        q.PropertyId = StorageDeviceTrimProperty;
        d.trim = DeviceIoControl(v.h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, &trim, sizeof trim, &got, nullptr) &&
                 trim.TrimEnabled;
        alignas(8) char g[1024]{};
        if (DeviceIoControl(v.h, IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, nullptr, 0, g, sizeof g, &got, nullptr))
            d.disk = ((DISK_GEOMETRY_EX*)g)->DiskSize.QuadPart;
        wchar_t name[MAX_PATH]{}, fs[32]{}, vol[64]{};
        DWORD flags = 0;
        if (GetVolumeInformationW(d.root.c_str(), name, MAX_PATH, nullptr, nullptr, &flags, fs, 32)) {
            d.label = U8(name);
            d.format = U8(fs);
            d.locked = flags & FILE_READ_ONLY_VOLUME;
            ULARGE_INTEGER mine, total, free;
            if (GetDiskFreeSpaceExW(d.root.c_str(), &mine, &total, &free)) {
                d.total = total.QuadPart;
                d.free = free.QuadPart;
            }
        }
        if (GetVolumeNameForVolumeMountPointW(d.root.c_str(), vol, 64)) d.volume = vol;
        out.push_back(std::move(d));
    }
    return out;
}

bool SameDrive(const UsbDrive& a, const UsbDrive& b) {
    return !a.volume.empty() && a.root == b.root && a.volume == b.volume && a.number == b.number && a.disk == b.disk &&
           a.serial == b.serial && a.model == b.model && a.label == b.label && a.format == b.format &&
           a.total == b.total;
}

std::string InUse(const UsbDrive& d) {
    auto here = [&](const std::wstring& path) { return path.size() > 1 && towupper(path[0]) == d.root[0]; };
    wchar_t p[MAX_PATH]{};
    GetWindowsDirectoryW(p, MAX_PATH);
    if (here(p) ||
        GetFileAttributesW((d.root + L"Windows\\System32\\config\\SYSTEM").c_str()) != INVALID_FILE_ATTRIBUTES ||
        GetLastError() == ERROR_ACCESS_DENIED)
        return "Windows is installed on it.";
    std::wstring me(32768, 0);
    me.resize(GetModuleFileNameW(nullptr, me.data(), (DWORD)me.size()));
    if (here(me)) return "Nightsweep is running from it. Copy Nightsweep to your PC first.";
    if (GetFileAttributesW((d.root + L"pagefile.sys").c_str()) != INVALID_FILE_ATTRIBUTES)
        return "Windows is using it as extra memory.";
    for (auto* id : {&FOLDERID_Documents, &FOLDERID_Desktop, &FOLDERID_Pictures, &FOLDERID_Videos, &FOLDERID_Music,
                     &FOLDERID_Downloads, &FOLDERID_Profile, &FOLDERID_ProgramFiles, &FOLDERID_ProgramData})
        if (here(UserFolder(*id))) return "Windows keeps your own folders on it, such as Documents or Pictures.";
    return "";
}

/* Running Windows' tools. "stoppable" is only for ones that change nothing. The others always finish, even if
   Nightsweep closes first, so their output isn't sent here. */
static ToolResult RunTool(const std::wstring& exe, const std::wstring& args, bool stoppable, std::stop_token st) {
    ToolResult r;
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE read = nullptr, write = nullptr;
    if (!CreatePipe(&read, &write, &sa, 0)) return r;
    SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
    HANDLE none = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                              OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{sizeof si};
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = si.hStdError = stoppable ? write : none;
    si.hStdInput = none;  // so a tool that asks a question gives up instead of waiting for ever
    PROCESS_INFORMATION pi{};
    auto cmd = L"\"" + exe + L"\" " + args;
    r.ran =
        CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(write);
    CloseHandle(none);
    Handle in{read};
    if (!r.ran) return r;
    CloseHandle(pi.hThread);
    Handle process{pi.hProcess};
    for (bool done = false; !done;) {
        done = WaitForSingleObject(process.h, 100) == WAIT_OBJECT_0;
        for (DWORD n = 0; PeekNamedPipe(in.h, nullptr, 0, nullptr, &n, nullptr) && n;) {
            char b[4096];
            if (!ReadFile(in.h, b, std::min<DWORD>(n, sizeof b), &n, nullptr)) break;
            r.text.append(b, n);
            if (r.text.size() > 64 * 1024) r.text.erase(0, 32 * 1024);
        }
        if (!done && st.stop_requested()) {
            if (stoppable) TerminateProcess(process.h, 1);
            r.ran = false;
            return r;
        }
    }
    GetExitCodeProcess(process.h, &r.code);
    return r;
}

static std::wstring System(const wchar_t* tool) {
    wchar_t s[MAX_PATH]{};
    GetSystemDirectoryW(s, MAX_PATH);
    return std::wstring(s) + L"\\" + tool;
}

std::optional<UsbDrive> SameAgain(const UsbDrive& d) {
    for (auto& x : UsbDrives(d.pretend))
        if (SameDrive(x, d)) return x;
    return {};
}

static bool StillThere(const UsbDrive& d) { return SameAgain(d).has_value(); }

Scan ScanForThreats(const UsbDrive& d, std::stop_token st) {
    // Updates put newer copies of the scanner in dated folders
    std::wstring exe = Env(L"ProgramFiles") + L"\\Windows Defender\\MpCmdRun.exe", newest;
    auto folder = Env(L"ProgramData") + L"\\Microsoft\\Windows Defender\\Platform\\";
    WIN32_FIND_DATAW f;
    if (HANDLE h = FindFirstFileW((folder + L"4.*").c_str(), &f); h != INVALID_HANDLE_VALUE) {
        FILETIME best{};
        do {
            auto x = folder + f.cFileName + L"\\MpCmdRun.exe";
            if (CompareFileTime(&f.ftCreationTime, &best) > 0 &&
                GetFileAttributesW(x.c_str()) != INVALID_FILE_ATTRIBUTES) {
                best = f.ftCreationTime;
                newest = x;
            }
        } while (FindNextFileW(h, &f));
        FindClose(h);
    }
    if (!newest.empty()) exe = newest;
    auto r = RunTool(exe, L"-Scan -ScanType 3 -File " + d.root, true, st);
    if (st.stop_requested()) return Scan::Stopped;
    if (!r.ran || !StillThere(d)) return Scan::Failed;
    if (!r.code) return Scan::Clean;
    return r.code == 2 && r.text.find("0x8") == r.text.npos ? Scan::Problems : Scan::Failed;
}

Scan ScanForErrors(const UsbDrive& d, std::stop_token st) {
    auto r = RunTool(System(L"chkdsk.exe"), d.root.substr(0, 2), true, st);
    if (st.stop_requested()) return Scan::Stopped;
    if (!r.ran || !IsAdmin() || !StillThere(d)) return Scan::Failed;
    return r.code == 0 || r.code == 2 ? Scan::Clean : Scan::Problems;  // 2: only tidying was left undone
}

bool RepairErrors(const UsbDrive& d, std::stop_token st) {
    if (!IsAdmin() || !StillThere(d)) return false;
    auto r = RunTool(System(L"chkdsk.exe"), d.root.substr(0, 2) + L" /f /x", false, st);
    return r.ran && r.code <= 1;
}

std::string WhyNoDefrag(const UsbDrive& d) {
    if (d.format.empty()) return "Windows can't read this drive.";
    if (d.locked) return "The drive is write protected.";
    if ((d.media == UsbKind::Flash || d.media == UsbKind::Ssd) && !d.trim)
        return "Flash drives are just as fast without it, and it wears them out.";
    if (d.format != "NTFS" && d.format != "FAT32" && d.format != "ReFS")
        return "Windows can't defragment " + d.format + " drives.";
    return "";
}

bool Defragment(
    const UsbDrive& d,
    std::stop_token st) {  // Windows picks what suits the drive: defragmenting, or tidying a solid state one
    if (!IsAdmin() || !WhyNoDefrag(d).empty() || !StillThere(d)) return false;
    auto r = RunTool(System(L"defrag.exe"), d.root.substr(0, 2) + L" /O", false, st);
    return r.ran && !r.code;
}

/* Health */

// Values from Windows' storage service for one device. Missing ones are left out.
static std::vector<std::pair<std::wstring, long long>> StorageFacts(const wchar_t* kind, DWORD number,
                                                                    std::initializer_list<const wchar_t*> want) {
    std::vector<std::pair<std::wstring, long long>> out;
    ComPtr<IWbemLocator> l;
    ComPtr<IWbemServices> s;
    ComPtr<IEnumWbemClassObject> e;
    auto text = [](const std::wstring& t) {
        return std::unique_ptr<OLECHAR, decltype(&SysFreeString)>(SysAllocString(t.c_str()), SysFreeString);
    };
    if (FAILED(CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&l))) ||
        FAILED(l->ConnectServer(text(L"ROOT\\Microsoft\\Windows\\Storage").get(), nullptr, nullptr, nullptr,
                                WBEM_FLAG_CONNECT_USE_MAX_WAIT, nullptr, nullptr, &s)) ||
        FAILED(CoSetProxyBlanket(s.Get(), RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL,
                                 RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE)) ||
        FAILED(s->ExecQuery(
            text(L"WQL").get(),
            text(std::wstring(L"SELECT * FROM ") + kind + L" WHERE DeviceId='" + std::to_wstring(number) + L"'").get(),
            WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &e)))
        return out;
    ComPtr<IWbemClassObject> o;
    ULONG n = 0;
    if (e->Next(15'000, 1, &o, &n) != WBEM_S_NO_ERROR || !n) return out;
    for (auto* w : want) {
        VARIANT v;
        VariantInit(&v);
        if (SUCCEEDED(o->Get(w, 0, &v, nullptr, nullptr)) && v.vt != VT_NULL && v.vt != VT_EMPTY &&
            SUCCEEDED(VariantChangeType(&v, &v, 0, VT_I8)))
            out.push_back({w, v.llVal});
        VariantClear(&v);
    }
    return out;
}

// Finds files without following links. False when a folder couldn't be opened.
static bool Look(const std::wstring& dir, std::stop_token st,
                 const std::function<bool(const std::wstring&, const WIN32_FIND_DATAW&)>& f,
                 std::vector<std::string>* problems, bool* go) {
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileExW(Long(dir + L"*").c_str(), FindExInfoBasic, &d, FindExSearchNameMatch, nullptr,
                                FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) {
        if (GetLastError() == ERROR_FILE_NOT_FOUND) return true;
        if (problems) problems->push_back(U8(dir));
        return false;
    }
    std::vector<std::wstring> inside;
    do {
        std::wstring n = d.cFileName;
        if (n == L"." || n == L"..") continue;
        bool folder = d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;
        if (*go) *go = f(dir + n, d);
        if (!*go) break;
        if (folder && !(d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
            !(dir.size() == 3 &&
              (!_wcsicmp(n.c_str(), L"System Volume Information") || !_wcsicmp(n.c_str(), L"$RECYCLE.BIN"))))
            inside.push_back(dir + n + L"\\");
    } while (!st.stop_requested() && FindNextFileW(h, &d));
    bool whole = st.stop_requested() || !*go || GetLastError() == ERROR_NO_MORE_FILES;
    if (!whole && problems) problems->push_back(U8(dir));
    FindClose(h);
    for (auto& i : inside)
        if (*go && !st.stop_requested()) whole &= Look(i, st, f, problems, go);
    return whole;
}

ReadTest TestReading(const std::wstring& root, std::stop_token st, double limit) {
    ReadTest t;
    std::vector<std::wstring> files;
    bool go = true;
    auto began = GetTickCount64();
    Look(
        root, st,
        [&](const std::wstring& p, const WIN32_FIND_DATAW& d) {
            if (!(d.dwFileAttributes &
                  (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE)) &&
                (d.nFileSizeHigh || d.nFileSizeLow > 64 * 1024))
                files.push_back(p);
            return files.size() < 20'000 && GetTickCount64() - began < limit * 500;
        },
        nullptr, &go);
    constexpr DWORD kPiece = 1 << 20;
    auto* b = VirtualAlloc(nullptr, kPiece, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);  // lined up, as Windows needs
    LARGE_INTEGER f, a, z;
    QueryPerformanceFrequency(&f);
    size_t step = std::max<size_t>(1, files.size() / 80);
    for (size_t i = 0; b && i < files.size() && t.seconds < limit && !st.stop_requested(); i += step) {
        Handle h{CreateFileW(Long(files[i]).c_str(), GENERIC_READ,
                             FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                             FILE_FLAG_NO_BUFFERING | FILE_FLAG_SEQUENTIAL_SCAN, nullptr)};
        if (!h) {
            auto e = GetLastError();  // in use or private isn't the drive's fault
            t.failed += e == ERROR_CRC || e == ERROR_IO_DEVICE || e == ERROR_FILE_CORRUPT || e == ERROR_DISK_CORRUPT;
            continue;
        }
        t.files++;
        for (int k = 0; k < 16 && t.seconds < limit; k++) {
            DWORD n = 0;
            QueryPerformanceCounter(&a);
            bool ok = ReadFile(h.h, b, kPiece, &n, nullptr);
            QueryPerformanceCounter(&z);
            if (!ok) {
                t.failed += GetLastError() != ERROR_HANDLE_EOF;
                break;
            }
            t.seconds += double(z.QuadPart - a.QuadPart) / f.QuadPart;
            t.bytes += n;
            if (n < kPiece) break;
        }
    }
    if (b) VirtualFree(b, 0, MEM_RELEASE);
    return t;
}

UsbHealth CheckHealth(const UsbDrive& d, std::stop_token st) {
    UsbHealth h;
    HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    auto worse = [&](decltype(h.verdict) v, const char* why) {
        if (v <= h.verdict) return;
        h.verdict = v;
        h.summary = why;
    };
    for (auto& [k, v] : StorageFacts(L"MSFT_PhysicalDisk", d.number, {L"HealthStatus"})) {
        h.facts.push_back({"Windows' own check", v == 0   ? "Healthy"
                                                 : v == 1 ? "Warning"
                                                 : v == 2 ? "Failing"
                                                          : "Doesn't say"});
        if (v == 0) worse(UsbHealth::Good, "No problems found.");
        if (v == 1) worse(UsbHealth::Watch, "Windows sees early signs of trouble. Back it up soon.");
        if (v == 2) worse(UsbHealth::Bad, "Windows says this drive is failing. Back it up now and stop relying on it.");
    }
    for (auto& [k, v] : StorageFacts(
             L"MSFT_StorageReliabilityCounter", d.number,
             {L"Temperature", L"Wear", L"PowerOnHours", L"ReadErrorsUncorrected", L"WriteErrorsUncorrected"})) {
        if (k == L"Temperature" && v > 0 && v < 120) {
            h.facts.push_back({"Temperature", std::to_string(v) + " \xC2\xB0"
                                                                  "C"});
            if (v >= 60) worse(UsbHealth::Watch, "It's running hot. Give it some air.");
        }
        if (k == L"Wear" && v > 0 && v <= 100) {
            h.facts.push_back({"Life used", std::to_string(v) + "%"});
            if (v >= 90) worse(UsbHealth::Watch, "It's close to worn out. Back it up and plan to replace it.");
        }
        if (k == L"PowerOnHours" && v > 0) h.facts.push_back({"Switched on for", Count(v) + " hours"});
        if (k.ends_with(L"ErrorsUncorrected")) {
            if (v > 0) h.facts.push_back({k[0] == L'R' ? "Failed reads" : "Failed writes", Count(v)});
            if (v > 0) worse(UsbHealth::Watch, "It has lost data before. Back it up soon.");
        }
    }
    if (Handle v{OpenVolume(d.root, GENERIC_READ)}; v) {
        ULONG dirty = 0;
        DWORD n = 0;
        if (DeviceIoControl(v.h, FSCTL_IS_VOLUME_DIRTY, nullptr, 0, &dirty, sizeof dirty, &n, nullptr)) {
            bool bad = dirty & VOLUME_IS_DIRTY;
            h.facts.push_back({"File system", bad ? "Needs repair" : "Fine"});
            if (bad) worse(UsbHealth::Watch, "It wasn't unplugged safely, or has errors. Run Check for errors.");
        }
    }
    if (!d.format.empty()) {
        auto t = TestReading(d.root, st);
        if (t.bytes > (4 << 20) && t.seconds > 0)
            h.facts.push_back({"Speed with mixed files", std::to_string(int(t.bytes / t.seconds / 1e6)) + " MB/s"});
        if (t.files || t.failed)
            h.facts.push_back({"Read test", t.failed
                                                ? Count(t.failed) + " of " + Count(t.files + t.failed) + " files failed"
                                                : Count(t.files) + " files read without a problem"});
        if (t.failed) worse(UsbHealth::Bad, "Some files couldn't be read. Back up what you can now.");
        if (!t.failed && t.files) worse(UsbHealth::Good, "No problems found.");
    } else
        worse(UsbHealth::Watch,
              "Windows can't open it. It may be locked with BitLocker, damaged, or set up for another device.");
    if (h.summary.empty()) h.summary = "This drive doesn't share enough to say.";
    if (st.stop_requested()) h.summary = "The check was stopped before it finished.", h.verdict = UsbHealth::Unknown;
    h.when = NowTicks();
    if (SUCCEEDED(co)) CoUninitialize();
    return h;
}

/* Speed */

UsbLink Connection(const UsbDrive& d) {
    UsbLink link;
    GUID disks = GUID_DEVINTERFACE_DISK, hubs = GUID_DEVINTERFACE_USB_HUB;
    ULONG len = 0;
    if (CM_Get_Device_Interface_List_SizeW(&len, &disks, nullptr, CM_GET_DEVICE_INTERFACE_LIST_PRESENT) || !len)
        return link;
    std::wstring all(len, 0);
    if (CM_Get_Device_Interface_ListW(&disks, nullptr, all.data(), len, CM_GET_DEVICE_INTERFACE_LIST_PRESENT))
        return link;
    for (auto* p = all.c_str(); *p; p += wcslen(p) + 1) {
        STORAGE_DEVICE_NUMBER n{};
        DWORD got = 0;
        Handle disk{CreateFileW(p, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr)};
        if (!disk ||
            !DeviceIoControl(disk.h, IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0, &n, sizeof n, &got, nullptr) ||
            n.DeviceNumber != d.number)
            continue;
        static constexpr DEVPROPKEY kInstance{
            {0x78c34fc8, 0x104a, 0x4aca, {0x9e, 0xa4, 0x52, 0x4d, 0x52, 0x99, 0x6e, 0x57}}, 256};
        wchar_t id[MAX_DEVICE_ID_LEN]{};
        DEVPROPTYPE type;
        ULONG size = sizeof id;
        DEVINST dev, up;
        if (CM_Get_Device_Interface_PropertyW(p, &kInstance, &type, (BYTE*)id, &size, 0) ||
            CM_Locate_DevNodeW(&dev, id, 0))
            continue;
        for (; !CM_Get_Parent(&up, dev, 0); dev = up) {  // up from the disk to the hub it's plugged into
            wchar_t hub[1024]{};
            if (CM_Get_Device_IDW(up, id, MAX_DEVICE_ID_LEN, 0) ||
                CM_Get_Device_Interface_ListW(&hubs, id, hub, 1024, CM_GET_DEVICE_INTERFACE_LIST_PRESENT) || !hub[0])
                continue;
            DWORD port = 0;
            size = sizeof port;
            Handle h{CreateFileW(hub, GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr)};
            if (!h || CM_Get_DevNode_Registry_PropertyW(dev, CM_DRP_ADDRESS, nullptr, &port, &size, 0)) return link;
            alignas(8) char b[sizeof(USB_NODE_CONNECTION_INFORMATION_EX) + 30 * sizeof(USB_PIPE_INFO)]{};
            auto* i = (USB_NODE_CONNECTION_INFORMATION_EX*)b;
            i->ConnectionIndex = port;
            if (DeviceIoControl(h.h, IOCTL_USB_GET_NODE_CONNECTION_INFORMATION_EX, b, sizeof b, b, sizeof b, &got,
                                nullptr))
                link.now = i->Speed == UsbHighSpeed    ? UsbLink::Usb2
                           : i->Speed == UsbSuperSpeed ? UsbLink::Usb3
                                                       : UsbLink::Usb1;
            USB_NODE_CONNECTION_INFORMATION_EX_V2 v{};
            v.ConnectionIndex = port;
            v.Length = sizeof v;
            v.SupportedUsbProtocols.Usb300 = 1;
            if (DeviceIoControl(h.h, IOCTL_USB_GET_NODE_CONNECTION_INFORMATION_EX_V2, &v, sizeof v, &v, sizeof v, &got,
                                nullptr)) {
                auto f = v.Flags;
                if (f.DeviceIsOperatingAtSuperSpeedOrHigher) link.now = UsbLink::Usb3;
                if (f.DeviceIsOperatingAtSuperSpeedPlusOrHigher) link.now = UsbLink::Usb3Plus;
                link.faster = f.DeviceIsSuperSpeedCapableOrHigher && !f.DeviceIsOperatingAtSuperSpeedOrHigher;
            }
            // A USB 3 socket is two ports to Windows, a slow one and a fast one, and each knows its partner
            alignas(8) char q[sizeof(USB_PORT_CONNECTOR_PROPERTIES) + 512]{};
            auto* c = (USB_PORT_CONNECTOR_PROPERTIES*)q;
            c->ConnectionIndex = port;
            link.fastPort = DeviceIoControl(h.h, IOCTL_USB_GET_PORT_CONNECTOR_PROPERTIES, q, sizeof q, q, sizeof q,
                                            &got, nullptr) &&
                            c->CompanionPortNumber;
            return link;
        }
    }
    return link;
}

SpeedTest TestSpeed(const std::wstring& root, std::stop_token st, uint64_t size, double limit) {
    SpeedTest t;
    constexpr DWORD kPiece = 4 << 20;
    ULARGE_INTEGER mine{};
    if (!GetDiskFreeSpaceExW(root.c_str(), &mine, nullptr, nullptr) || mine.QuadPart < size * 2)
        return t.error = "There isn't enough free space on it for a speed test.", t;
    auto path = root + L"nightsweep speed test " + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    // Windows deletes the file as soon as it's closed, even if Nightsweep crashes
    Handle f{CreateFileW(Long(path).c_str(), GENERIC_READ | GENERIC_WRITE | DELETE, 0, nullptr, CREATE_NEW,
                         FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE | FILE_FLAG_NO_BUFFERING, nullptr)};
    if (!f) return t.error = "Windows wouldn't let the test write to it.", t;
    std::unique_ptr<void, void (*)(void*)> b{VirtualAlloc(nullptr, kPiece, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE),
                                             [](void* p) { VirtualFree(p, 0, MEM_RELEASE); }};
    if (!b) return t.error = "There isn't enough free memory for the test.", t;
    auto* v = (uint32_t*)b.get();  // varied, because some drives cheat with files full of zeros
    for (uint32_t i = 0, x = 2463534242; i < kPiece / 4; i++) x ^= x << 13, x ^= x >> 17, x ^= x << 5, v[i] = x;
    LARGE_INTEGER hz, a, z;
    QueryPerformanceFrequency(&hz);
    uint64_t wrote = 0;
    for (int pass = 0; pass < 2; pass++) {
        uint64_t done = 0, want = pass ? wrote : size;
        double spent = 0;
        SetFilePointerEx(f.h, {}, nullptr, FILE_BEGIN);
        QueryPerformanceCounter(&a);
        while (done < want && spent < limit) {
            DWORD n = 0;
            if (st.stop_requested()) return t.error = "The test was stopped.", t;
            if (!(pass ? ReadFile(f.h, v, kPiece, &n, nullptr) : WriteFile(f.h, v, kPiece, &n, nullptr)) || !n)
                return t.error = pass ? "The drive failed while reading." : "The drive failed while writing.", t;
            done += n;
            QueryPerformanceCounter(&z);
            spent = double(z.QuadPart - a.QuadPart) / hz.QuadPart;
        }
        if (!pass) {
            FlushFileBuffers(f.h);
            wrote = done;
        }
        QueryPerformanceCounter(&z);
        spent = double(z.QuadPart - a.QuadPart) / hz.QuadPart;
        (pass ? t.read : t.write) = done / 1e6 / std::max(spent, 1e-6);
    }
    return t;
}

std::optional<bool> FastWrites(const UsbDrive& d) {
    Handle v{OpenVolume(d.root, 0)};
    STORAGE_HOTPLUG_INFO i{sizeof i};
    DWORD n = 0;
    if (!v || !DeviceIoControl(v.h, IOCTL_STORAGE_GET_HOTPLUG_INFO, nullptr, 0, &i, sizeof i, &n, nullptr)) return {};
    return !i.DeviceHotplug;
}

bool SetFastWrites(const UsbDrive& d, bool on) {
    if (!IsAdmin() || !StillThere(d)) return false;
    Handle v{CreateFileW((L"\\\\.\\PhysicalDrive" + std::to_wstring(d.number)).c_str(), GENERIC_READ | GENERIC_WRITE,
                         FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr)};
    STORAGE_HOTPLUG_INFO i{sizeof i};
    DWORD n = 0;
    if (!v || !DeviceIoControl(v.h, IOCTL_STORAGE_GET_HOTPLUG_INFO, nullptr, 0, &i, sizeof i, &n, nullptr))
        return false;
    i.DeviceHotplug = !on;
    i.WriteCacheEnableOverride = FALSE;  // the riskier setting that ignores the drive's own safety checks stays off
    return DeviceIoControl(v.h, IOCTL_STORAGE_SET_HOTPLUG_INFO, &i, sizeof i, nullptr, 0, &n, nullptr);
}

std::vector<Tweak> UsbTweaks() {
    static constexpr GUID kUsb{0x2a737441, 0x1930, 0x4402, {0x8d, 0x77, 0xb2, 0xbe, 0xbb, 0xa3, 0x08, 0xa3}},
        kSleep{0x48e6b7a6, 0x50f5, 0x4782, {0xa5, 0xd4, 0x53, 0xbb, 0x8f, 0x07, 0xe2, 0x26}};
    auto plan = [] {
        GUID *g = nullptr, r{};
        if (!PowerGetActiveScheme(nullptr, &g) && g) r = *g;
        LocalFree(g);
        return r;
    };
    std::vector<Tweak> t;
    t.push_back(
        {"usbsleep", "Keep USB ports awake",
         "Stops Windows putting ports to sleep while plugged in, so drives don't pause to wake up.", false, false,
         [plan] {
             auto g = plan();
             DWORD v = 1;
             return !PowerReadACValueIndex(nullptr, &g, &kUsb, &kSleep, &v) && !v;
         },
         [plan](bool on) {
             auto g = plan();
             return !PowerWriteACValueIndex(nullptr, &g, &kUsb, &kSleep, !on) && !PowerSetActiveScheme(nullptr, &g);
         }});
    for (auto& x : t) x.on = x.get();
    return t;
}

/* Clean-up */

UsbJunk FindUsbJunk(const std::wstring& root, std::stop_token st) {
    UsbJunk j;
    bool go = true;
    Look(
        root, st,
        [&](const std::wstring& path, const WIN32_FIND_DATAW& d) {
            if (d.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) return true;
            auto name = Lower(d.cFileName);
            auto low = Lower(path.substr(root.size()));
            uint64_t size = uint64_t(d.nFileSizeHigh) << 32 | d.nFileSizeLow;
            bool mac = false;
            for (auto* x : {L".spotlight-v100\\", L".fseventsd\\", L".temporaryitems\\"}) mac |= low.starts_with(x);
            if (low.starts_with(L".trashes\\")) {
                j.binned.push_back({path, size});
                return true;
            }
            // A Mac's "._" files sit beside the real one, and only hold its icon and colour label
            if (!mac && name.starts_with(L"._") && size <= 128 * 1024) {
                auto cut = path.rfind(L'\\') + 1;
                mac = GetFileAttributesW(Long(path.substr(0, cut) + path.substr(cut + 2)).c_str()) !=
                      INVALID_FILE_ATTRIBUTES;
            }
            if (mac || name == L"thumbs.db" || name == L"ehthumbs.db" || name == L".ds_store") {
                j.files.push_back({path, size});
                j.size += size;
            }
            return true;
        },
        nullptr, &go);
    SHQUERYRBINFO i{sizeof i};
    if (root.size() == 3 && SUCCEEDED(SHQueryRecycleBinW(root.c_str(), &i))) {
        j.binSize = i.i64Size;
        j.binFiles = i.i64NumItems;
    }
    for (auto& b : j.binned) j.binSize += b.second, j.binFiles++;
    return j;
}

CleanResult CleanUsb(const std::wstring& root, const UsbJunk& j, bool bin, std::stop_token st) {
    CleanResult r;
    auto list = j.files;
    if (bin) list.insert(list.end(), j.binned.begin(), j.binned.end());
    for (auto& [path, size] : list) {
        if (st.stop_requested()) break;
        if (root.size() < 3 || !root.ends_with(L'\\') || !path.starts_with(root) || path.find(L"\\..") != path.npos)
            continue;
        auto p = Long(path);
        auto a = GetFileAttributesW(p.c_str());
        if (a == INVALID_FILE_ATTRIBUTES || a & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        if (a & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(p.c_str(), a & ~FILE_ATTRIBUTE_READONLY);
        if (DeleteFileW(p.c_str())) {
            r.freed += size;
            r.deleted++;
            if (r.paths.size() < 300) r.paths.push_back(U8(path));
        } else {
            r.skipped++;
            if (a & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(p.c_str(), a);
        }
    }
    uint64_t rest = j.binFiles - j.binned.size(), restSize = j.binSize;
    for (auto& b : j.binned) restSize -= b.second;
    if (bin && rest && root.size() == 3 && !st.stop_requested()) {
        if (SUCCEEDED(
                SHEmptyRecycleBinW(nullptr, root.c_str(), SHERB_NOCONFIRMATION | SHERB_NOPROGRESSUI | SHERB_NOSOUND)))
            r.freed += restSize, r.deleted += rest;
        else
            r.skipped += rest;
    }
    return r;
}

/* Backup */

static bool Same(const std::wstring& a, const std::wstring& b, std::stop_token st) {
    auto open = [](const std::wstring& p) {
        return CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN,
                           nullptr);
    };
    Handle x{open(a)}, y{open(b)};
    if (!x || !y) return false;
    std::vector<char> p(1 << 20), q(1 << 20);
    for (;;) {
        DWORD n = 0, m = 0;
        if (st.stop_requested() || !ReadFile(x.h, p.data(), (DWORD)p.size(), &n, nullptr) ||
            !ReadFile(y.h, q.data(), (DWORD)q.size(), &m, nullptr) || n != m || memcmp(p.data(), q.data(), n))
            return false;
        if (!n) return true;
    }
}

BackupResult BackupDrive(const UsbDrive& d, const std::wstring& place, bool check, std::stop_token st, Progress& p) {
    BackupResult r;
    auto to = place;
    while (to.size() > 3 && to.back() == L'\\') to.pop_back();
    if (to.size() < 3) return r.error = "Choose a folder first.", r;
    if (Lower(to).starts_with(Lower(d.root)))
        return r.error = "That folder is on the same drive. Choose one on your PC.", r;
    ULARGE_INTEGER mine{};
    if (!GetDiskFreeSpaceExW(to.c_str(), &mine, nullptr, nullptr)) return r.error = "That folder can't be opened.", r;
    uint64_t need = d.total - d.free;
    if (mine.QuadPart < need + need / 50 + (100 << 20))
        return r.error =
                   "There isn't enough space there. It needs " + Bytes(need) + " and has " + Bytes(mine.QuadPart) + ".",
               r;
    std::wstring name;
    for (wchar_t c : W(d.label.empty() ? "USB drive" : d.label))
        if (c >= 32 && !wcschr(L"<>:\"/\\|?*", c)) name += c;
    while (!name.empty() && (name.back() == L'.' || name.back() == L' ')) name.pop_back();
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t when[40];
    swprintf_s(when, L" backup %04d-%02d-%02d %02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    r.folder = to + (to.back() == L'\\' ? L"" : L"\\") + (name.empty() ? L"USB drive" : name) + when;
    if (!CreateDirectoryW(Long(r.folder).c_str(), nullptr)) return r.error = "A folder couldn't be made there.", r;
    auto fail = [&](const std::string& what) {
        r.failed++;
        if (r.problems.size() < 300) r.problems.push_back(what);
    };
    bool go = true;
    std::vector<std::string> shut;
    Look(
        d.root, st,
        [&](const std::wstring& path, const WIN32_FIND_DATAW& f) {
            auto rest = path.substr(d.root.size());
            auto out = r.folder + L"\\" + rest;
            if (!_wcsicmp(rest.c_str(), L"System Volume Information") || !_wcsicmp(rest.c_str(), L"$RECYCLE.BIN"))
                return true;
            if (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
                fail(U8(path) + " (a link, so what it points to isn't included)");
                return true;
            }
            if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (!CreateDirectoryW(Long(out).c_str(), nullptr)) fail(U8(path));
                return true;
            }
            struct Step {
                Progress* p;
                std::stop_token st;
                uint64_t had = 0;
            } step{&p, st};
            BOOL cancel = FALSE;
            bool ok = CopyFileExW(
                Long(path).c_str(), Long(out).c_str(),
                [](LARGE_INTEGER, LARGE_INTEGER done, LARGE_INTEGER, LARGE_INTEGER, DWORD, DWORD, HANDLE, HANDLE,
                   LPVOID x) -> DWORD {
                    auto* s = (Step*)x;
                    s->p->bytes += done.QuadPart - s->had;
                    s->had = done.QuadPart;
                    return s->st.stop_requested() ? PROGRESS_CANCEL : PROGRESS_CONTINUE;
                },
                &step, &cancel, COPY_FILE_FAIL_IF_EXISTS);
            if (ok && check) ok = Same(Long(path), Long(out), st);
            if (st.stop_requested()) {
                DeleteFileW(Long(out).c_str());  // never leave half a file, or one that wasn't checked
                return false;
            }
            p.files++;
            if (ok) {
                r.files++;
                r.bytes += uint64_t(f.nFileSizeHigh) << 32 | f.nFileSizeLow;
            } else
                fail(U8(path));
            return true;
        },
        &shut, &go);
    for (auto& s : shut) fail(s + " (couldn't be opened)");
    r.stopped = st.stop_requested();
    return r;
}

/* Formatting */

std::string FormatTrouble(const FormatPlan& p) {
    auto& d = p.drive;
    if (d.volume.empty()) return "Windows doesn't recognise this drive well enough to format it safely.";
    if (d.locked) return "The drive is write protected. Look for a small switch on its side.";
    if (auto why = InUse(d); !why.empty()) return "This drive can't be formatted. " + why;
    if (p.format != "exFAT" && p.format != "NTFS" && p.format != "FAT32") return "Choose a format.";
    if (p.format == "FAT32" && std::max(d.total, d.format.empty() ? d.disk : d.total) > 32ull << 30)
        return "FAT32 only works for drives up to 32 GB here. Choose exFAT instead.";
    if (p.label.size() > (p.format == "NTFS" ? 32u : 11u))
        return p.format == "NTFS" ? "The name can be up to 32 letters."
                                  : "The name can be up to 11 letters with " + p.format + ".";
    for (char c : p.label)
        if (!isalnum((unsigned char)c) && c != ' ' && c != '-' && c != '_')
            return "Use only letters, numbers, spaces and dashes in the name.";
    if (!IsAdmin()) return "Formatting needs administrator access.";
    return "";
}

std::string FormatDrive(const FormatPlan& p, std::stop_token st) {
    if (auto why = FormatTrouble(p); !why.empty()) return why;
    // Make sure it's still the very same drive, in case it was swapped while the question was on screen
    if (!StillThere(p.drive)) return "The drive has changed or been unplugged, so nothing was formatted.";
    // By its permanent name, not its letter, which Windows could give to another drive
    auto volume = p.drive.volume;
    if (volume.ends_with(L'\\')) volume.pop_back();
    auto r = RunTool(System(L"format.com"),
                     volume + L" /FS:" + W(p.format) + L" /V:\"\"" + (p.full ? L"" : L" /Q") + L" /X /Y", false, st);
    wchar_t fs[32]{};
    bool ok = r.ran && !r.code &&
              GetVolumeInformationW(p.drive.root.c_str(), nullptr, 0, nullptr, nullptr, nullptr, fs, 32) &&
              !_stricmp(U8(fs).c_str(), p.format.c_str());
    // Named afterwards: the format tool keeps the quotes a name with a space needs
    auto name = Trim(p.label);
    if (ok && !name.empty() && !SetVolumeLabelW(p.drive.root.c_str(), W(name).c_str()))
        return "It was formatted, but Windows didn't accept the name.";
    return ok ? "" : "Windows couldn't format it. Close anything using the drive and try again.";
}
