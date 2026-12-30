#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>

namespace viametric
{
struct RecorderSettings
{
    int parkingDuration;
    int parkingOverwrite;
    int parkingSensitivity;
    int parkingStart;
    int parkingEnd;
    int audio;
    int eventSensitivity;
    int manualOverwrite;
    int eventOverwrite;
    int quality;
    int notificationVolume;
    int playbackVolume;

    bool operator==(const RecorderSettings&) const = default;
};

enum class SettingsError
{
    None,
    Read,
    Invalid,
    Changed,
    CardRemoved,
    Write,
    Cleanup
};

class RecorderSettingsFile
{
public:
    SettingsError Load(const std::filesystem::path& root, RecorderSettings& settings);
    SettingsError Save(const RecorderSettings& settings);
    const std::string& FirmwareVersion() const { return firmwareVersion_; }

private:
    enum class Source { Defaults, Bin, Old };
    std::filesystem::path path_;
    Source source_ = Source::Defaults;
    std::string firmwareVersion_;
    std::array<std::uint8_t, 256> original_{};
};
} // namespace viametric
