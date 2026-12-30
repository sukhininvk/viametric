#include "model/recorder_settings.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <string>

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace viametric
{
namespace
{
namespace fs = std::filesystem;
using Bytes = std::array<std::uint8_t, 256>;
constexpr size_t versionOffset = 0x80;
constexpr size_t deviceDataOffset = 0xa0;

std::string ReadVersion(const Bytes& bytes)
{
    // Read only the dotted numeric string before the binary device data.
    std::string version;
    bool needDigit = true;
    for (size_t i = versionOffset; i < deviceDataOffset; ++i)
    {
        const auto c = bytes[i];
        if (c == 0)
            break;
        if (c >= '0' && c <= '9')
            needDigit = false;
        else if (c == '.' && !needDigit)
            needDigit = true;
        else
            return {};
        version += static_cast<char>(c);
    }
    if (needDigit || version.find('.') == std::string::npos)
        return {};
    return version;
}

// The file stores zero-based values. Sensitivity is displayed as 1..5.
struct Field
{
    int RecorderSettings::*member;
    int minimum;
    int maximum;
};

constexpr Field fields[] = {
    {&RecorderSettings::parkingDuration, 0, 3},    // 0x10
    {&RecorderSettings::parkingOverwrite, 0, 1},
    {&RecorderSettings::parkingSensitivity, 1, 5},
    {&RecorderSettings::parkingStart, 0, 3},
    {&RecorderSettings::parkingEnd, 0, 3},
    {&RecorderSettings::audio, 0, 3},
    {&RecorderSettings::eventSensitivity, 1, 5},
    {&RecorderSettings::manualOverwrite, 0, 1},
    {&RecorderSettings::eventOverwrite, 0, 1},
    {&RecorderSettings::quality, 0, 3},
    {&RecorderSettings::notificationVolume, 0, 5},
    {&RecorderSettings::playbackVolume, 0, 5},    // 0x1b
};

std::uint8_t Checksum(const Bytes& bytes)
{
    std::uint8_t value = 0;
    for (size_t i = 0; i < std::size(fields); ++i)
        value ^= bytes[0x10 + i];
    return value;
}

SettingsError Read(const fs::path& path, Bytes& bytes)
{
    std::error_code ec;
    if (!fs::is_directory(fs::symlink_status(path.parent_path(), ec)) ||
        !fs::is_regular_file(fs::symlink_status(path, ec)))
        return SettingsError::Read;

    std::ifstream file(path, std::ios::binary);
    if (!file)
        return SettingsError::Read;
    file.read(reinterpret_cast<char*>(bytes.data()), bytes.size());
    if (file.bad())
        return SettingsError::Read;
    if (!file || file.peek() != EOF)
        return SettingsError::Invalid;
    return file.bad() ? SettingsError::Read : SettingsError::None;
}

bool Matches(const fs::path& path, const Bytes& expected)
{
    Bytes current;
    return Read(path, current) == SettingsError::None && current == expected;
}

bool Missing(const fs::path& path)
{
    std::error_code ec;
    return fs::symlink_status(path, ec).type() == fs::file_type::not_found;
}

bool SetTimestamp(Bytes& bytes)
{
    const auto now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    if (localtime_s(&local, &now) != 0)
#else
    if (!localtime_r(&now, &local))
#endif
        return false;
    bytes[7] = static_cast<std::uint8_t>(local.tm_year - 100);
    bytes[8] = static_cast<std::uint8_t>(local.tm_mon + 1);
    bytes[9] = static_cast<std::uint8_t>(local.tm_mday);
    bytes[10] = static_cast<std::uint8_t>(local.tm_hour);
    bytes[11] = static_cast<std::uint8_t>(local.tm_min);
    bytes[12] = static_cast<std::uint8_t>(local.tm_sec);
    return true;
}

SettingsError WriteNew(const fs::path& path, const Bytes& bytes)
{
#ifdef _WIN32
    auto* file = _wfopen(path.c_str(), L"wbx");
#else
    auto* file = std::fopen(path.c_str(), "wbx");
#endif
    if (!file)
        return errno == EEXIST ? SettingsError::Changed : SettingsError::Write;
    // Surface delayed write errors before replacing the original on removable media.
    bool written = std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size() &&
                   std::fflush(file) == 0;
#ifdef _WIN32
    written = written && _commit(_fileno(file)) == 0;
#else
    written = written && fsync(fileno(file)) == 0;
#endif
    const bool closed = std::fclose(file) == 0;
    std::error_code ec;
    if (closed && written)
        return SettingsError::None;
    fs::remove(path, ec);
    return SettingsError::Write;
}

SettingsError Replace(const fs::path& path, const Bytes& original, const Bytes& bytes)
{
    auto temp = path;
    temp += "." + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".tmp";
    if (WriteNew(temp, bytes) != SettingsError::None)
        return SettingsError::Write;
    std::error_code ec;
    const bool unchanged = Matches(path, original);
    if (unchanged)
    {
        fs::rename(temp, path, ec);
        if (!ec)
            return SettingsError::None;
    }
    fs::remove(temp, ec);
    return unchanged ? SettingsError::Write : SettingsError::Changed;
}
} // namespace

SettingsError RecorderSettingsFile::Load(const fs::path& root, RecorderSettings& settings)
{
    path_.clear();
    firmwareVersion_.clear();
    const auto path = root / "SYSTEM" / "settings.bin";
    const auto old = path.parent_path() / "settings.old";
    std::error_code ec;
    if (!fs::is_directory(root, ec))
        return SettingsError::Read;
    const auto directory = fs::symlink_status(path.parent_path(), ec);
    if (!fs::is_directory(directory) && directory.type() != fs::file_type::not_found)
        return SettingsError::Read;
    source_ = Source::Bin;
    if (Missing(path))
        source_ = Missing(old) ? Source::Defaults : Source::Old;
    if (source_ == Source::Defaults)
    {
        // DRIVE REVIEWER's initial SP profile. Defer all writes until Save.
        original_ = {'S','E','T','D',12,0,0,0,0,0,0,0,0,27,0,7, 2,1,2,0,0,1,2,1,1,2,3,4};
    }
    else if (const auto error = Read(source_ == Source::Old ? old : path, original_);
             error != SettingsError::None)
        return error;

    constexpr std::uint8_t header[] = {'S', 'E', 'T', 'D', 12, 0, 0};
    const bool recorderMarker = source_ == Source::Old && original_[0x0f] == 0xff;
    if (!std::equal(std::begin(header), std::end(header), original_.begin()) ||
        (!recorderMarker && Checksum(original_) != original_[0x0f]))
        return SettingsError::Invalid;

    RecorderSettings decoded{};
    for (size_t i = 0; i < std::size(fields); ++i)
    {
        const auto& field = fields[i];
        const int value = original_[0x10 + i] + field.minimum;
        if (value > field.maximum)
            return SettingsError::Invalid;
        decoded.*field.member = value;
    }
    path_ = path;
    firmwareVersion_ = ReadVersion(original_);
    settings = decoded;
    return SettingsError::None;
}

SettingsError RecorderSettingsFile::Save(const RecorderSettings& settings)
{
    if (path_.empty())
        return SettingsError::Read;
    auto bytes = original_;
    for (size_t i = 0; i < std::size(fields); ++i)
    {
        const auto& field = fields[i];
        const int value = settings.*field.member;
        if (value < field.minimum || value > field.maximum)
            return SettingsError::Invalid;
        bytes[0x10 + i] = static_cast<std::uint8_t>(value - field.minimum);
    }
    if (source_ == Source::Bin && bytes == original_)
        return Matches(path_, original_) ? SettingsError::None : SettingsError::Changed;

    if (!SetTimestamp(bytes))
        return SettingsError::Write;
    bytes[0x0f] = Checksum(bytes);
    // DRIVE REVIEWER clears the recorder's version and device data on export.
    std::fill(bytes.begin() + versionOffset, bytes.end(), 0);
    const auto old = path_.parent_path() / "settings.old";
    if (source_ == Source::Defaults)
    {
        std::error_code ec;
        fs::create_directory(path_.parent_path(), ec);
        if (ec || !fs::is_directory(fs::symlink_status(path_.parent_path(), ec)))
            return SettingsError::Write;
        if (!Missing(old))
            return SettingsError::Changed;
    }
    if (source_ == Source::Old && !Matches(old, original_))
        return SettingsError::Changed;

    const auto result = source_ == Source::Bin ? Replace(path_, original_, bytes) : WriteNew(path_, bytes);
    if (result != SettingsError::None)
        return result;
    if (!Matches(path_, bytes))
        return SettingsError::Write;

    // Only retire the exact file we loaded, after verifying the new settings.bin.
    if (source_ == Source::Old)
    {
        std::error_code ec;
        if (!Matches(old, original_) || !fs::remove(old, ec))
        {
            path_.clear();
            return SettingsError::Cleanup;
        }
    }
    source_ = Source::Bin;
    original_ = bytes;
    firmwareVersion_.clear();
    return SettingsError::None;
}
} // namespace viametric
