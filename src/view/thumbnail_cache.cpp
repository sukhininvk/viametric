#include "view/thumbnail_cache.h"
#include "model/recordings.h"

#include "video_frame.h"

#include <algorithm>
#include <chrono>
#include <utility>

namespace viametric
{
namespace
{
using video::Surface;
using video::Own;

SDL_Point PreviewSize(int width, int height)
{
    const double scale = std::min(192.0 / width, 108.0 / height);
    return {std::max(1, int(width * scale)), std::max(1, int(height * scale))};
}

Surface Decode(const std::string& path, bool photo)
{
    Surface empty(nullptr, SDL_DestroySurface);
    if (photo)
    {
        Surface source(SDL_LoadJPG(path.c_str()), SDL_DestroySurface);
        if (!source)
            return empty;
        const auto size = PreviewSize(source->w, source->h);
        return {SDL_ScaleSurface(source.get(), size.x, size.y, SDL_SCALEMODE_LINEAR), SDL_DestroySurface};
    }

    AVFormatContext* input = nullptr;
    if (avformat_open_input(&input, path.c_str(), av_find_input_format("mov"), nullptr) < 0)
        return empty;
    auto file = Own<avformat_close_input>(input);
    const AVCodec* codec = nullptr;
    const int stream = av_find_best_stream(input, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
    if (stream < 0)
        return empty;
    auto decoder = Own<avcodec_free_context>(avcodec_alloc_context3(codec));
    if (!decoder || avcodec_parameters_to_context(decoder.get(), input->streams[stream]->codecpar) < 0)
        return empty;
    decoder->thread_count = 1;
    decoder->max_pixels = 4096 * 2160;
    if (avcodec_open2(decoder.get(), codec, nullptr) < 0)
        return empty;

    auto packet = Own<av_packet_free>(av_packet_alloc());
    auto frame = Own<av_frame_free>(av_frame_alloc());
    if (!packet || !frame)
        return empty;
    // Bound work on damaged files and flush delayed frames on very short clips.
    for (int i = 0; i < 64 && av_read_frame(input, packet.get()) >= 0; ++i)
    {
        if (packet->stream_index == stream && avcodec_send_packet(decoder.get(), packet.get()) >= 0 &&
            avcodec_receive_frame(decoder.get(), frame.get()) == 0)
            return video::ScaleFrame(*frame, PreviewSize(frame->width, frame->height));
        av_packet_unref(packet.get());
    }
    if (avcodec_send_packet(decoder.get(), nullptr) >= 0 && avcodec_receive_frame(decoder.get(), frame.get()) == 0)
        return video::ScaleFrame(*frame, PreviewSize(frame->width, frame->height));
    return empty;
}
} // namespace

void ThumbnailCache::BeginFrame(bool reset)
{
    if (reset)
    {
        entries_.clear();
        pendingPath_.clear();
    }
    if (!pending_.valid() || pending_.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return;
    auto image = pending_.get();
    if (pendingPath_.empty())
        return;

    // SDL textures stay on the render thread. Cache failures too, until refresh.
    auto* texture = image ? SDL_CreateTextureFromSurface(renderer_, image.get()) : nullptr;
    entries_.push_front({std::move(pendingPath_), {texture, SDL_DestroyTexture}});
    if (entries_.size() > 96)
        entries_.pop_back();
}

SDL_Texture* ThumbnailCache::Get(const Recording& item)
{
    auto found = std::find_if(entries_.begin(), entries_.end(), [&](const Entry& entry) {
        return entry.path == item.path;
    });
    if (found != entries_.end())
    {
        entries_.splice(entries_.begin(), entries_, found);
        return found->texture.get();
    }
    // Pick the next visible row each frame instead of queuing off-screen work.
    if (!pending_.valid())
    {
        pendingPath_ = item.path;
        pending_ = std::async(std::launch::async, Decode, item.path, item.type == RecordingType::Photo);
    }
    return nullptr;
}
} // namespace viametric
