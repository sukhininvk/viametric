#pragma once

#include <array>
#include <cstdint>
#include <istream>
#include <optional>
#include <string>
#include <vector>

namespace viametric
{
using Acceleration = std::array<float, 3>;

struct GpsPosition
{
    double latitude;
    double longitude;
    bool operator==(const GpsPosition&) const = default;
};

struct MapFix
{
    GpsPosition position;
    std::optional<double> courseDegrees; // Clockwise from north.
};

struct TelemetryBlock
{
    static constexpr int sampleCount = 5;
    std::optional<GpsPosition> position;
    std::optional<double> courseDegrees;
    std::optional<int> speedKmh;
    std::array<std::optional<Acceleration>, sampleCount> samples;
};

struct Telemetry
{
    static constexpr int blocksPerSecond = 2;
    static constexpr int samplesPerSecond = blocksPerSecond * TelemetryBlock::sampleCount;
    std::optional<std::uint32_t> trip;
    float peakG = 0;
    std::vector<TelemetryBlock> blocks;

    std::optional<int> SpeedAt(double seconds) const;
    std::optional<GpsPosition> PositionAt(double seconds) const;
    std::optional<MapFix> InterpolatedFixAt(double seconds) const;
    std::optional<GpsPosition> InterpolatedPositionAt(double seconds) const;
    std::optional<Acceleration> AccelerationAt(double seconds) const;
};

Telemetry ParseTelemetry(std::istream& input);
Telemetry LoadTelemetry(const std::string& videoPath);
} // namespace viametric
