#pragma once

#include <array>
#include <cstdint>
#include <filesystem>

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
    Write
};

class RecorderSettingsFile
{
public:
    SettingsError Load(const std::filesystem::path& root, RecorderSettings& settings);
    SettingsError Save(const RecorderSettings& settings);

private:
    std::filesystem::path path_;
    bool creating_ = false;
    std::array<std::uint8_t, 256> original_{};
};
} // namespace viametric
