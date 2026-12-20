#include "localization.h"

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include <memory>

namespace viametric
{
void Localization::Load(const std::string& directory)
{
    strings_.clear();
    if (!LoadFile(directory + "/en.json"))
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Cannot read %s/en.json", directory.c_str());

    // Overlay the first supported language, keeping English for missing keys.
    SDL_Locale** locales = SDL_GetPreferredLocales(nullptr);
    if (!locales)
        return;

    for (int i = 0; locales[i]; ++i)
    {
        const std::string language = locales[i]->language;
        if (language == "en")
            break;
        if (language.empty() || language.find_first_not_of("abcdefghijklmnopqrstuvwxyz") != std::string::npos)
            continue;
        if (LoadFile(directory + "/" + language + ".json"))
            break;
    }
    SDL_free(locales);
}

bool Localization::LoadFile(const std::string& path)
{
    size_t size = 0;
    std::unique_ptr<char, decltype(&SDL_free)> data(
        static_cast<char*>(SDL_LoadFile(path.c_str(), &size)), SDL_free);
    if (!data)
        return false;

    const auto json = nlohmann::json::parse(data.get(), data.get() + size, nullptr, false);
    if (!json.is_object())
        return false;

    bool loaded = false;
    for (const auto& [key, value] : json.items())
    {
        if (!value.is_string())
            continue;
        const auto& text = value.get_ref<const std::string&>();
        if (text.empty() || text.find('\0') != std::string::npos)
            continue;
        strings_.insert_or_assign(key, text);
        loaded = true;
    }
    return loaded;
}

const char* Localization::Get(const char* key) const
{
    const auto it = strings_.find(key);
    return it == strings_.end() ? key : it->second.c_str();
}
} // namespace viametric
