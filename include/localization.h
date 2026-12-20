#pragma once

#include <map>
#include <string>

namespace viametric
{
class Localization
{
public:
    void Load(const std::string& directory);
    const char* Get(const char* key) const;

private:
    bool LoadFile(const std::string& path);

    std::map<std::string, std::string, std::less<>> strings_;
};
} // namespace viametric
