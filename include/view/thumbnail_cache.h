#pragma once

#include <SDL3/SDL_render.h>

#include <future>
#include <list>
#include <memory>
#include <string>

namespace viametric
{
struct Recording;

class ThumbnailCache
{
public:
    explicit ThumbnailCache(SDL_Renderer* renderer) : renderer_(renderer) {}
    void BeginFrame(bool reset);
    SDL_Texture* Get(const Recording& item);

private:
    struct Entry
    {
        std::string path;
        std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture;
    };

    SDL_Renderer* renderer_;
    std::list<Entry> entries_;
    std::future<std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>> pending_;
    std::string pendingPath_;
};
} // namespace viametric
