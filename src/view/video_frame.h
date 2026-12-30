#pragma once

#include <SDL3/SDL_surface.h>
#include <memory>

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
}

namespace viametric::video
{
using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;

template<auto Free, typename T>
auto Own(T* resource)
{
    auto release = [](T* value) { Free(&value); };
    return std::unique_ptr<T, decltype(release)>(resource, release);
}

inline Surface ScaleFrame(const AVFrame& frame, SDL_Point size)
{
    Surface image(SDL_CreateSurface(size.x, size.y, SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    auto scaler = Own<sws_free_context>(sws_getContext(frame.width, frame.height,
        static_cast<AVPixelFormat>(frame.format), size.x, size.y, AV_PIX_FMT_RGBA,
        SWS_BILINEAR, nullptr, nullptr, nullptr));
    if (!image || !scaler)
        return {nullptr, SDL_DestroySurface};
    uint8_t* pixels[4] = {static_cast<uint8_t*>(image->pixels)};
    int stride[4] = {image->pitch};
    if (sws_scale(scaler.get(), frame.data, frame.linesize, 0, frame.height, pixels, stride) != size.y)
        image.reset();
    return image;
}
} // namespace viametric::video
