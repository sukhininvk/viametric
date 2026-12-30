#pragma once

#include <string>
#include <vector>

namespace viametric
{
struct RemovableDrive
{
    std::string root;
    std::string displayName;
    std::string volumeId;
};

std::vector<RemovableDrive> FindRemovableDrives();

class RemovableDrives
{
public:
    void Update(std::vector<RemovableDrive> drives);
    const std::vector<RemovableDrive>& Items() const { return drives_; }
    void Select(const RemovableDrive& drive) { selectedRoot_ = drive.root; }
    void ClearSelection() { selectedRoot_.clear(); }
    const RemovableDrive* Selected() const;

private:
    std::vector<RemovableDrive> drives_;
    std::string selectedRoot_;
};
} // namespace viametric
