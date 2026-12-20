#include "model/removable_drives.h"

#include <algorithm>
#include <utility>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__linux__)
#include <filesystem>
#include <fstream>
#include <mntent.h>
#include <string_view>
#elif defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#include <sys/mount.h>
#endif

namespace viametric
{
const RemovableDrive* RemovableDrives::Selected() const
{
    for (const auto& drive : drives_)
        if (drive.root == selectedRoot_)
            return &drive;
    return nullptr;
}

void RemovableDrives::Update(std::vector<RemovableDrive> drives)
{
    // A different card can reuse the same drive letter between scans.
    const auto* previous = Selected();
    if (previous && std::none_of(drives.begin(), drives.end(), [previous](const auto& drive) {
            return drive.root == previous->root && drive.volumeId == previous->volumeId;
        }))
        selectedRoot_.clear();
    drives_ = std::move(drives);
}

std::vector<RemovableDrive> FindRemovableDrives()
{
    std::vector<RemovableDrive> drives;
#if defined(_WIN32)
    // Empty reader slots must not trigger a Windows "insert disk" dialog.
    DWORD oldMode = 0;
    SetThreadErrorMode(SEM_FAILCRITICALERRORS, &oldMode);
    const DWORD mask = GetLogicalDrives();
    for (int i = 0; i < 26; ++i)
    {
        if (!(mask & (1u << i)))
            continue;
        wchar_t path[] = L"A:\\";
        path[0] += i;
        if (GetDriveTypeW(path) != DRIVE_REMOVABLE)
            continue;

        wchar_t label[MAX_PATH + 1]{};
        DWORD serial = 0;
        if (!GetVolumeInformationW(path, label, MAX_PATH + 1, &serial, nullptr, nullptr, nullptr, 0))
            continue;

        std::string root = "A:\\";
        root[0] += i;
        std::string name = root.substr(0, 2);
        char utf8[4 * MAX_PATH + 1];
        if (*label && WideCharToMultiByte(CP_UTF8, 0, label, -1, utf8, sizeof(utf8), nullptr, nullptr))
            name += std::string("  ") + utf8;
        drives.push_back({root, name, std::to_string(serial)});
    }
    SetThreadErrorMode(oldMode, nullptr);
#elif defined(__linux__)
    namespace fs = std::filesystem;
    FILE* mounts = setmntent("/proc/self/mounts", "r");
    if (!mounts)
        return drives;
    mntent entry{};
    char buffer[16384];
    while (getmntent_r(mounts, &entry, buffer, sizeof(buffer)))
    {
        if (!std::string_view(entry.mnt_fsname).starts_with("/dev/"))
            continue;
        std::error_code error;
        const auto device = fs::canonical(entry.mnt_fsname, error);
        if (error)
            continue;
        auto block = fs::path("/sys/class/block") / device.filename();
        if (fs::exists(block / "partition", error))
            block /= "..";
        int removable = 0;
        std::ifstream(block / "removable") >> removable;
        // Some built-in SD readers report a non-removable block device.
        if (!removable)
        {
            std::string type;
            std::ifstream(block / "device/type") >> type;
            if (type != "SD")
                continue;
        }
        std::string sequence;
        std::ifstream(block / "diskseq") >> sequence;
        drives.push_back({entry.mnt_dir, entry.mnt_dir, device.string() + ":" + sequence});
    }
    endmntent(mounts);
#elif defined(__APPLE__)
    struct statfs* mounts = nullptr;
    const int count = getmntinfo(&mounts, MNT_NOWAIT);
    for (int i = 0; i < count; ++i)
    {
        if (!(mounts[i].f_flags & MNT_LOCAL))
            continue;
        const std::string root = mounts[i].f_mntonname;
        CFURLRef url = CFURLCreateFromFileSystemRepresentation(
            nullptr, reinterpret_cast<const UInt8*>(root.data()), root.size(), true);
        if (!url)
            continue;
        CFBooleanRef removable = nullptr;
        if (CFURLCopyResourcePropertyForKey(url, kCFURLVolumeIsRemovableKey, &removable, nullptr))
        {
            if (removable && CFBooleanGetValue(removable))
                drives.push_back({root, root, mounts[i].f_mntfromname});
            if (removable)
                CFRelease(removable);
        }
        CFRelease(url);
    }
#endif
    return drives;
}
} // namespace viametric
