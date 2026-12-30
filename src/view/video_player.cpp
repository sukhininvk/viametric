#include "view/video_player.h"
#include "model/telemetry.h"
#include "video_frame.h"

#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

namespace viametric
{
namespace
{
using video::Own;

SDL_AudioSpec PcmFormat(const AVCodecParameters& params)
{
    const int channels = params.ch_layout.nb_channels;
    if (channels < 1 || channels > 8 || params.sample_rate <= 0 || params.sample_rate > 192000)
        return {};
    if (params.codec_id == AV_CODEC_ID_PCM_S16LE)
        return {SDL_AUDIO_S16LE, channels, params.sample_rate};
    if (params.codec_id == AV_CODEC_ID_PCM_S16BE)
        return {SDL_AUDIO_S16BE, channels, params.sample_rate};
    return {};
}
} // namespace

// Each worker owns its FFmpeg demuxer and codec. Replacing a request
// invalidates both the queued frames and any packet currently being decoded.
struct VideoPlayer::Decoder
{
    struct Frame
    {
        double time;
        std::shared_ptr<AVFrame> image;
    };

    std::mutex mutex;
    std::condition_variable changed;
    std::string path;
    std::shared_ptr<const Telemetry> telemetry;
    double target = 0;
    unsigned revision = 0;
    bool quitting = false;
    bool audioComplete = false;
    bool done = false;
    bool error = false;
    double duration = 0;
    size_t frameLimit = 8;
    std::deque<Frame> frames;
    SDL_AudioSpec spec{};
    std::vector<uint8_t> pcm;
    std::jthread worker{[this] { Run(); }};

    ~Decoder()
    {
        std::lock_guard lock(mutex);
        quitting = true;
        ++revision;
        changed.notify_one();
    }

    void Request(std::string_view file, double seconds = 0, double length = 0)
    {
        std::lock_guard lock(mutex);
        ++revision;
        if (path != file)
            telemetry.reset();
        path = file;
        target = seconds;
        frames.clear();
        pcm.clear();
        spec = {};
        duration = length;
        audioComplete = done = error = false;
        changed.notify_one();
    }

    void SetSpeed(float speed)
    {
        std::lock_guard lock(mutex);
        // At 8x the audio device can consume several frames' worth of PCM
        // in one callback. Allow enough lead for two callbacks and a redraw.
        frameLimit = speed > 4 ? 16 : 8;
        changed.notify_one();
    }

    bool Ready() const { return done || frames.size() >= frameLimit / 2; }

    void Run()
    {
        unsigned current = 0;
        std::unique_lock lock(mutex);
        for (;;)
        {
            changed.wait(lock, [&] { return revision != current; });
            if (quitting)
                return;
            current = revision;
            const auto file = path;
            const double seconds = target;
            if (file.empty())
                continue;
            if (!telemetry)
            {
                lock.unlock();
                auto data = std::make_shared<Telemetry>(LoadTelemetry(file));
                lock.lock();
                if (revision != current)
                    continue;
                telemetry = std::move(data);
            }
            lock.unlock();
            const bool ok = Decode(file, seconds, current);
            lock.lock();
            if (revision == current)
            {
                done = true;
                error = !ok;
            }
        }
    }

    // DJ4 audio is interleaved signed PCM. Align packets with the requested
    // instant, dropping pre-roll and filling short gaps with silence.
    void AppendAudio(const AVPacket& packet, double time, double& cursor)
    {
        const int stride = 2 * spec.channels;
        const int samples = packet.size / stride;
        const double offset = std::round((time - cursor) * spec.freq);
        const int skip = int(std::clamp(-offset, 0.0, double(samples)));
        const int gap = int(std::clamp(offset, 0.0, double(spec.freq)));
        if (skip == samples || pcm.size() + packet.size + gap * stride > 4 * 1024 * 1024)
            return;
        pcm.insert(pcm.end(), gap * stride, 0);
        pcm.insert(pcm.end(), packet.data + skip * stride, packet.data + samples * stride);
        cursor += double(gap + samples - skip) / spec.freq;
    }

    bool Decode(const std::string& file, double seconds, unsigned current)
    {
        AVFormatContext* input = nullptr;
        if (avformat_open_input(&input, file.c_str(), av_find_input_format("mov"), nullptr) < 0)
            return false;
        auto demuxer = Own<avformat_close_input>(input);
        const AVCodec* codec = nullptr;
        const int videoIndex = av_find_best_stream(input, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
        if (videoIndex < 0)
            return false;
        auto* stream = input->streams[videoIndex];
        auto decoder = Own<avcodec_free_context>(avcodec_alloc_context3(codec));
        if (!decoder || avcodec_parameters_to_context(decoder.get(), stream->codecpar) < 0)
            return false;
        decoder->thread_count = 4;
        decoder->max_pixels = 4096 * 2160;
        if (avcodec_open2(decoder.get(), codec, nullptr) < 0)
            return false;

        const double tick = av_q2d(stream->time_base);
        const int64_t start = stream->start_time == AV_NOPTS_VALUE ? 0 : stream->start_time;
        const double length = stream->duration > 0 ? stream->duration * tick : 0;
        const double interval = stream->avg_frame_rate.num > 0 ? av_q2d(av_inv_q(stream->avg_frame_rate)) : 1.0 / 30;
        const int audioIndex = av_find_best_stream(input, AVMEDIA_TYPE_AUDIO, -1, videoIndex, nullptr, 0);
        const auto audio = audioIndex >= 0 ? PcmFormat(*input->streams[audioIndex]->codecpar) : SDL_AudioSpec{};
        {
            std::lock_guard lock(mutex);
            if (revision != current)
                return false;
            duration = length;
            spec = audio;
        }
        // Decode forward from the preceding keyframe, including when seeking
        // to the right edge of the timeline (the last frame ends there).
        const double seek = std::max(0.0, std::min(seconds, length - interval));
        if (seek > 0 && av_seek_frame(input, videoIndex, start + int64_t(seek / tick), AVSEEK_FLAG_BACKWARD) < 0)
            return false;
        auto packet = Own<av_packet_free>(av_packet_alloc());
        auto frame = Own<av_frame_free>(av_frame_alloc());
        if (!packet || !frame)
            return false;

        double nextTime = seek;
        double audioTime = seconds;
        bool produced = false;
        for (;;)
        {
            {
                std::unique_lock lock(mutex);
                changed.wait(lock, [&] { return revision != current || frames.size() < frameLimit; });
                if (revision != current)
                    return false;
            }
            av_packet_unref(packet.get());
            const int result = av_read_frame(input, packet.get());
            if (result < 0 && result != AVERROR_EOF)
                return false;
            if (result == AVERROR_EOF)
            {
                // All PCM is available before the codec drains its delayed video frames.
                std::lock_guard lock(mutex);
                if (revision != current)
                    return false;
                audioComplete = true;
            }
            if (result >= 0 && packet->stream_index != videoIndex)
            {
                if (packet->stream_index == audioIndex && audio.freq && packet->size > 0)
                {
                    const double time = packet->pts == AV_NOPTS_VALUE ? audioTime :
                        packet->pts * av_q2d(input->streams[audioIndex]->time_base) - start * tick;
                    std::lock_guard lock(mutex);
                    if (revision != current)
                        return false;
                    AppendAudio(*packet, time, audioTime);
                }
                continue;
            }
            if (avcodec_send_packet(decoder.get(), result < 0 ? nullptr : packet.get()) < 0)
                return false;
            for (;;)
            {
                const int status = avcodec_receive_frame(decoder.get(), frame.get());
                if (status == AVERROR(EAGAIN))
                    break;
                if (status == AVERROR_EOF)
                    return produced;
                if (status < 0)
                    return false;
                const auto pts = frame->best_effort_timestamp;
                const double time = pts == AV_NOPTS_VALUE ? nextTime : (double(pts) - start) * tick;
                nextTime = time + (frame->duration > 0 ? frame->duration * tick : interval);
                if (nextTime <= seek + 0.000001)
                    continue;
                auto image = Own<av_frame_free>(av_frame_clone(frame.get()));
                if (!image)
                    return false;
                std::lock_guard lock(mutex);
                if (revision != current)
                    return false;
                frames.push_back({time, std::move(image)});
                duration = std::max(duration, nextTime);
                produced = true;
            }
        }
    }
};

VideoPlayer::VideoPlayer(SDL_Renderer* renderer)
    : renderer_(renderer), decoder_(std::make_unique<Decoder>()), upcoming_(std::make_unique<Decoder>()) {}
VideoPlayer::~VideoPlayer() = default;

std::shared_ptr<const Telemetry> VideoPlayer::GetTelemetry() const
{
    std::lock_guard lock(decoder_->mutex);
    return failed_ ? nullptr : decoder_->telemetry;
}

void VideoPlayer::ClearAudio()
{
    audioBytesPerSecond_ = 0;
    audioFlushed_ = false;
    audioJoined_ = false;
    if (audio_)
    {
        SDL_PauseAudioStreamDevice(audio_.get());
        SDL_ClearAudioStream(audio_.get());
    }
}

void VideoPlayer::ConfigureAudio(const SDL_AudioSpec& spec)
{
    // Keep the output device open even across clips without a PCM track.
    // Only the input side of the paused, empty stream needs a new format.
    if (!spec.freq)
        return;
    if (audio_)
    {
        if (!SDL_SetAudioStreamFormat(audio_.get(), &spec, nullptr))
            return;
    }
    else
    {
        audio_.reset(SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr));
        if (!audio_)
            return;
        SetMuted(muted_);
        SDL_SetAudioStreamFrequencyRatio(audio_.get(), speed_);
    }
    audioBytesPerSecond_ = 2 * spec.channels * spec.freq;
}

void VideoPlayer::Request(double seconds)
{
    // A seek discards any samples already moved out of the upcoming clip.
    if (audioJoined_)
        upcoming_->Request({});
    ClearAudio();
    position_ = audioEnd_ = seconds;
    buffering_ = !decoder_->path.empty();
    failed_ = false;
    decoder_->Request(decoder_->path, seconds, duration_);
}

void VideoPlayer::Open(const std::string& path)
{
    ClearAudio();
    if (!upcoming_->path.empty())
        upcoming_->Request({});
    texture_.reset();
    frame_.reset();
    position_ = audioEnd_ = duration_ = 0;
    failed_ = false;
    playing_ = !path.empty();
    buffering_ = playing_;
    decoder_->Request(path);
}

void VideoPlayer::Close()
{
    Open({});
    audio_.reset();
}

void VideoPlayer::Play()
{
    if (playing_ || decoder_->path.empty())
        return;
    if (failed_ || (duration_ > 0 && position_ >= duration_))
        Request(0);
    playing_ = true;
    lastTick_ = SDL_GetTicksNS();
    if (HasAudio() && !buffering_)
        SDL_ResumeAudioStreamDevice(audio_.get());
}

void VideoPlayer::Pause()
{
    if (!playing_)
        return;
    playing_ = false;
    if (HasAudio())
        SDL_PauseAudioStreamDevice(audio_.get());
}

void VideoPlayer::Stop()
{
    Pause();
    Seek(0);
}

void VideoPlayer::Seek(double seconds)
{
    if (!decoder_->path.empty())
        Request(std::clamp(seconds, 0.0, duration_));
}

void VideoPlayer::SetSpeed(float speed)
{
    speed_ = std::clamp(speed, 0.5f, 8.0f);
    decoder_->SetSpeed(speed_);
    upcoming_->SetSpeed(speed_);
    if (audio_)
        SDL_SetAudioStreamFrequencyRatio(audio_.get(), speed_);
}

void VideoPlayer::SetVolume(int percent)
{
    // Keep the last audible level so the speaker button can restore it.
    if (percent > 0)
        volume_ = std::min(percent, 100);
    SetMuted(percent <= 0);
}

void VideoPlayer::SetMuted(bool muted)
{
    muted_ = muted;
    if (audio_)
        SDL_SetAudioStreamGain(audio_.get(), Volume() / 100.0f);
}

void VideoPlayer::Fail()
{
    playing_ = false;
    ClearAudio();
    upcoming_->Request({});
    texture_.reset();
    frame_.reset();
    buffering_ = false;
    failed_ = true;
}

bool VideoPlayer::Update(std::string_view nextPath)
{
    if (decoder_->path.empty() || failed_)
        return false;
    if (upcoming_->path != nextPath)
    {
        // Cancelling autoplay after queuing the next clip must not leak its audio.
        if (audioJoined_)
            Request(position_);
        upcoming_->Request(nextPath);
    }
    if (!UpdateClip())
        return false;
    if (nextPath.empty())
    {
        Pause();
        return true;
    }

    // Reuse both workers and the displayed texture. If the card is slow,
    // keep the last frame visible until the next one is decoded.
    std::swap(decoder_, upcoming_);
    upcoming_->Request({});
    if (audioJoined_)
    {
        audioEnd_ -= duration_;
        audioJoined_ = false;
    }
    else
    {
        ClearAudio();
        audioEnd_ = 0;
    }
    position_ = std::max(0.0, position_ - duration_);
    buffering_ = true;
    UpdateClip();
    return true;
}

void VideoPlayer::QueueAudio(Decoder& d)
{
    if (HasAudio() && !d.pcm.empty())
    {
        if (SDL_PutAudioStreamData(audio_.get(), d.pcm.data(), int(d.pcm.size())))
            audioEnd_ += double(d.pcm.size()) / audioBytesPerSecond_;
        else
        {
            audioBytesPerSecond_ = 0;
            audio_.reset();
        }
    }
    d.pcm.clear();
    if (!d.audioComplete || !HasAudio() || audioFlushed_ || audioJoined_)
        return;

    // Append compatible PCM before the device drains this clip. Keep the
    // resampler running across the boundary, including at accelerated rates.
    if (!upcoming_->path.empty() && std::abs(audioEnd_ - duration_) < 0.06)
    {
        std::lock_guard lock(upcoming_->mutex);
        auto& next = *upcoming_;
        if (next.Ready() && !next.error && !next.pcm.empty() && next.spec.format == d.spec.format &&
            next.spec.channels == d.spec.channels && next.spec.freq == d.spec.freq &&
            SDL_PutAudioStreamData(audio_.get(), next.pcm.data(), int(next.pcm.size())))
        {
            audioEnd_ = duration_ + double(next.pcm.size()) / audioBytesPerSecond_;
            next.pcm.clear();
            audioJoined_ = true;
            return;
        }
    }
    // Drain the resampler's final samples when there is no compatible continuation.
    if (d.done)
        audioFlushed_ = SDL_FlushAudioStream(audio_.get());
}

bool VideoPlayer::UpdateClip()
{
    auto& d = *decoder_;
    std::unique_lock lock(d.mutex);
    duration_ = d.duration;
    if (d.error)
    {
        Fail();
        return false;
    }
    const bool startAudio = buffering_ && !HasAudio();
    if (buffering_)
    {
        if (!d.Ready())
            return false;
        if (startAudio)
            ConfigureAudio(d.spec);
        lastTick_ = SDL_GetTicksNS();
    }
    QueueAudio(d);
    if (playing_)
    {
        const auto now = SDL_GetTicksNS();
        position_ += (now - lastTick_) * 1e-9 * speed_;
        lastTick_ = now;
        if (HasAudio())
        {
            if (startAudio)
                SDL_ResumeAudioStreamDevice(audio_.get());
            // Smooth the device's block-sized clock steps but correct drift.
            const int queued = SDL_GetAudioStreamQueued(audio_.get());
            const double clock = audioEnd_ - double(queued) / audioBytesPerSecond_;
            if (queued > 0 && std::abs(clock - position_) > std::max(0.06, 0.025 * speed_))
                position_ = clock;
        }
        if (!d.done || upcoming_->path.empty())
            position_ = std::min(position_, duration_);
    }
    std::shared_ptr<AVFrame> next;
    while (!d.frames.empty() && (buffering_ || d.frames.front().time <= position_))
    {
        next = std::move(d.frames.front().image);
        d.frames.pop_front();
        buffering_ = false;
    }
    if (next)
        d.changed.notify_one();
    const bool ended = playing_ && d.done && d.frames.empty() && position_ >= duration_;
    lock.unlock();

    if (next)
    {
        if (Upload(*next))
            frame_ = std::move(next);
        else
            Fail();
    }
    return ended && !failed_;
}

bool VideoPlayer::Upload(const AVFrame& frame)
{
    if (frame.format == AV_PIX_FMT_YUV420P)
    {
        if (!texture_ || texture_->w != frame.width || texture_->h != frame.height ||
            texture_->format != SDL_PIXELFORMAT_IYUV)
            texture_.reset(SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_IYUV, SDL_TEXTUREACCESS_STREAMING,
                                             frame.width, frame.height));
        if (texture_ && SDL_UpdateYUVTexture(texture_.get(), nullptr, frame.data[0], frame.linesize[0],
                frame.data[1], frame.linesize[1], frame.data[2], frame.linesize[2]))
            return true;
    }
    auto surface = video::ScaleFrame(frame, {frame.width, frame.height});
    texture_.reset(surface ? SDL_CreateTextureFromSurface(renderer_, surface.get()) : nullptr);
    return texture_ != nullptr;
}

VideoPlayer::Surface VideoPlayer::Snapshot() const
{
    if (!frame_)
        return {nullptr, SDL_DestroySurface};
    return video::ScaleFrame(*frame_, {frame_->width, frame_->height});
}
} // namespace viametric
