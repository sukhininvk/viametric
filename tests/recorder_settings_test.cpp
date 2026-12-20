#include "model/recorder_settings.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace
{
namespace fs = std::filesystem;
using namespace viametric;
using Bytes = std::array<std::uint8_t, 256>;

void Check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

struct TestCard
{
    fs::path root = fs::current_path() /
        ("test-card-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::path path = root / "SYSTEM" / "settings.bin";

    TestCard()
    {
        Check(fs::create_directory(root), "create test card");
    }
    ~TestCard()
    {
        std::error_code ec;
        fs::remove(path, ec);
        fs::remove(path.parent_path(), ec);
        fs::remove(root, ec);
    }
    void Write(const Bytes& data, size_t size = 256)
    {
        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<const char*>(data.data()), size);
        file.close();
        Check(file.good(), "write fixture");
    }
    Bytes Read()
    {
        Bytes data{};
        std::ifstream file(path, std::ios::binary);
        file.read(reinterpret_cast<char*>(data.data()), data.size());
        Check(file.good() && file.peek() == EOF, "expected exactly 256 bytes");
        return data;
    }
};

void TestSettings()
{
    TestCard card;
    RecorderSettingsFile file;
    RecorderSettings draft{};
    Check(file.Load(card.root, draft) == SettingsError::None, "missing SYSTEM");
    Check(!fs::exists(card.path.parent_path()), "opening the dialog does not write");
    Check(draft == RecorderSettings{2,1,3,0,0,1,3,1,1,2,3,4}, "initial SP profile");
    Check(file.Save(draft) == SettingsError::None, "create unchanged defaults");
    const auto created = card.Read();
    Check(created[15] == 7 && created[8] != 0, "initial checksum and date");
    Check(file.Load(card.root, draft) == SettingsError::None, "reload created file");
    fs::remove(card.path);
    Check(file.Load(card.root, draft) == SettingsError::None, "missing file in SYSTEM");
    draft.quality = 0;
    Check(file.Save(draft) == SettingsError::None && card.Read()[0x19] == 0, "create edited profile");
    fs::remove(card.path);
    Check(file.Load(card.root, draft) == SettingsError::None, "prepare concurrent creation");
    card.Write(created);
    draft.quality = 3;
    Check(file.Save(draft) == SettingsError::Changed && card.Read() == created, "preserve concurrent file");

    // Settings blocks saved by DRIVE REVIEWER, plus markers in opaque bytes.
    Bytes first = {'S','E','T','D',12,0,0,26,12,20,21,37,48,27,0,7, 2,1,2,0,0,1,2,1,1,2,3,4};
    first[0x1c] = 0x55;
    first.back() = 0xaa;
    card.Write(first);
    Check(file.Load(card.root, draft) == SettingsError::None, "load SP");
    Check(draft == RecorderSettings{2,1,3,0,0,1,3,1,1,2,3,4}, "decode SP");
    Check(file.Save(draft) == SettingsError::None && card.Read() == first, "unchanged settings");

    const RecorderSettings last{1,0,1,2,1,2,5,0,0,3,1,2};
    Check(file.Save(last) == SettingsError::None, "save LP");
    const auto saved = card.Read();
    Bytes expected = {'S','E','T','D',12,0,0,0,0,0,0,0,0,27,0,4, 1,0,0,2,1,2,4,0,0,3,1,2};
    expected[0x1c] = 0x55;
    expected.back() = 0xaa;
    Check(saved[8] >= 1 && saved[8] <= 12 && saved[9] >= 1 && saved[9] <= 31 &&
          saved[10] < 24 && saved[11] < 60 && saved[12] < 60, "local timestamp");
    std::copy_n(saved.begin() + 7, 6, expected.begin() + 7);
    Check(saved == expected, "LP bytes, XOR and opaque data");
    Check(file.Load(card.root, draft) == SettingsError::None && draft == last, "reload LP");

    // The five differences between the last two samples cancel out in the XOR.
    const RecorderSettings xp{3,0,1,1,3,2,5,0,1,1,1,2};
    Check(file.Save(xp) == SettingsError::None, "save XP with unchanged checksum");
    const auto previous = card.Read();
    constexpr std::uint8_t xpBlock[] = {4, 3,0,0,1,3,2,4,0,1,1,1,2};
    Check(std::equal(std::begin(xpBlock), std::end(xpBlock), previous.begin() + 15), "XP bytes");
    Check(file.Load(card.root, draft) == SettingsError::None && draft == xp, "reload XP");
    draft.eventSensitivity = 6;
    Check(file.Save(draft) == SettingsError::Invalid && card.Read() == previous, "reject invalid edit");
    draft.eventSensitivity = 4;
    card.Write(saved);
    Check(file.Save(draft) == SettingsError::Changed && card.Read() == saved, "external change with same XOR");
    Check(std::distance(fs::directory_iterator(card.path.parent_path()), fs::directory_iterator{}) == 1,
          "no temporary file left");

    for (const int offset : {0, 4, 15})
    {
        auto invalid = first;
        invalid[offset] ^= 1;
        card.Write(invalid);
        Check(file.Load(card.root, draft) == SettingsError::Invalid, "invalid header or checksum");
        Check(file.Save(last) != SettingsError::None && card.Read() == invalid, "failed load blocks writes");
    }
    auto invalid = first;
    invalid[0x10] ^= 4;
    invalid[0x0f] ^= 4;
    card.Write(invalid);
    Check(file.Load(card.root, draft) == SettingsError::Invalid, "valid XOR but unsupported value");
    card.Write(first, 255);
    Check(file.Load(card.root, draft) == SettingsError::Invalid, "truncated file");
    card.Write(first);
    std::ofstream(card.path, std::ios::binary | std::ios::app).put('X');
    Check(file.Load(card.root, draft) == SettingsError::Invalid, "oversized file");
}
} // namespace

int main()
{
    try
    {
        TestSettings();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
