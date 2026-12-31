#include "model/telemetry.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <numbers>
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

// NMEA encodes degrees followed by two digits of minutes and a fraction.
std::optional<double> Coordinate(View field, View hemisphere, bool latitude)
{
    const size_t digits = latitude ? 2 : 3;
    const auto whole = field.substr(0, field.find('.'));
    if (whole.size() != digits + 2 || whole.find_first_not_of("0123456789") != View::npos || field.ends_with('.'))
        return {};
    int degrees;
    double minutes;
    if (!Number(field.substr(0, digits), degrees) ||
        !Number(field.substr(digits), minutes, std::chars_format::fixed) || minutes >= 60)
        return {};
    const double value = degrees + minutes / 60;
    if (value > (latitude ? 90 : 180))
        return {};
    if (hemisphere == (latitude ? "S" : "W"))
        return -value;
    if (hemisphere == (latitude ? "N" : "E"))
        return value;
    return {};
}

void ReadRmc(View line, TelemetryBlock& block)
{
    if (!ValidRmc(line))
        return;
    TakeField(line); // $GPRMC
    TakeField(line); // UTC
    if (TakeField(line) != "A")
        return;
    const auto lat = TakeField(line);
    const auto latitude = Coordinate(lat, TakeField(line), true);
    const auto lon = TakeField(line);
    const auto longitude = Coordinate(lon, TakeField(line), false);
    if (latitude && longitude)
        block.position = GpsPosition{*latitude, *longitude};
    double knots;
    if (Number(TakeField(line), knots) && knots >= 0 && knots * 1.852 <= maxSpeedKmh)
        block.speedKmh = int(std::round(knots * 1.852));
    double course;
    if (Number(TakeField(line), course) && course >= 0 && course <= 360)
        block.courseDegrees = course == 360 ? 0 : course;
}

void ReadRecorderMotion(View fields, TelemetryBlock& block)
{
    for (int i = 1; i < 11; ++i)
        TakeField(fields);
    const auto course = TakeField(fields);
    unsigned value;
    if (block.position && !block.courseDegrees && course.starts_with("0x") &&
        Number(course.substr(2), value, 16) && value < 360)
        block.courseDegrees = value;

    // DJ4 writes integer km/h in field 12. The RMC value can lose leading
    // zeros in its fractional part (e.g. 28.077 knots becomes 28.77).
    const auto speed = TakeField(fields);
    if (block.speedKmh && speed.starts_with("0x") && Number(speed.substr(2), value, 16) && value <= maxSpeedKmh)
        block.speedKmh = int(value);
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

std::optional<GpsPosition> Telemetry::PositionAt(double seconds) const
{
    const double index = seconds * blocksPerSecond;
    if (!(index >= 0 && index < blocks.size()))
        return {};
    return blocks[size_t(index)].position;
}

std::optional<GpsPosition> Telemetry::InterpolatedPositionAt(double seconds) const
{
    const auto fix = InterpolatedFixAt(seconds);
    if (!fix)
        return {};
    return fix->position;
}

std::optional<MapFix> Telemetry::InterpolatedFixAt(double seconds) const
{
    const auto from = PositionAt(seconds);
    if (!from)
        return {};

    const double index = seconds * blocksPerSecond;
    const MapFix current{*from, blocks[size_t(index)].courseDegrees};
    const auto sameFix = [&](size_t i) {
        return blocks[i].position == from && blocks[i].courseDegrees == current.courseDegrees;
    };
    // The DJ4 normally repeats a fix twice. Spread the motion across both
    // blocks, but never look more than a second ahead during a stop.
    size_t next = size_t(index) + 1;
    if (next < blocks.size() && sameFix(next))
        ++next;
    if (next >= blocks.size() || !blocks[next].position || sameFix(next))
        return current;
    size_t first = next - 1;
    if (first > 0 && sameFix(first - 1))
        --first;

    // A navigation correction can jump several kilometres in a single
    // update. Hold the last fix rather than panning across unrelated tiles.
    const auto& to = *blocks[next].position;
    const double dLon = std::remainder(to.longitude - from->longitude, 360.0);
    const double latitude = (from->latitude + to.latitude) * std::numbers::pi / 360;
    const double metres = 111320 * std::hypot(to.latitude - from->latitude, dLon * std::cos(latitude));
    if (metres > 100)
        return current;

    const double t = (index - first) / (next - first);
    auto course = current.courseDegrees;
    if (course && blocks[next].courseDegrees)
    {
        // Take the short arc across north, including when seeking backwards.
        const double turn = std::remainder(*blocks[next].courseDegrees - *course, 360.0);
        course = std::fmod(*course + t * turn + 360.0, 360.0);
    }
    return MapFix{{std::lerp(from->latitude, to.latitude, t),
                   std::remainder(from->longitude + t * dLon, 360.0)}, course};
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
            ReadRmc(line, data.blocks.emplace_back());
            sample = 0;
        }
        else if (!data.blocks.empty())
        {
            auto& block = data.blocks.back();
            if (type == "$JKOPT")
                ReadRecorderMotion(fields, block);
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
    // Resolve stopped fixes once in recording order so pause, replay and
    // seeking always show the same orientation. Never bridge a signal gap.
    std::optional<double> previous;
    for (auto& block : data.blocks)
    {
        if (!block.position)
            previous.reset();
        else
        {
            if (previous && (block.speedKmh == 0 || !block.courseDegrees))
                block.courseDegrees = previous;
            previous = block.courseDegrees;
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
