#include "view/map_tiles.h"

#include <SDL3/SDL_filesystem.h>
#include <curl/curl.h>
#include <sqlite3.h>

#define STBI_ONLY_PNG
#define STBI_MAX_DIMENSIONS 256
#define STBI_NO_STDIO
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <algorithm>
#include <atomic>
#include <ctime>
#include <string>

namespace viametric
{
namespace
{
using Bytes = std::vector<unsigned char>;
using Clock = std::chrono::steady_clock;
constexpr size_t maxBytes = 512 * 1024;
constexpr int lifetime = 7 * 24 * 60 * 60;

SDL_Texture* Upload(SDL_Renderer* renderer, const Bytes& pixels)
{
    if (pixels.empty())
        return nullptr;
    SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, 256, 256);
    if (texture && !SDL_UpdateTexture(texture, nullptr, pixels.data(), 256 * 4))
    {
        SDL_DestroyTexture(texture);
        return nullptr;
    }
    return texture;
}

Bytes Decode(const Bytes& png)
{
    if (png.empty() || png.size() > maxBytes)
        return {};
    int w, h;
    std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(png.data(), int(png.size()), &w, &h, nullptr, 4), stbi_image_free);
    if (!pixels || w != 256 || h != 256)
        return {};
    return Bytes(pixels.get(), pixels.get() + w * h * 4);
}

size_t Receive(char* data, size_t size, size_t count, void* output)
{
    auto& bytes = *static_cast<Bytes*>(output);
    const size_t length = size * count;
    if (length > maxBytes - bytes.size())
        return 0;
    bytes.insert(bytes.end(), data, data + length);
    return length;
}

int Cancel(void* context, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
{
    return static_cast<std::atomic_bool*>(context)->load() ? 1 : 0;
}

sqlite3* OpenCache()
{
    std::unique_ptr<char, decltype(&SDL_free)> folder(SDL_GetPrefPath("Viametric", "Viametric"), SDL_free);
    if (!folder)
        return nullptr;
    sqlite3* db = nullptr;
    if (sqlite3_open((std::string(folder.get()) + "osm.sqlite3").c_str(), &db) == SQLITE_OK &&
        sqlite3_exec(db, "CREATE TABLE IF NOT EXISTS tiles (key TEXT PRIMARY KEY, saved INTEGER, etag TEXT, png BLOB);"
                         "DELETE FROM tiles WHERE saved < unixepoch('now','-30 days');",
                     nullptr, nullptr, nullptr) == SQLITE_OK)
        return db;
    sqlite3_close(db);
    return nullptr;
}

auto Prepare(sqlite3* db, const char* sql, const std::string& key)
{
    sqlite3_stmt* stmt = nullptr;
    if (db && sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK)
        sqlite3_bind_text(stmt, 1, key.c_str(), -1, SQLITE_TRANSIENT);
    return std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>(stmt, sqlite3_finalize);
}
} // namespace

// At most one background task uses the connection and cache at any time.
struct MapTiles::Source
{
    std::atomic_bool cancel = false;
    bool opened = false;
    bool initialized = false;
    sqlite3* db = nullptr;
    CURL* curl = nullptr;

    ~Source()
    {
        sqlite3_close(db);
        if (curl)
            curl_easy_cleanup(curl);
        if (initialized)
            curl_global_cleanup();
    }

    Bytes Load(const std::string& key)
    {
        if (!opened)
        {
            opened = true;
            db = OpenCache();
            initialized = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
            if (initialized)
                curl = curl_easy_init();
        }
        const auto now = std::time(nullptr);
        Bytes cached;
        std::string etag;
        auto read = Prepare(db, "SELECT saved, etag, png FROM tiles WHERE key = ?", key);
        if (read && sqlite3_step(read.get()) == SQLITE_ROW)
        {
            const int size = sqlite3_column_bytes(read.get(), 2);
            const auto* data = static_cast<const unsigned char*>(sqlite3_column_blob(read.get(), 2));
            if (data && size > 0 && size <= maxBytes)
                cached.assign(data, data + size);
            if (sqlite3_column_int64(read.get(), 0) + lifetime > now)
            {
                auto pixels = Decode(cached);
                if (!pixels.empty())
                    return pixels;
                cached.clear();
            }
            if (const auto* value = sqlite3_column_text(read.get(), 1))
                etag = reinterpret_cast<const char*>(value);
        }
        read.reset();
        if (!curl)
            return Decode(cached);

        Bytes png;
        const std::string url = "https://tile.openstreetmap.org/" + key + ".png";
        std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(nullptr, curl_slist_free_all);
        if (!cached.empty() && !etag.empty() && etag.find_first_of("\r\n") == std::string::npos)
            headers.reset(curl_slist_append(nullptr, ("If-None-Match: " + etag).c_str()));
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers.get());
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "Viametric/1.0 (+https://github.com/sukhininvk/viametric)");
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 3000L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 6000L);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, Cancel);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &cancel);
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, Receive);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &png);
        long status = 0;
        if (curl_easy_perform(curl) == CURLE_OK)
            curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        if (status == 304)
            png = std::move(cached);
        else if (status == 200)
        {
            curl_header* header = nullptr;
            etag = curl_easy_header(curl, "ETag", 0, CURLH_HEADER, -1, &header) == CURLHE_OK ? header->value : "";
        }
        else
            return Decode(cached);

        auto pixels = Decode(png);
        if (pixels.empty())
            return Decode(cached);
        auto write = Prepare(db, "INSERT OR REPLACE INTO tiles VALUES (?, ?, ?, ?)", key);
        if (write)
        {
            sqlite3_bind_int64(write.get(), 2, now);
            sqlite3_bind_text(write.get(), 3, etag.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_blob(write.get(), 4, png.data(), int(png.size()), SQLITE_TRANSIENT);
            sqlite3_step(write.get());
        }
        return pixels;
    }
};

MapTiles::MapTiles(SDL_Renderer* renderer) : renderer_(renderer), source_(std::make_unique<Source>()) {}

MapTiles::~MapTiles()
{
    source_->cancel = true;
    // The future joins before its source is destroyed.
}

void MapTiles::SetRenderer(SDL_Renderer* renderer)
{
    // SDL textures belong to one renderer. Keep the decoded tiles and the
    // in-flight request when moving the map between native windows.
    if (renderer_ == renderer)
        return;
    renderer_ = renderer;
    for (auto& entry : entries_)
        entry.texture.reset(Upload(renderer_, entry.pixels));
}

void MapTiles::BeginFrame(size_t visibleTiles)
{
    failed_ = false;
    // Retain the previous viewport while a full new level is loading.
    const size_t capacity = std::max<size_t>(96, 2 * visibleTiles);
    while (entries_.size() > capacity)
        entries_.pop_back();
    if (!pending_.valid() || pending_.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return;

    auto pixels = pending_.get();
    auto* texture = Upload(renderer_, pixels);
    entries_.push_front({pendingId_, std::move(pixels), {texture, SDL_DestroyTexture},
                         Clock::now() + std::chrono::minutes(1)});
}

bool MapTiles::Request(Id id)
{
    auto found = std::find_if(entries_.begin(), entries_.end(), [&](const Entry& entry) { return entry.id == id; });
    if (found != entries_.end())
    {
        if (found->texture || found->retry > Clock::now())
        {
            entries_.splice(entries_.begin(), entries_, found);
            failed_ |= !found->texture;
            return bool(found->texture);
        }
        entries_.erase(found);
    }
    // Panning and zooming never build up a queue of stale requests.
    if (!pending_.valid())
    {
        pendingId_ = id;
        const auto key = std::to_string(id.zoom) + "/" + std::to_string(id.x) + "/" + std::to_string(id.y);
        pending_ = std::async(std::launch::async, &Source::Load, source_.get(), key);
    }
    return false;
}
} // namespace viametric
