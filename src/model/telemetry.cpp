#include "model/telemetry.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string_view>

namespace viametric
{
namespace
{
using View = std::string_view;
constexpr int maxSpeedKmh = 500;

template<class T>
bool Number(View field, T& value, auto... format)
{
    while (field.starts_with(' '))
        field.remove_prefix(1);
    if (field.empty())
        return false;
    const auto end = field.data() + field.size();
    const auto result = std::from_chars(field.data(), end, value, format...);
    return result.ec == std::errc{} && result.ptr == end;
}

View TakeField(View& line)
{
    const auto comma = line.find(',');
    const auto field = line.substr(0, comma);
    line = comma == View::npos ? View{} : line.substr(comma + 1);
    return field;
}

bool ValidRmc(View line)
{
    const auto star = line.find('*');
    unsigned checksum = 0;
    if (star == View::npos || star + 3 != line.size() || !Number(line.substr(star + 1), checksum, 16))
        return false;
    for (char c : line.substr(1, star - 1))
        checksum ^= static_cast<unsigned char>(c);
    return checksum == 0;
}

std::optional<int> RmcSpeed(View line)
{
    if (!ValidRmc(line))
        return {};
    TakeField(line); // $GPRMC
    TakeField(line); // UTC
    if (TakeField(line) != "A")
        return {};
    for (int i = 0; i < 4; ++i)
        TakeField(line); // latitude, N/S, longitude, E/W
    double knots;
    if (!Number(TakeField(line), knots) || !(knots >= 0 && knots * 1.852 <= maxSpeedKmh))
        return {};
    return int(std::round(knots * 1.852));
}

std::optional<int> RecorderSpeed(View fields)
{
    // DJ4 writes integer km/h in field 12. The RMC value can lose leading
    // zeros in its fractional part (e.g. 28.077 knots becomes 28.77).
    for (int i = 1; i < 12; ++i)
        TakeField(fields);
    const auto speed = TakeField(fields);
    unsigned value;
    if (!speed.starts_with("0x") || !Number(speed.substr(2), value, 16) || value > maxSpeedKmh)
        return {};
    return int(value);
}

std::optional<Acceleration> ReadAcceleration(View fields)
{
    Acceleration values;
    for (auto& value : values)
        if (!Number(TakeField(fields), value) || !std::isfinite(value))
            return {};
    return values;
}
} // namespace

std::optional<int> Telemetry::SpeedAt(double seconds) const
{
    const double index = seconds * blocksPerSecond;
    if (!(index >= 0 && index < blocks.size()))
        return {};
    return blocks[size_t(index)].speedKmh;
}

std::optional<Acceleration> Telemetry::AccelerationAt(double seconds) const
{
    const double index = seconds * samplesPerSecond;
    constexpr auto count = TelemetryBlock::sampleCount;
    if (!(index >= 0 && index < blocks.size() * count))
        return {};
    return blocks[size_t(index) / count].samples[size_t(index) % count];
}

Telemetry ParseTelemetry(std::istream& input)
{
    Telemetry data;
    std::string line;
    size_t sample = 0;
    while (std::getline(input, line))
    {
        if (line.ends_with('\r'))
            line.pop_back();
        View fields = line;
        const auto type = TakeField(fields);
        if (type == "$GTRIP")
        {
            std::uint32_t id;
            if (Number(fields, id, 16))
                data.trip = id;
        }
        else if (type == "$GPRMC")
        {
            // Even a void fix with a bad checksum occupies half a second.
            // Never merge duplicate timestamps or compress gaps in a clip.
            data.blocks.emplace_back().speedKmh = RmcSpeed(line);
            sample = 0;
        }
        else if (!data.blocks.empty())
        {
            auto& block = data.blocks.back();
            if (type == "$JKOPT" && block.speedKmh)
            {
                if (const auto speed = RecorderSpeed(fields))
                    block.speedKmh = speed;
            }
            else if (type == "$GSENS" && sample < block.samples.size())
            {
                auto& reading = block.samples[sample++];
                reading = ReadAcceleration(fields);
                if (reading)
                    for (float value : *reading)
                        data.peakG = std::max(data.peakG, std::abs(value));
            }
        }
    }
    return data;
}

Telemetry LoadTelemetry(const std::string& videoPath)
{
    namespace fs = std::filesystem;
    const fs::path video = std::u8string(videoPath.begin(), videoPath.end());
    const auto folder = video.parent_path();
    auto path = folder.parent_path() / "SYSTEM" / "NMEA" / folder.filename() / video.filename();
    path.replace_extension(".NMEA");
    std::error_code ec;
    auto status = fs::symlink_status(path, ec);
    if (status.type() == fs::file_type::not_found)
    {
        path.replace_extension(".nmea");
        status = fs::symlink_status(path, ec);
    }
    if (!fs::is_regular_file(status) || fs::file_size(path, ec) > 2 * 1024 * 1024)
        return {};
    std::ifstream input(path, std::ios::binary);
    return ParseTelemetry(input);
}
} // namespace viametric
