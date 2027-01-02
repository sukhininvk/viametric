#include "view/theme.h"

#include <SDL3/SDL.h>

#ifdef SDL_PLATFORM_WINDOWS
#include <string>
#elif defined(SDL_PLATFORM_MACOS)
#include <CoreText/CoreText.h>
#include <limits.h>
#else
#include <fontconfig/fontconfig.h>
#endif

namespace viametric::ui
{
namespace
{
bool SupportsInterface(ImFont& font)
{
    for (ImWchar c = ' '; c <= '~'; ++c)
        if (!font.IsGlyphInFont(c))
            return false;
    for (ImWchar c = 0x0410; c <= 0x044F; ++c) // А–Я and а–я
        if (!font.IsGlyphInFont(c))
            return false;
    return font.IsGlyphInFont(0x0401) && font.IsGlyphInFont(0x0451); // Ё and ё
}

bool TryFont(ImFontAtlas& fonts, const char* path, int face = 0, float scale = 1.0f)
{
    ImFontConfig config;
    config.Flags |= ImFontFlags_NoLoadError;
    config.FontNo = face;
    config.ExtraSizeScale = scale;
    ImFont* font = fonts.AddFontFromFileTTF(path, theme::fontSize, &config);
    if (!font)
        return false;
    if (SupportsInterface(*font))
        return true;
    fonts.RemoveFont(font);
    return false;
}

#ifdef SDL_PLATFORM_MACOS
bool TrySystemFont(ImFontAtlas& fonts, CTFontRef font)
{
    if (!font)
        return false;
    auto url = static_cast<CFURLRef>(CTFontCopyAttribute(font, kCTFontURLAttribute));
    CFRelease(font);
    if (!url)
        return false;
    UInt8 path[PATH_MAX];
    const bool found = CFURLGetFileSystemRepresentation(url, true, path, sizeof(path));
    CFRelease(url);
    return found && TryFont(fonts, reinterpret_cast<const char*>(path));
}
#endif
} // namespace

bool LoadInterfaceFont(ImFontAtlas& fonts)
{
#ifdef SDL_PLATFORM_WINDOWS
    const char* root = SDL_getenv("SYSTEMROOT");
    if (!root)
        return false;
    const std::string directory = std::string(root) + "/Fonts/";
    // ImGui sizes by ascent + descent. Fit a 14 px Segoe em in the 15 px UI line.
    return TryFont(fonts, (directory + "SegUIVar.ttf").c_str(), 0, 1.24f) ||
           TryFont(fonts, (directory + "segoeui.ttf").c_str(), 0, 1.24f) ||
           TryFont(fonts, (directory + "tahoma.ttf").c_str()) ||
           TryFont(fonts, (directory + "arial.ttf").c_str());
#elif defined(SDL_PLATFORM_MACOS)
    return TrySystemFont(fonts, CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, theme::fontSize, CFSTR("ru"))) ||
           TrySystemFont(fonts, CTFontCreateWithName(CFSTR("ArialMT"), theme::fontSize, nullptr));
#else
    FcPattern* pattern = FcNameParse(reinterpret_cast<const FcChar8*>("sans-serif:lang=ru:scalable=true"));
    if (!pattern)
        return false;
    FcConfigSubstitute(nullptr, pattern, FcMatchPattern);
    FcDefaultSubstitute(pattern);
    FcResult result;
    FcFontSet* matches = FcFontSort(nullptr, pattern, FcFalse, nullptr, &result);
    FcPatternDestroy(pattern);
    if (!matches)
        return false;

    bool loaded = false;
    for (int i = 0; i < matches->nfont && !loaded; ++i)
    {
        FcPattern* match = matches->fonts[i];
        FcChar8* file = nullptr;
        if (FcPatternGetString(match, FC_FILE, 0, &file) != FcResultMatch)
            continue;
        const char* path = reinterpret_cast<const char*>(file);
        const char* ext = SDL_strrchr(path, '.');
        if (!ext || (SDL_strcasecmp(ext, ".ttf") && SDL_strcasecmp(ext, ".ttc") &&
                     SDL_strcasecmp(ext, ".otf") && SDL_strcasecmp(ext, ".otc")))
            continue;
        int index = 0;
        FcPatternGetInteger(match, FC_INDEX, 0, &index);
        // The upper bits identify a variable font instance, not a collection face.
        loaded = TryFont(fonts, path, index & 0xffff);
    }
    FcFontSetDestroy(matches);
    return loaded;
#endif
}
} // namespace viametric::ui
