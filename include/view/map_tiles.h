#pragma once

#include <SDL3/SDL_render.h>

#include <chrono>
#include <future>
#include <list>
#include <memory>
#include <vector>

namespace viametric
{
class MapTiles
{
public:
    struct Id
    {
        int zoom, x, y;
        bool operator==(const Id&) const = default;
    };

    explicit MapTiles(SDL_Renderer* renderer);
    ~MapTiles();
    void SetRenderer(SDL_Renderer* renderer);
    void BeginFrame(size_t visibleTiles);
    bool Request(Id id);
    // Only Request promotes tiles. Drawing older zoom levels underneath
    // must not move them ahead of tiles needed by the current viewport.
    void VisitCached(auto&& draw) const
    {
        for (const auto& entry : entries_)
            if (entry.texture)
                draw(entry.id, entry.texture.get());
    }
    bool Failed() const { return failed_; }

private:
    struct Source;
    struct Entry
    {
        Id id;
        std::vector<unsigned char> pixels;
        std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture;
        std::chrono::steady_clock::time_point retry;
    };

    SDL_Renderer* renderer_;
    std::list<Entry> entries_;
    bool failed_ = false;
    std::unique_ptr<Source> source_;
    Id pendingId_{};
    std::future<std::vector<unsigned char>> pending_;
};
} // namespace viametric
