#pragma once

#include <cstdint>
#include <future>
#include <string>
#include <vector>

namespace viametric
{
enum class RecordingType { Normal, Manual, Event, Parking, Photo };

struct Recording
{
    RecordingType type;
    std::string filename;
    std::string timestamp;
    std::uintmax_t bytes;
    std::string path;
};

struct Recordings
{
    std::vector<Recording> videos;
    std::vector<Recording> events;
    std::vector<Recording> photos;
    bool readError = false;
};

Recordings FindRecordings(const std::string& root);

class RecordingList
{
public:
    void Update(const std::string& root);
    void Refresh();
    const std::string& Root() const { return root_; }
    bool Loading() const { return !root_.empty() && (pending_ || scan_.valid()); }
    const Recordings& Items() const { return items_; }

private:
    std::string root_;
    Recordings items_;
    std::future<Recordings> scan_;
    bool pending_ = false;
};
} // namespace viametric
