#include "model/recordings.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace
{
namespace fs = std::filesystem;
using namespace viametric;

void Check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

struct TestCard
{
    fs::path root = "recordings-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    TestCard() { Check(fs::create_directory(root), "create test card"); }
    ~TestCard()
    {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    void Add(const fs::path& relative)
    {
        fs::create_directories((root / relative).parent_path());
        Check(bool(std::ofstream(root / relative, std::ios::binary) << "test"), "write test file");
    }
};

void Wait(RecordingList& list, const std::string& root)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (list.Loading() && std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        list.Update(root);
    }
    Check(!list.Loading(), "scan timed out");
}

void TestRecordings()
{
    TestCard card;
    const auto root = card.root.string();
    Check(!FindRecordings(root).readError, "missing optional folders");
    card.Add("NORMAL/261228063942.MOV");
    card.Add("NORMAL/230229010101.mov");
    card.Add("MANUAL/240229010101.Mp4");
    card.Add("EVENT/261228063942.mov");
    card.Add("PARKING/261230182104.MOV");
    card.Add("PICTURE/261221175913.JPG");
    card.Add(u8"PICTURE/\u0444\u043e\u0442\u043e.jpeg");
    card.Add("SYSTEM/ignored.mov");
    card.Add("NORMAL/ignored.nmea");
    card.Add("NORMAL/nested.mov/ignored.mov");
    card.Add("PICTURE/ignored.mov");
    const auto items = FindRecordings(root);
    Check(!items.readError && items.videos.size() == 5, "video filter");
    Check(items.videos[0].type == RecordingType::Manual && items.videos[0].timestamp == "2024-02-29 01:01:01",
          "oldest video first, including leap day");
    Check(items.videos[1].type == RecordingType::Normal && items.videos[2].type == RecordingType::Event,
          "keep matching filenames in different folders");
    Check(fs::equivalent(items.videos[1].path, card.root / "NORMAL/261228063942.MOV") &&
          fs::equivalent(items.videos[2].path, card.root / "EVENT/261228063942.mov"),
          "previews use the correct source for matching filenames");
    Check(items.videos[3].timestamp == "2026-12-30 18:21:04" && items.videos[3].bytes == 4, "latest dated video");
    Check(items.videos.back().timestamp.empty(), "invalid date sorted last");
    Check(items.events.size() == 2 && items.events[0].type == RecordingType::Event &&
          items.events[1].type == RecordingType::Parking, "events in chronological order");
    Check(items.photos.size() == 2 && items.photos[1].filename == "\xD1\x84\xD0\xBE\xD1\x82\xD0\xBE.jpeg",
          "UTF-8 photo name");

    TestCard other;
    other.Add("NORMAL/clip.mov");
    other.Add("EVENT");
    RecordingList list;
    list.Update(root);
    list.Update(other.root.string());
    Wait(list, other.root.string());
    Check(list.Items().readError && list.Items().videos.size() == 1 &&
          list.Items().videos.front().filename == "clip.mov", "ignore old scan and retain readable files");
    other.Add("MANUAL/new.mov");
    list.Refresh();
    Wait(list, other.root.string());
    Check(list.Items().videos.size() == 2, "manual refresh");
    list.Update("");
    Check(list.Items().videos.empty() && !list.Loading(), "card removal clears results");
}
} // namespace

int main()
{
    try
    {
        TestRecordings();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
