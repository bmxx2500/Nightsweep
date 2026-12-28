// USB drives: health, scans, clean-up, defragmenting, backups and formatting.
#include "../pages.h"

#include <shellapi.h>

using namespace ui;

static const char* const kFormats[] = {"exFAT", "NTFS", "FAT32"};

static void Refresh(App& a) {  // on its own thread, because a sleeping drive can take seconds to answer
    if (a.usb.looking.exchange(true)) return;
    if (a.usb.look.joinable()) a.usb.look.join();
    a.usb.look = std::jthread([&a] {
        auto found = UsbDrives();
        std::map<std::wstring, UsbLink> links;
        std::map<std::wstring, std::optional<bool>> fast;
        for (auto& d : found) links[d.volume] = Connection(d), fast[d.volume] = FastWrites(d);
        {
            std::lock_guard l(a.m);
            a.usb.links = std::move(links);
            a.usb.fast = std::move(fast);
            a.usb.drives = std::move(found);
            a.usb.done = true;
        }
        a.usb.looking = false;
        PostMessageW(a.wnd, WM_NULL, 0, 0);
    });
}

using Work = std::function<void(const UsbDrive&, std::stop_token)>;

// Starts a job after making sure the drive is still the one on screen.
static void Run(App& a, const char* name, const UsbDrive& d, bool stoppable, Work f) {
    a.usb.stoppable = stoppable;
    a.Start(name, [&a, d, f = std::move(f)](std::stop_token st) {
        SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED);  // don't sleep half way
        if (auto now = SameAgain(d))
            f(*now, st);
        else {
            std::lock_guard l(a.m);
            a.Say(d.Name() + " has changed or been unplugged, so nothing was done.", true);
        }
        SetThreadExecutionState(ES_CONTINUOUS);
        std::lock_guard l(a.m);
        Refresh(a);
    });
}

// A title and a line about it, with space for a button on the right. Returns where the row starts.
static float Row(const char* title, const std::string& about, float button) {
    float y = ImGui::GetCursorPosY(), w = ImGui::GetContentRegionAvail().x;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12 * S, 2 * S));
    ImGui::BeginGroup();
    Text(title, kText, bold);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w - button - 24 * S);
    ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
    ImGui::TextUnformatted(about.c_str());
    ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    ImGui::PopStyleVar();
    return y;
}

static bool RowButton(float y, const char* label, bool on, float w = 170) {
    float end = ImGui::GetCursorPosY();
    ImGui::SetCursorPosY(y);
    Right(w * S);
    ImGui::BeginDisabled(!on);
    bool hit = Button(label, false, w * S);
    ImGui::EndDisabled();
    ImGui::SetCursorPosY(std::max(end, y + 46 * S));
    ImGui::Dummy({0, 0});
    return hit;
}

static void DriveCard(App& a, const UsbDrive& d) {
    BeginCard("drive");
    Text(d.Name().c_str(), kText, head, 22);
    std::string kind = d.media == UsbKind::Flash      ? "USB stick or memory card"
                       : d.media == UsbKind::HardDisk ? "Hard drive"
                       : d.media == UsbKind::Ssd      ? "Solid state drive"
                                                      : "USB drive";
    Text((kind + (d.model.empty() ? "" : "  ·  " + d.model) + (d.format.empty() ? "" : "  ·  " + d.format) +
          (d.locked ? "  ·  Write protected" : ""))
             .c_str(),
         kMuted);
    if (d.format.empty())
        Wrapped(
            "Windows can't open this drive. It may be locked with BitLocker, damaged, or set up for another kind of "
            "device.",
            kAmber);
    else if (d.total) {
        float used = float(double(d.total - d.free) / double(d.total));
        Bar(used, used > .9f ? kAmber : kViolet, 10);
        Text((Bytes(d.free) + " free of " + Bytes(d.total)).c_str(), kMuted);
    }
    if (a.busy && a.jobName.find("USB") != std::string::npos) {
        ImGui::Separator();
        ImGui::AlignTextToFramePadding();
        Text((a.jobName + "…").c_str(), kText, bold);
        if (a.jobName == "Backing up USB drive" && d.total > d.free) {
            uint64_t done = a.prog.bytes, all = d.total - d.free;
            Bar(std::min(1.f, float(double(done) / double(all))), kGreen);
            Text((Bytes(done) + " of " + Bytes(all) + " copied").c_str(), kMuted);
        }
        if (a.usb.stoppable) {
            if (Button("Stop", false)) a.job.request_stop();
        } else
            Text("Please don't unplug the drive.", kAmber);
        animating = true;
    }
    EndCard();
}

static void HealthCard(App& a, const UsbDrive& d) {
    BeginCard("health");
    Text("Drive health", kText, head, 20);
    auto it = a.usb.health.find(d.volume);
    bool has = it != a.usb.health.end();
    float y = Row("Check health",
                  has ? "Checked " + Ago(it->second.when) + "."
                      : "Asks the drive how it's doing and reads some of your files to test it. Takes "
                        "up to 30 seconds and changes nothing.",
                  170 * S);
    if (RowButton(y, has ? "Check again" : "Check health", !a.busy))
        Run(a, "Checking USB drive health", d, true, [&a](const UsbDrive& u, std::stop_token st) {
            auto h = CheckHealth(u, st);
            std::lock_guard l(a.m);
            a.usb.health[u.volume] = std::move(h);
        });
    if (has) {
        auto& h = it->second;
        auto col = h.verdict == UsbHealth::Good    ? kGreen
                   : h.verdict == UsbHealth::Watch ? kAmber
                   : h.verdict == UsbHealth::Bad   ? kRed
                                                   : kMuted;
        const char* word[] = {"Not sure", "Looks healthy", "Needs attention", "Failing"};
        ImGui::Separator();
        Tag(word[h.verdict], col);
        ImGui::SameLine();
        Wrapped(h.summary.c_str(), kText);
        for (auto& [k, v] : h.facts) {
            Text(k.c_str(), kMuted);
            ImGui::SameLine(220 * S);
            Text(v.c_str());
        }
        Wrapped("Drives can fail without warning, so keep a backup of anything you'd miss.");
    }
    EndCard();
}

static void Faster(App& a, const UsbDrive& d, bool on) {
    Run(a, "Changing USB drive settings", d, false, [&a, on](const UsbDrive& u, std::stop_token) {
        bool ok = SetFastWrites(u, on);
        std::lock_guard l(a.m);
        if (ok) a.Log({0, on ? "Turned on" : "Turned off", "Faster writing for " + u.Name()});
        a.Say(ok ? "Done. Eject the drive and plug it back in to finish." : "Windows didn't allow that change.", !ok);
    });
}

static void SpeedCard(App& a, const UsbDrive& d) {
    BeginCard("speed");
    Text("Speed", kText, head, 20);
    auto link = a.usb.links[d.volume];
    static const char* const ports[] = {"", "USB 1, which is very slow", "USB 2, which tops out around 40 MB/s",
                                        "USB 3, up to around 450 MB/s", "Fast USB 3, up to around 1,000 MB/s or more"};
    if (link.now) {
        Text((std::string("Connected with ") + ports[link.now] + ".").c_str(), kMuted);
        if (link.faster)
            Wrapped(
                link.fastPort
                    ? "The drive and this port both support USB 3, but they're connected at the slower USB 2 speed. "
                      "That's nearly always the cable or a loose plug. Eject the drive, push both ends in firmly, "
                      "then try another USB 3 cable. This helps more than any setting."
                    : "This drive can go faster than this port. Plug it straight into a USB 3 port, often blue or "
                      "marked SS, using a USB 3 cable. This helps more than any setting.",
                kAmber);
    }
    auto t = a.usb.speeds.find(d.volume);
    bool has = t != a.usb.speeds.end();
    std::string found;
    if (has) {
        char b[90];
        sprintf_s(b, "Reads at %.0f MB/s and writes at %.0f MB/s.", t->second.read, t->second.write);
        found = t->second.error.empty() ? b : t->second.error;
    }
    float y = Row("Test the speed",
                  has ? found : "Writes a temporary 256 MB file, reads it back and deletes it. Takes up to 20 seconds.",
                  170 * S);
    if (RowButton(y, has ? "Test again" : "Test speed", !a.busy && !d.format.empty() && !d.locked))
        Run(a, "Testing USB drive speed", d, true, [&a](const UsbDrive& u, std::stop_token st) {
            auto r = TestSpeed(u.root, st);
            std::lock_guard l(a.m);
            a.usb.speeds[u.volume] = std::move(r);
        });
    if (auto fast = a.usb.fast[d.volume]) {
        ImGui::Separator();
        y = Row(
            "Faster writing",
            "Lets Windows finish writes in the background. Always eject the drive before you unplug it, or you could "
            "lose files. Needs administrator access.",
            46 * S);
        float end = ImGui::GetCursorPosY();
        ImGui::SetCursorPosY(y + 8 * S);
        Right(46 * S);
        ImGui::BeginDisabled(a.busy || !a.admin);
        if (Toggle("fast", *fast)) {
            if (*fast)
                Faster(a, d, false);
            else
                a.ask = Confirm{"Turn on faster writing for " + d.Name() + "?",
                                "From then on, always eject this drive before you unplug it. If you pull it out or the "
                                "power goes, files that were still being saved can be lost or damaged.",
                                "Turn on", false, [&a, d] { Faster(a, d, true); }};
        }
        ImGui::EndDisabled();
        ImGui::SetCursorPosY(std::max(end, y + 46 * S));
        ImGui::Dummy({0, 0});
        if (Link("Eject a drive safely"))
            ShellExecuteW(nullptr, L"open", L"rundll32.exe", L"shell32.dll,Control_RunDLL hotplug.dll", nullptr,
                          SW_SHOWNORMAL);
    }
    EndCard();
    TweakRows(a, a.usb.tweaks);
}

static void ScanCard(App& a, const UsbDrive& d) {
    BeginCard("scan");
    Text("Scan and repair", kText, head, 20);
    bool can = !a.busy && !d.format.empty();
    auto& notes = a.usb.notes[d.volume];
    float y = Row("Scan for viruses",
                  notes.threats.empty() ? "Uses Windows Security, which deals with anything it finds." : notes.threats,
                  170 * S);
    if (RowButton(y, "Scan for viruses", can))
        Run(a, "Scanning USB drive for viruses", d, true, [&a](const UsbDrive& u, std::stop_token st) {
            auto r = ScanForThreats(u, st);
            std::lock_guard l(a.m);
            a.usb.notes[u.volume].threats =
                r == Scan::Clean      ? "Scan finished. Nothing needs your attention."
                : r == Scan::Problems ? "Threats found. Open Windows Security and look at Protection history."
                : r == Scan::Stopped
                    ? "The scan was stopped."
                    : "Windows Security couldn't scan it. If you use another antivirus, scan with that.";
            a.Log({0, "Scanned for viruses", u.Name(), 0, 0, 0, a.usb.notes[u.volume].threats});
        });
    ImGui::Separator();
    y = Row("Check for errors",
            notes.errors.empty() ? "Looks for damage in how files are stored. Changes nothing." : notes.errors,
            170 * S);
    if (RowButton(y, "Check for errors", can && a.admin))
        Run(a, "Checking USB drive for errors", d, true, [&a](const UsbDrive& u, std::stop_token st) {
            auto r = ScanForErrors(u, st);
            std::lock_guard l(a.m);
            a.usb.notes[u.volume].errors = r == Scan::Clean      ? "No errors found."
                                           : r == Scan::Problems ? "Windows found errors, or couldn't finish checking. "
                                                                   "Back up your files, then repair it."
                                           : r == Scan::Stopped  ? "The check was stopped."
                                                                 : "Windows couldn't check this drive.";
            a.usb.notes[u.volume].broken = r == Scan::Problems;
        });
    if (notes.broken) {
        ImGui::Separator();
        y = Row("Repair errors", "Fixes what Windows can. Badly damaged files may be lost.", 170 * S);
        if (RowButton(y, "Repair", can && a.admin && !d.locked))
            a.ask = Confirm{"Repair " + d.Name() + "?",
                            "Back up your files first if you can. Close anything using the drive, and don't unplug it "
                            "until this finishes.",
                            "Repair", false, [&a, d] {
                                Run(a, "Repairing USB drive", d, false, [&a](const UsbDrive& u, std::stop_token st) {
                                    bool ok = RepairErrors(u, st);
                                    std::lock_guard l(a.m);
                                    auto& n = a.usb.notes[u.volume];
                                    n.broken = !ok;
                                    n.errors = ok ? "Repaired. No errors left." : "Windows couldn't repair everything.";
                                    a.Log({0, ok ? "Repaired" : "Tried to repair", u.Name()});
                                    a.Say(n.errors, !ok);
                                });
                            }};
    }
    EndCard();
}

static void TidyCard(App& a, const UsbDrive& d) {
    BeginCard("tidy");
    Text("Clean up and speed up", kText, head, 20);
    bool can = !a.busy && !d.format.empty() && !d.locked;
    auto it = a.usb.junk.find(d.volume);
    if (it == a.usb.junk.end()) {
        float y = Row("Clean-up",
                      "Finds hidden leftovers from Windows and Macs, and this drive's Recycle Bin. Your own "
                      "files are never listed.",
                      170 * S);
        if (RowButton(y, "Look for junk", can))
            Run(a, "Looking for junk on USB drive", d, true, [&a](const UsbDrive& u, std::stop_token st) {
                auto j = FindUsbJunk(u.root, st);
                std::lock_guard l(a.m);
                if (!st.stop_requested()) a.usb.junk[u.volume] = std::move(j);
            });
    } else {
        auto& j = it->second;
        uint64_t n = j.files.size() + (a.usb.bin ? j.binFiles : 0), size = j.size + (a.usb.bin ? j.binSize : 0);
        float y = Row("Clean-up",
                      j.files.empty() ? "No leftovers found."
                                      : Plural(j.files.size(), "leftover file") + ", " + Bytes(j.size) + ".",
                      170 * S);
        if (RowButton(y, "Clear", can && n))
            a.ask = Confirm{
                "Clear " + Bytes(size) + " from " + d.Name() + "?",
                std::string("This can't be undone.") +
                    (a.usb.bin && j.binFiles ? " Deleted files in this drive's Recycle Bin will be gone for good."
                                             : ""),
                "Clear it", true, [&a, d, j, bin = a.usb.bin] {
                    Run(a, "Cleaning USB drive", d, true, [&a, j, bin](const UsbDrive& u, std::stop_token st) {
                        auto r = CleanUsb(u.root, j, bin, st);
                        std::lock_guard l(a.m);
                        a.usb.junk.erase(u.volume);
                        a.Log({0, "Cleared", u.Name(), r.freed, r.deleted, r.skipped, "", std::move(r.paths)});
                        a.Say("Cleared " + Bytes(r.freed) + "." +
                              (r.skipped ? " " + Plural(r.skipped, "file") + " couldn't be deleted." : ""));
                    });
                }};
        if (j.binFiles) {
            Check("bin", &a.usb.bin);
            ImGui::SameLine();
            Text(("Also empty this drive's Recycle Bin (" + Plural(j.binFiles, "file") + ", " + Bytes(j.binSize) + ")")
                     .c_str());
        }
    }
    ImGui::Separator();
    auto why = WhyNoDefrag(d);
    float y =
        Row("Defragment",
            !why.empty()                   ? "Not needed. " + why
            : d.media == UsbKind::HardDisk ? "Puts scattered files back together, so the drive reads faster. A big "
                                             "drive can take hours."
                                           : "Windows picks what suits this drive. It can take a while.",
            170 * S);
    if (RowButton(y, "Defragment", can && why.empty() && a.admin))
        a.ask =
            Confirm{"Defragment " + d.Name() + "?",
                    "It can take hours on a big drive. You can keep using your PC, but don't unplug the drive.",
                    "Defragment", false, [&a, d] {
                        Run(a, "Defragmenting USB drive", d, false, [&a](const UsbDrive& u, std::stop_token st) {
                            bool ok = Defragment(u, st);
                            if (st.stop_requested()) return;
                            std::lock_guard l(a.m);
                            if (ok) a.Log({0, "Defragmented", u.Name()});
                            a.Say(ok ? u.Name() + " is defragmented." : "Windows couldn't defragment this drive.", !ok);
                        });
                    }};
    EndCard();
}

static void AskBackup(App& a, const UsbDrive& d) {
    Run(a, "Backing up USB drive", d, true, [&a, check = a.usb.check](const UsbDrive& u, std::stop_token st) {
        auto to = PickFolder(a.wnd, L"Choose where to keep the backup");
        if (to.empty()) return;
        auto r = BackupDrive(u, to, check, st, a.prog);
        std::lock_guard l(a.m);
        auto& note = a.usb.notes[u.volume].backup;
        if (!r.error.empty())
            note = r.error;
        else if (r.stopped)
            note = "Stopped, so this backup isn't complete: " + U8(r.folder);
        else if (r.failed)
            note = Plural(r.failed, "item") +
                   " couldn't be copied, so the backup isn't complete. See Logs for which. It's in " + U8(r.folder);
        else
            note = "Backed up " + Plural(r.files, "file") + (check ? " and checked every one" : "") + ". It's in " +
                   U8(r.folder);
        if (r.error.empty())
            a.Log({0, r.Whole() ? "Backed up" : "Partly backed up", u.Name(), r.bytes, r.files, r.failed,
                   "to " + U8(r.folder), std::move(r.problems)});
        a.Say(r.Whole() ? "Backup finished." : note, !r.Whole());
    });
}

static void BackupCard(App& a, const UsbDrive& d) {
    BeginCard("backup");
    Text("Back up this drive", kText, head, 20);
    auto& note = a.usb.notes[d.volume].backup;
    float y = Row("Copy everything to a folder",
                  note.empty() ? "Makes a new dated folder each time, so older backups are never overwritten. Needs " +
                                     Bytes(d.total - d.free) + "."
                               : note,
                  170 * S);
    if (RowButton(y, "Back up", !a.busy && !d.format.empty())) AskBackup(a, d);
    Check("check", &a.usb.check);
    ImGui::SameLine();
    Text("Compare every copy with the original (takes about twice as long)");
    EndCard();
}

static void FormatCard(App& a, const UsbDrive& d) {
    auto& u = a.usb;
    if (u.formatFor != d.volume) {  // never carry a tick from one drive to another
        u.formatFor = d.volume;
        u.sure = u.full = false;
        u.name[0] = 0;
        u.format = 0;
    }
    BeginCard("format");
    Text("Format", kText, head, 20);
    Wrapped("Erases everything on the drive and sets it up fresh.");
    ImGui::AlignTextToFramePadding();
    Text("Format as", kMuted);
    ImGui::SameLine(120 * S);
    ImGui::SetNextItemWidth(130 * S);
    ImGui::Combo("##fs", &u.format, kFormats, 3);
    ImGui::SameLine();
    Text(u.format == 0   ? "Works on Windows, Macs and most consoles."
         : u.format == 1 ? "Best for drives you only use with Windows."
                         : "For older devices. Files can't be bigger than 4 GB.",
         kMuted);
    ImGui::AlignTextToFramePadding();
    Text("New name", kMuted);
    ImGui::SameLine(120 * S);
    ImGui::SetNextItemWidth(250 * S);
    ImGui::InputTextWithHint("##name", "Optional", u.name, sizeof u.name);
    Check("full", &u.full);
    ImGui::SameLine();
    Text("Full format: also overwrites old files and finds bad spots. Can take hours.");
    Check("sure", &u.sure);
    ImGui::SameLine();
    Text(("I understand that everything on " + d.Name() + " will be erased").c_str());
    FormatPlan p{d, kFormats[u.format], u.name, u.full};
    static std::string why;
    static double next = 0;
    if (ImGui::GetTime() >= next || ImGui::IsWindowHovered()) {
        next = ImGui::GetTime() + 1;
        why = FormatTrouble(p);
    }
    if (!why.empty()) Wrapped(why.c_str(), kAmber);
    ImGui::BeginDisabled(!u.sure || a.busy || !why.empty());
    if (Danger("Format this drive")) {
        Confirm c;
        c.title = "Erase " + d.Name() + "?";
        c.text = (d.model.empty() ? "" : d.model + ", ") + Bytes(d.disk ? d.disk : d.total) +
                 (d.total > d.free ? ". It has " + Bytes(d.total - d.free) + " of files on it." : ".") +
                 "\n\nThis can't be undone, and the files won't be in the Recycle Bin.";
        c.button = "Erase and format";
        c.danger = true;
        c.keep = "Keep my files";
        c.others = d.format.empty() ? "" : "Back up first";
        c.other = [&a, d] { AskBackup(a, d); };
        c.yes = [&a, p] {
            a.usb.sure = false;
            Run(a, "Formatting USB drive", p.drive, false, [&a, p](const UsbDrive& now, std::stop_token st) {
                auto plan = p;
                plan.drive = now;
                auto bad = FormatDrive(plan, st);
                if (st.stop_requested()) return;
                std::lock_guard l(a.m);
                a.usb.junk.erase(now.volume);
                a.usb.notes.erase(now.volume);
                a.usb.health.erase(now.volume);
                a.Log({0, bad.empty() ? "Formatted" : "Tried to format", now.Name(), 0, 0, 0,
                       bad.empty() ? "as " + p.format : bad});
                a.Say(bad.empty() ? "Formatted as " + p.format + ". The drive is ready to use." : bad, !bad.empty());
            });
        };
        a.ask = std::move(c);
    }
    ImGui::EndDisabled();
    EndCard();
}

void Usb(App& a) {
    auto& u = a.usb;
    Heading("USB drives",
            "Check, clean, back up and format drives you plug in. The drive Windows runs from is never "
            "listed here.");
    static DWORD letters = 0;
    if (DWORD now = GetLogicalDrives(); !u.pretend && now != letters && !u.looking) {
        letters = now;
        Refresh(a);
    }
    if (u.drives.empty()) {
        BeginCard("none");
        ImGui::Dummy({0, 20 * S});
        Text(u.done ? "No USB drives found" : "Looking for drives…", kText, head, 20);
        Wrapped("Plug one in and it appears here by itself.");
        ImGui::Dummy({0, 20 * S});
        EndCard();
        return;
    }
    AdminNote(a, "Checking for errors, defragmenting and formatting need administrator access.");
    const UsbDrive* d = nullptr;
    for (auto& x : u.drives)
        if (x.root == u.chosen) d = &x;
    if (!d) d = &u.drives[0], u.chosen = d->root;
    if (u.drives.size() > 1) {
        std::vector<std::string> names;
        std::vector<const char*> tabs;
        int at = int(d - u.drives.data());
        for (auto& x : u.drives) names.push_back(x.Name());
        for (auto& n : names) tabs.push_back(n.c_str());
        ImGui::BeginDisabled(a.busy);
        if (Tabs(tabs.data(), (int)tabs.size(), &at)) d = &u.drives[at], u.chosen = d->root;
        ImGui::EndDisabled();
    }
    ImGui::PushID(U8(d->root).c_str());
    DriveCard(a, *d);
    HealthCard(a, *d);
    SpeedCard(a, *d);
    BackupCard(a, *d);
    ScanCard(a, *d);
    TidyCard(a, *d);
    FormatCard(a, *d);
    ImGui::PopID();
}
