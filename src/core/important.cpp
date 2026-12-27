#include "important.h"
#include <shlwapi.h>
#include <algorithm>

using Names = std::initializer_list<const wchar_t*>;

static bool Is(const std::wstring& s, Names n) {
    return std::any_of(n.begin(), n.end(), [&](auto x) { return s == x; });
}

static bool Has(const std::wstring& s, Names n) {
    return std::any_of(n.begin(), n.end(), [&](auto x) { return s.find(x) != s.npos; });
}

// "Steam" for C:\Program Files (x86)\Steam\steam.exe
static std::string FolderIn(const std::wstring& path, const std::wstring& root) {
    auto rest = path.substr(root.size() + 1);
    auto cut = rest.find(L'\\');
    return cut == rest.npos ? std::string() : U8(rest.substr(0, cut));
}

static std::string WindowsReason(const std::wstring& p, const std::wstring& ext) {
    if (Has(p, {L"\\system32\\config\\"}))
        return "It holds Windows' settings, accounts and installed programs. Windows won't start without it.";
    if (ext == L".sys" || Has(p, {L"\\drivers\\", L"\\driverstore\\"}))
        return "It's a driver, which lets Windows use your hardware. Without it, a device could stop working or "
               "Windows "
               "might not start.";
    if (Has(p, {L"\\boot\\"})) return "Windows uses it to start your PC. Without it, your PC may not turn on properly.";
    if (Has(p, {L"\\winsxs\\", L"\\servicing\\"}))
        return "Windows uses it to install updates and repair itself. Deleting it can break both.";
    if (Has(p, {L"\\installer\\"})) return "Windows needs it to update, repair or uninstall one of your programs.";
    if (Has(p, {L"\\fonts\\"}))
        return "It's a font. Windows and your apps may show missing or strange text without it.";
    return "It's part of Windows. Windows or your apps could stop working, and your PC might not start.";
}

bool InOneDrive(const std::wstring& path) {
    for (auto e : {L"OneDrive", L"OneDriveConsumer", L"OneDriveCommercial"})
        if (auto r = Env(e); !r.empty() && Inside(path, r)) return true;
    return false;
}

std::optional<std::string> WhyImportant(const std::wstring& path, bool look) {
    const auto p = Lower(path);
    const std::wstring name = PathFindFileNameW(p.c_str()), ext = PathFindExtensionW(name.c_str());

    // Windows itself
    if (Is(name, {L"bootmgr", L"bootnxt", L"ntldr", L"bcd"}) || Has(p, {L"\\efi\\"}))
        return "Your PC uses it to start Windows. Without it, your PC may not turn on properly.";
    if (Is(name, {L"pagefile.sys", L"swapfile.sys"}))
        return "Windows uses it as extra memory. Your PC could crash or slow down without it.";
    if (name == L"hiberfil.sys")
        return "Windows saves your open work here when it hibernates. To remove it safely, use Turn off hibernation in "
               "Boost.";
    if (auto w = Env(L"SystemRoot"); w.size() > 3 && Inside(path, w)) return WindowsReason(p, ext);
    if (Has(p, {L":\\recovery\\", L":\\system volume information\\", L":\\$winreagent\\", L":\\$sysreset\\"}))
        return "Windows uses it to repair or reset your PC when something goes wrong.";
    if (name.starts_with(L"ntuser.dat") || name.starts_with(L"usrclass.dat"))
        return "It holds the settings for your Windows account. You might not be able to sign in without it.";

    // A shortcut only points at something, so losing one does no harm.
    if (ext == L".lnk" || ext == L".url") return {};

    // Things that can't be replaced
    if (Is(ext, {L".kdbx", L".kdb", L".1pif", L".opvault", L".agilekeychain"}))
        return "It looks like a password manager vault. You could lose every password saved in it.";
    if (Is(name, {L"wallet.dat"}) || ext == L".wallet")
        return "It looks like a cryptocurrency wallet. Without it or a backup, the money in it is gone for good.";
    if (Is(ext, {L".pem", L".pfx", L".p12", L".ppk", L".key"}) || Has(p, {L"\\.ssh\\", L"\\.gnupg\\"}))
        return "It looks like a security key, used to sign in to servers or prove who you are. It can't be made again.";
    if (Is(ext, {L".pst", L".ost"}))
        return "It's an Outlook file that can hold all your emails, contacts and calendar.";
    if (Is(ext, {L".vhdx", L".vhd", L".vmdk", L".vdi", L".qcow2"}))
        return "It's the whole drive of a virtual PC. Everything saved inside it would go too.";
    if (Is(ext, {L".bak", L".tib", L".tibx", L".vbk", L".mrimg", L".bkf"}))
        return "It looks like a backup. If something goes wrong later, you may need it to get your files back.";
    if (Has(p, {L"\\.git\\"}))
        return "It's part of a coding project's history. Deleting it can damage the project and lose past versions.";
    if (Has(p, {L"\\saved games\\", L"\\my games\\", L"\\savegames\\"}))
        return "It's in a folder where games keep your saves. You could lose your progress.";

    // Things that belong to a program
    for (auto e : {L"ProgramFiles", L"ProgramFiles(x86)", L"ProgramW6432", L"ProgramData"})
        if (auto r = Env(e); r.size() > 3 && Inside(path, r)) {
            auto app = FolderIn(path, r);
            return "It belongs to " + (app.empty() ? std::string("an installed program") : app) +
                   ", which may stop working. To free the space safely, uninstall the program instead.";
        }
    if (auto l = Env(L"LOCALAPPDATA"); l.size() > 3 && Inside(path, l + L"\\Programs")) {
        auto app = FolderIn(path, l + L"\\Programs");
        return "It belongs to " + (app.empty() ? std::string("an installed program") : app) +
               ", which may stop working. To free the space safely, uninstall the program instead.";
    }
    if (Has(p, {L"\\steamapps\\", L"\\xboxgames\\", L"\\epic games\\", L"\\riot games\\", L"\\gog games\\"}))
        return "It's part of an installed game, which may stop working. Uninstall the game instead.";
    if (Has(p, {L"\\appdata\\"}))
        return "An app keeps its settings or your data here. You could be signed out or lose what you saved in it.";
    if (Is(ext, {L".dll", L".sys", L".drv", L".ocx"}))
        return "Programs need this kind of file to run. Whatever uses it may stop working.";
    if (Is(ext, {L".db", L".sqlite", L".sqlite3", L".mdf", L".ldf", L".accdb", L".mdb", L".ibd"}) &&
        !Has(p, {L"\\.vs\\"}) && name != L"thumbs.db")
        return "It's a database, where an app or project keeps its information. You could lose everything in it.";

    if (!look) return {};
    auto a = GetFileAttributesW((L"\\\\?\\" + path).c_str());
    if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_SYSTEM))
        return "Windows has marked it as a system file, so Windows or a program probably depends on it.";
    if (ext == L".exe" && !Has(p, {L"\\downloads\\"})) {
        WIN32_FIND_DATAW d;
        HANDLE h = FindFirstFileW((path.substr(0, path.rfind(L'\\')) + L"\\*.dll").c_str(), &d);
        if (h != INVALID_HANDLE_VALUE) {
            FindClose(h);
            return "It runs the program in this folder, which won't open without it.";
        }
    }
    return {};
}
