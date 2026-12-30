#include "model/recordings.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <functional>
#include <utility>

namespace viametric
{
namespace
{
namespace fs = std::filesystem;

std::string Timestamp(const std::string& stem)
{
    // DJ4 filenames encode local start time as YYMMDDhhmmss.
    if (stem.size() != 12 || stem.find_first_not_of("0123456789") != std::string::npos)
        return {};
    auto pair = [&](int i) { return (stem[i] - '0') * 10 + (stem[i + 1] - '0'); };
    const auto date = std::chrono::year(2000 + pair(0)) / pair(2) / pair(4);
    if (!date.ok() || pair(6) >= 24 || pair(8) >= 60 || pair(10) >= 60)
        return {};
    return "20" + stem.substr(0, 2) + "-" + stem.substr(2, 2) + "-" + stem.substr(4, 2) +
           " " + stem.substr(6, 2) + ":" + stem.substr(8, 2) + ":" + stem.substr(10, 2);
}

bool MatchesExtension(const fs::path& path, RecordingType type)
{
    auto extension = path.extension().u8string();
    for (auto& c : extension)
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    if (type == RecordingType::Photo)
        return extension == u8".jpg" || extension == u8".jpeg";
    return extension == u8".mov" || extension == u8".mp4";
}

void ScanFolder(const fs::path& path, RecordingType type, Recordings& result)
{
    std::error_code ec;
    const auto status = fs::symlink_status(path, ec);
    if (status.type() == fs::file_type::not_found)
        return;
    if (!fs::is_directory(status))
    {
        result.readError = true;
        return;
    }

    auto& items = type == RecordingType::Photo ? result.photos : result.videos;
    for (fs::directory_iterator it(path, ec), end; !ec && it != end; it.increment(ec))
    {
        if (!MatchesExtension(it->path(), type))
            continue;
        std::error_code error;
        if (!fs::is_regular_file(it->symlink_status(error)))
        {
            result.readError |= bool(error);
            continue;
        }
        const auto size = it->file_size(error);
        if (error)
        {
            result.readError = true;
            continue;
        }
        const auto utf8 = it->path().filename().u8string();
        std::string name(utf8.begin(), utf8.end());
        auto time = Timestamp(name.substr(0, name.rfind('.')));
        const auto file = it->path().u8string();
        items.push_back({type, std::move(name), std::move(time), size, {file.begin(), file.end()}});
    }
    result.readError |= bool(ec);
}
} // namespace

Recordings FindRecordings(const std::string& root)
{
    Recordings result;
    const fs::path path = std::u8string(root.begin(), root.end());
    std::error_code ec;
    if (root.empty() || !fs::is_directory(path, ec))
    {
        result.readError = true;
        return result;
    }
    ScanFolder(path / "NORMAL", RecordingType::Normal, result);
    ScanFolder(path / "MANUAL", RecordingType::Manual, result);
    ScanFolder(path / "EVENT", RecordingType::Event, result);
    ScanFolder(path / "PARKING", RecordingType::Parking, result);
    ScanFolder(path / "PICTURE", RecordingType::Photo, result);

    auto sortByTime = [](std::vector<Recording>& items, auto compare) {
        std::sort(items.begin(), items.end(), [compare](const Recording& a, const Recording& b) {
            if (a.timestamp.empty() != b.timestamp.empty())
                return !a.timestamp.empty();
            if (a.timestamp != b.timestamp)
                return compare(a.timestamp, b.timestamp);
            if (a.filename != b.filename)
                return a.filename < b.filename;
            return a.type < b.type;
        });
    };
    sortByTime(result.videos, std::less<>{});
    sortByTime(result.photos, std::greater<>{});
    for (const auto& video : result.videos)
        if (video.type == RecordingType::Event || video.type == RecordingType::Parking)
            result.events.push_back(video);
    return result;
}

void RecordingList::Refresh()
{
    items_ = {};
    pending_ = true;
}

void RecordingList::Update(const std::string& root)
{
    if (root_ != root)
    {
        root_ = root;
        Refresh();
    }
    // Let an old scan finish without blocking the UI or publishing stale results.
    if (scan_.valid())
    {
        if (scan_.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;
        auto result = scan_.get();
        if (!pending_)
            items_ = std::move(result);
    }
    if (pending_ && !root_.empty())
        scan_ = std::async(std::launch::async, FindRecordings, root_);
    pending_ = false;
}
} // namespace viametric
