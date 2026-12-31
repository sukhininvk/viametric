#include "model/telemetry.h"

#include <cmath>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace
{
using namespace viametric;

void Check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void TestTelemetry()
{
    const std::string moving = "$GPRMC,120000.00,A,5100.00000,N,00100.00000,E,28.77,22.0,010126,,,A*66\r\n";
    const std::string speed = "$JKOPT,0x1a,0x01,0x01,0x15,0x00,0x00,0x01,0x01,0x01,0x01,0x0016,0x0034,0\r\n";
    std::istringstream input("$GTRIP,01abc123\r\n" + moving + speed +
        "$GSENS, 0.123,-0.015,-1.023\r\n"
        "$GSENS,invalid,0,0\n"
        "$GSENS,0, 0.250,0\n"
        "$GSENS,nan,0,0\n"
        "$GSENS,0,0,1\n"
        "$GSENS,0,0,2\n"
        "$GPRMC,,V,,,,,,,,,,N*79\n" + speed +
        "$GSENS, 0.5,0,0\n" + moving +
        "$JKOPT,broken\n"
        "$GPRMC,120001.00,A,5100.00000,N,00100.00000,E,0.0,0.0,010126,,,A*5d\n"
        "$GPRMC,120001.00,A,5100.00000,N,00100.00000,E,0.0,0.0,010126,,,A*00");
    const auto data = ParseTelemetry(input);
    Check(data.trip == 0x01abc123 && data.blocks.size() == 5, "trip and duplicate fixes");
    Check(data.SpeedAt(0) == 52 && data.SpeedAt(0.499) == 52, "prefer integer km/h");
    Check(!data.SpeedAt(0.5) && data.SpeedAt(1) == 53, "void fix and RMC fallback");
    Check(data.SpeedAt(1.5) == 0 && !data.SpeedAt(2), "stationary and bad checksum");
    const auto position = data.PositionAt(0.499);
    Check(position && position->latitude == 51 && position->longitude == 1, "RMC coordinates");
    Check(!data.PositionAt(-1) && !data.PositionAt(0.5) && data.PositionAt(1) &&
          !data.PositionAt(2) && !data.PositionAt(2.5), "GPS gaps and clip bounds");
    Check(data.AccelerationAt(0) == Acceleration{0.123f, -0.015f, -1.023f}, "signed axes");
    Check(!data.AccelerationAt(0.1) && data.AccelerationAt(0.2) == Acceleration{0, 0.25f, 0},
          "preserve sample index on parse errors");
    Check(!data.AccelerationAt(0.3) && data.AccelerationAt(0.49) == Acceleration{0, 0, 1}, "finite values");
    Check(data.AccelerationAt(0.5) == Acceleration{0.5f, 0, 0} && !data.AccelerationAt(0.6),
          "independent accelerometer during GPS loss");
    Check(!data.AccelerationAt(-1) && !data.SpeedAt(2.5) && !data.AccelerationAt(2.5), "outside clip");
    std::istringstream header("$GTRIP,00000000\n");
    Check(ParseTelemetry(header).blocks.empty(), "header only");
    Check(LoadTelemetry("absent/NORMAL/clip.MOV").blocks.empty(), "missing sidecar");
}

std::string Rmc(const std::string& fields, const std::string& course = "0.0")
{
    const std::string body = "GPRMC,120000.00,A," + fields + "," + course + ",010126,,,A";
    unsigned checksum = 0;
    for (char c : body)
        checksum ^= c;
    constexpr char hex[] = "0123456789ABCDEF";
    return "$" + body + "*" + hex[checksum >> 4] + hex[checksum & 15] + "\n";
}

void TestCoordinates()
{
    auto read = [](const std::string& fields) {
        std::istringstream input(Rmc(fields));
        return ParseTelemetry(input);
    };
    const auto south = read("3330.000,S,07015.000,W,");
    const auto point = south.PositionAt(0);
    Check(point && point->latitude == -33.5 && point->longitude == -70.25 && !south.SpeedAt(0),
          "degrees and minutes without speed");
    for (const auto* fields : {"3360.0,S,07015.0,W,1", "9000.1,N,00000.0,E,1", "0000,N,18001,W,1",
                               "1234,N,00234,N,1", "0000,N,1234,E,1", "0nan,N,00100,E,1"})
    {
        const auto data = read(fields);
        Check(!data.PositionAt(0) && data.SpeedAt(0) == 2, "invalid position preserves speed");
    }
}

void TestCourse()
{
    const auto west = Rmc("4800.000,N,13500.000,E,12", "350.0");
    const auto east = Rmc("4800.003,N,13500.000,E,12", "10.0");
    const auto stop = Rmc("4800.004,N,13500.000,E,0", "160.0");
    std::istringstream input(west + west + east + east + west + west + stop + stop +
                             "$GPRMC,,V,,,,,,,,,,N*79\n" + stop);
    const auto data = ParseTelemetry(input);
    auto course = [&](double t) { return data.InterpolatedFixAt(t).value().courseDegrees; };
    Check(course(0) == 350 && course(0.25) == 355 && course(0.5) == 0 && course(0.75) == 5,
          "clockwise through north across repeated fixes");
    Check(course(1.25) == 5 && course(1.5) == 0 && course(1.75) == 355, "counterclockwise through north");
    Check(course(3.5) == 350 && course(3) == 350, "hold last moving course at rest");
    Check(!data.InterpolatedFixAt(4) && course(4.5) == 160, "reset orientation across gaps");
    Check(course(0.25) == 355 && course(0.25) == 355, "seek and pause preserve interpolated course");

    const auto unknown = Rmc("4800.000,N,13500.000,E,12", "nan");
    std::istringstream fallback(unknown + "$JKOPT,0,0,0,0,0,0,0,0,0,0,0x010e,0x0016,0\n");
    Check(ParseTelemetry(fallback).blocks.front().courseDegrees == 270, "JKOPT fallback");
    std::istringstream invalid(unknown + "$JKOPT,0,0,0,0,0,0,0,0,0,0,0xffff,0xffff,0\n");
    Check(!ParseTelemetry(invalid).blocks.front().courseDegrees, "invalid course is not north");
    std::istringstream jump(west + Rmc("4900.000,N,13500.000,E,12", "90.0"));
    Check(ParseTelemetry(jump).InterpolatedFixAt(0.49).value().courseDegrees == 350, "no rotation through jump");
}

void TestMapMotion()
{
    const GpsPosition start{48, 135};
    const GpsPosition end{48.0001, 135.0002};
    const GpsPosition jump{48.1, 135.2};
    Telemetry data;
    for (auto point : {start, start, end, end, jump, jump})
        data.blocks.emplace_back().position = point;
    data.blocks.emplace_back();
    data.blocks.emplace_back().position = start;

    // Query out of order as well as repeatedly, as during seeking and pause.
    for (double t : {0.75, 0.25, 0.5, 0.5, 0.0, 0.999, 1.0})
    {
        const auto p = data.InterpolatedPositionAt(t);
        Check(p && std::abs(p->latitude - (48 + t * 0.0001)) < 1e-10 &&
              std::abs(p->longitude - (135 + t * 0.0002)) < 1e-10, "continuous motion across repeated fixes");
    }
    Check(data.PositionAt(0.75) == start, "raw position remains unchanged");
    Check(data.InterpolatedPositionAt(1.99) == end && data.InterpolatedPositionAt(2) == jump,
          "no interpolation through navigation corrections");
    Check(data.InterpolatedPositionAt(2.99) == jump && !data.InterpolatedPositionAt(3.25) &&
          data.InterpolatedPositionAt(3.99) == start, "gap and final fix");
    Check(!data.InterpolatedPositionAt(-0.1) && !data.InterpolatedPositionAt(4), "outside clip");

    data.blocks[2].position = start;
    Check(data.InterpolatedPositionAt(0.49) == start, "hold during longer stops");
    data.blocks[0].position = GpsPosition{0, 179.9999};
    data.blocks[1].position = GpsPosition{0, -179.9999};
    const auto seam = data.InterpolatedPositionAt(0.25);
    Check(seam && std::abs(seam->longitude) == 180, "short path across antimeridian");
}
} // namespace

int main()
{
    try
    {
        TestTelemetry();
        TestCoordinates();
        TestMapMotion();
        TestCourse();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
