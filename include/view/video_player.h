#pragma once

#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_render.h>

#include <memory>
#include <string>
#include <string_view>

struct AVFrame;

namespace viametric
{
struct Telemetry;

class VideoPlayer
{
public:
    explicit VideoPlayer(SDL_Renderer* renderer);
    ~VideoPlayer();

    void Open(const std::string& path);
    void Close();
    // Supply the next path while autoplay is enabled. Returns true once at
    // the boundary, after switching to that clip or stopping at the end.
    bool Update(std::string_view nextPath = {});
    void Play();
    void Pause();
    void Stop();
    void Seek(double seconds);
    void SetSpeed(float speed);
    void SetVolume(int percent);
    void SetMuted(bool muted);

    bool Playing() const { return playing_; }
    bool Buffering() const { return buffering_; }
    bool Failed() const { return failed_; }
    bool HasAudio() const { return audioBytesPerSecond_ > 0; }
    SDL_AudioDeviceID AudioDevice() const { return audio_ ? SDL_GetAudioStreamDevice(audio_.get()) : 0; }
    bool Muted() const { return muted_; }
    int Volume() const { return muted_ ? 0 : volume_; }
    float Speed() const { return speed_; }
    double Position() const { return position_; }
    double Duration() const { return duration_; }
    std::shared_ptr<const Telemetry> GetTelemetry() const;
    SDL_Texture* Texture() const { return texture_.get(); }
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
    Surface Snapshot() const;

private:
    struct Decoder;
    void ClearAudio();
    void ConfigureAudio(const SDL_AudioSpec& spec);
    void QueueAudio(Decoder& decoder);
    bool UpdateClip();
    void Request(double seconds);
    void Fail();
    bool Upload(const AVFrame& frame);

    SDL_Renderer* renderer_;
    std::unique_ptr<Decoder> decoder_;
    std::unique_ptr<Decoder> upcoming_;
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture_{nullptr, SDL_DestroyTexture};
    std::unique_ptr<SDL_AudioStream, decltype(&SDL_DestroyAudioStream)> audio_{nullptr, SDL_DestroyAudioStream};
    std::shared_ptr<AVFrame> frame_;
    double duration_ = 0;
    double position_ = 0;
    double audioEnd_ = 0;
    int audioBytesPerSecond_ = 0;
    bool audioFlushed_ = false;
    bool audioJoined_ = false;
    Uint64 lastTick_ = 0;
    float speed_ = 1;
    int volume_ = 50;
    bool muted_ = false;
    bool playing_ = false;
    bool failed_ = false;
    bool buffering_ = false;
};
} // namespace viametric
