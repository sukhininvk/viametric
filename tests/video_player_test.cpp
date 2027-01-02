#include "view/video_player.h"
#include "model/telemetry.h"
#include "video_frame.h"

#include <SDL3/SDL.h>

#include <cstring>
#include <iostream>
#include <stdexcept>

namespace
{
using viametric::VideoPlayer;

void Check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

bool Wait(VideoPlayer& player, auto ready, Uint32 interval = 5, std::string_view nextPath = {})
{
    const auto deadline = SDL_GetTicks() + 5000;
    bool ended;
    do
    {
        SDL_Delay(interval);
        ended = player.Update(nextPath);
        Check(SDL_GetTicks() < deadline, "playback timeout");
    } while (!ended && !ready() && !player.Failed());
    return ended;
}

// Pass a local DJ4 recording with PCM sound to exercise decoding without
// distributing personal footage or requiring a physical audio device.
void TestRecording(VideoPlayer& player, const char* path)
{
    const int volume = player.Volume();
    const auto previousDevice = player.AudioDevice();
    player.Open(path);
    if (previousDevice)
        Check(player.AudioDevice() == previousDevice && SDL_AudioDevicePaused(previousDevice) && !player.HasAudio(),
              "keep output open and paused while switching recordings");
    Wait(player, [&] { return player.Position() > 0.15; });
    Check(player.Playing() && player.Texture() && player.Duration() > 1, "video playback");
    const auto telemetry = player.GetTelemetry();
    const auto expected = viametric::LoadTelemetry(path);
    Check(telemetry && telemetry->trip == expected.trip && telemetry->blocks.size() == expected.blocks.size() &&
          telemetry->SpeedAt(0) == expected.SpeedAt(0), "recording telemetry");
    Check(player.HasAudio() && player.Volume() == volume, "PCM output retains volume");
    const auto device = player.AudioDevice();
    Check(device && (!previousDevice || device == previousDevice) && !SDL_AudioDevicePaused(device),
          "resume the same output device for the new recording");
    player.SetVolume(42);
    Check(player.Volume() == 42 && !player.Muted(), "adjust volume while playing");
    player.Pause();
    const double paused = player.Position();
    SDL_Delay(50);
    player.Update();
    Check(!player.Playing() && paused == player.Position(), "pause");
    auto snapshot = player.Snapshot();
    Check(snapshot && snapshot->w == player.Texture()->w && snapshot->h == player.Texture()->h, "snapshot size");
    auto* png = SDL_IOFromDynamicMem();
    Check(png && SDL_SavePNG_IO(snapshot.get(), png, false) && SDL_SeekIO(png, 0, SDL_IO_SEEK_SET) == 0,
          "encode PNG");
    VideoPlayer::Surface saved(SDL_LoadPNG_IO(png, true), SDL_DestroySurface);
    Check(saved && saved->w == snapshot->w && saved->h == snapshot->h, "read PNG");

    const double middle = player.Duration() / 2;
    player.Seek(0);
    player.Seek(middle);
    Wait(player, [&] { return !player.Buffering(); });
    Check(!player.Failed() && !player.Playing() && player.Position() == middle, "paused seek");
    Check(player.GetTelemetry() == telemetry && telemetry->AccelerationAt(middle) == expected.AccelerationAt(middle),
          "seek reuses telemetry");
    Check(player.Texture() != nullptr, "seek keeps a frame visible");
    player.SetMuted(true);
    player.SetSpeed(2);
    player.Play();
    Wait(player, [&] { return player.Position() > middle + 0.2; });
    Check(player.Playing() && player.Muted() && player.Volume() == 0 && player.Speed() == 2, "resume muted");
    player.SetSpeed(4);
    Wait(player, [&] { return player.Position() > middle + 0.4; });
    Check(!player.Failed() && player.Speed() == 4 && player.HasAudio(), "switch to 4x during playback");
    player.Stop();
    Wait(player, [&] { return !player.Buffering(); });
    Check(!player.Failed() && !player.Playing() && player.Position() == 0 && player.Texture(), "stop");
    player.SetMuted(false);
    Check(player.Volume() == 42, "restore volume after stop");
    player.Seek(player.Duration());
    Check(!Wait(player, [&] { return !player.Buffering(); }), "paused seek does not end playback");
    Check(!player.Failed() && player.Texture() && player.Position() == player.Duration(), "seek to last frame");
    player.Seek(player.Duration() - 0.25);
    player.SetSpeed(1.5f);
    player.Play();
    Check(Wait(player, [&] { return !player.Playing(); }, 70), "end playback with slow rendering and resampling");
    Check(!player.Update(), "signal playback end only once");
    Check(!player.Failed() && player.Position() == player.Duration() && player.Texture(), "end of file");
    player.Play();
    Wait(player, [&] { return !player.Buffering(); });
    Check(player.Playing() && player.Position() < 0.1, "replay");
    Check(player.AudioDevice() == device, "keep audio device through seek, stop and replay");
}

void TestAutoplay(VideoPlayer& player, const char* first, const char* second)
{
    player.SetSpeed(1);
    player.SetVolume(35);
    player.Open(first);
    Wait(player, [&] { return player.Position() > 0.15; }, 5, second);
    const auto device = player.AudioDevice();
    Check(device && player.Texture(), "start playlist");
    player.SetSpeed(8);
    player.Seek(player.Duration() - 2);
    Wait(player, [&] { return !player.Buffering(); }, 5, second);
    const auto deadline = SDL_GetTicks() + 5000;
    bool advanced = false;
    do
    {
        SDL_Delay(10);
        advanced = player.Update(second);
        Check(player.Playing() && !player.Buffering() && player.Texture(), "continuous video at 8x");
        Check(player.AudioDevice() == device && !SDL_AudioDevicePaused(device), "continuous audio output");
        Check(SDL_GetTicks() < deadline, "autoplay timeout");
    } while (!advanced);
    Check(player.Position() < 1 && player.Speed() == 8 && player.Volume() == 35, "carry settings to next clip");
    const auto next = player.GetTelemetry();
    const auto expected = viametric::LoadTelemetry(second);
    Check(next && next->trip == expected.trip && next->SpeedAt(0) == expected.SpeedAt(0) &&
          next->AccelerationAt(0) == expected.AccelerationAt(0), "autoplay switches telemetry");
    Check(!player.Update(), "advance just once");

    // Cancel a prepared successor before the second recording ends.
    player.SetSpeed(1);
    player.Seek(player.Duration() - 0.25);
    Wait(player, [&] { return !player.Buffering(); }, 5, first);
    Check(Wait(player, [&] { return !player.Playing(); }) && !player.Playing() && !player.Failed(),
          "disabling autoplay discards the prepared clip");
}

// Exercise both video paths even when no recording is supplied to CTest.
void TestVideoFormats(SDL_Renderer* renderer)
{
    auto frame = viametric::video::Own<av_frame_free>(av_frame_alloc());
    Check(frame != nullptr, "allocate video frame");
    frame->format = AV_PIX_FMT_YUV420P;
    frame->width = frame->height = 32;
    Check(av_frame_get_buffer(frame.get(), 0) == 0, "allocate YUV planes");
    for (int i = 0; i < 3; ++i)
        std::memset(frame->data[i], 128, frame->linesize[i] * (i == 0 ? 32 : 16));

    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture(
        SDL_CreateTexture(renderer, SDL_PIXELFORMAT_IYUV, SDL_TEXTUREACCESS_STREAMING, 32, 32),
        SDL_DestroyTexture);
    Check(texture && SDL_UpdateYUVTexture(texture.get(), nullptr, frame->data[0], frame->linesize[0],
        frame->data[1], frame->linesize[1], frame->data[2], frame->linesize[2]), "upload YUV video");
    auto preview = viametric::video::ScaleFrame(*frame, {16, 16});
    Uint8 r, g, b, a;
    Check(preview && SDL_ReadSurfacePixel(preview.get(), 8, 8, &r, &g, &b, &a) &&
          a == 255 && r > 100 && g > 100 && b > 100, "opaque RGBA preview");
}

void TestPlayer(int argc, char** argv)
{
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    Check(SDL_Init(SDL_INIT_AUDIO), "SDL audio");
    VideoPlayer::Surface surface(SDL_CreateSurface(320, 180, SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
        SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
    Check(renderer != nullptr, "SDL renderer");
    TestVideoFormats(renderer.get());
    VideoPlayer player(renderer.get());
    player.SetSpeed(8);
    Check(player.Speed() == 8, "8x playback speed");
    player.SetSpeed(4);
    Check(player.Speed() == 4, "4x playback speed");
    player.SetSpeed(1);
    Check(player.Volume() == 50 && !player.Muted(), "default volume");
    player.SetVolume(110);
    Check(player.Volume() == 100, "limit volume to 100");
    player.SetVolume(35);
    player.SetVolume(0);
    Check(player.Muted() && player.Volume() == 0, "zero volume mutes");
    player.SetMuted(false);
    Check(player.Volume() == 35, "restore previous volume");
    player.SetVolume(-10);
    Check(player.Muted() && player.Volume() == 0, "negative volume is silent");
    player.SetVolume(60);
    Check(!player.Muted() && player.Volume() == 60, "moving slider restores sound");
    player.Play();
    Check(!player.Playing() && !player.Texture() && !player.Snapshot(), "empty player");
    player.Open("missing-viametric-test-file.mov");
    Check(!Wait(player, [&] { return player.Failed(); }), "failed open is not a playback end");
    Check(!player.Playing() && !player.Texture(), "failed open");
    player.Play();
    player.Close();
    SDL_Delay(10);
    player.Update();
    Check(!player.Failed() && !player.Playing() && !player.Buffering(), "cancel pending open");
    for (int i = 1; i < argc; ++i)
        TestRecording(player, argv[i]);
    if (argc > 2)
        TestAutoplay(player, argv[1], argv[2]);
    if (argc > 1)
    {
        player.Close();
        Check(!player.Playing() && !player.HasAudio() && !player.AudioDevice() && !player.Texture() &&
              !player.Duration() && !player.GetTelemetry(), "close releases output and telemetry");
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        player.Open(argv[1]);
        player.SetSpeed(0.5f);
        Wait(player, [&] { return player.Position() > 0.1; });
        Check(!player.HasAudio() && player.Playing() && player.Texture(), "play without audio device");
    }
}
} // namespace

int main(int argc, char** argv)
{
    try
    {
        TestPlayer(argc, argv);
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        SDL_Quit();
        return 1;
    }
    SDL_Quit();
}
