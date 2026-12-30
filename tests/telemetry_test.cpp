#include "model/telemetry.h"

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
} // namespace

int main()
{
    try
    {
        TestTelemetry();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
