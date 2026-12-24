#pragma once

#if __has_include(<SDL2/SDL.h>)
#include <SDL2/SDL.h>
#else
#include <SDL.h>
#endif

#if defined(MALL_HAS_SDL2_MIXER)
#if __has_include(<SDL2/SDL_mixer.h>)
#include <SDL2/SDL_mixer.h>
#elif __has_include(<SDL_mixer.h>)
#include <SDL_mixer.h>
#endif
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <vector>

namespace mall {

enum class SfxId : std::size_t {
    Swing = 0,
    Hit,
    ZombieGroan,
    ZombieKill,
    Alarm,
    MenuMove,
    MenuSelect,
    Craft,
    Pickup,
    Hurt,
    Count
};

struct AudioSettings {
    float master_volume = 0.8f; // 0.0 .. 1.0
    float sfx_volume = 0.8f;    // 0.0 .. 1.0
    bool muted = false;

    float effective_gain() const {
        if (muted) {
            return 0.0f;
        }
        return std::clamp(master_volume, 0.0f, 1.0f) * std::clamp(sfx_volume, 0.0f, 1.0f);
    }
};

/**
 * @brief Procedural 16-bit/float PCM SFX synthesizer and multi-channel mixer.
 *
 * Uses SDL2_mixer when compiled with MALL_HAS_SDL2_MIXER, and falls back
 * seamlessly to SDL2's built-in SDL_OpenAudioDevice callback mixer so CI,
 * Linux, Windows, ARM64 handhelds, and Xbox UWP work with zero extra deps.
 */
class AudioEngine {
public:
    static constexpr int kSampleRate = 22050;
    static constexpr std::size_t kMaxVoices = 16;

    struct Voice {
        SfxId id = SfxId::Swing;
        std::size_t cursor = 0;
        float gain = 1.0f;
        bool active = false;
    };

    AudioEngine() {
        build_all_banks();
    }

    ~AudioEngine() {
        shutdown();
    }

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool init() {
        if (initialized_) {
            return true;
        }
        if (SDL_WasInit(SDL_INIT_AUDIO) == 0) {
            if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
                return false;
            }
        }
#if defined(MALL_HAS_SDL2_MIXER)
        if (Mix_OpenAudio(kSampleRate, AUDIO_S16SYS, 1, 512) == 0) {
            Mix_AllocateChannels(static_cast<int>(kMaxVoices));
            for (std::size_t i = 0; i < static_cast<std::size_t>(SfxId::Count); ++i) {
                const auto& fbuf = banks_[i];
                pcm16_banks_[i].resize(fbuf.size());
                for (std::size_t s = 0; s < fbuf.size(); ++s) {
                    const float clamped = std::clamp(fbuf[s], -1.0f, 1.0f);
                    pcm16_banks_[i][s] = static_cast<Sint16>(clamped * 32767.0f);
                }
                mix_chunks_[i] = Mix_QuickLoad_RAW(
                    reinterpret_cast<Uint8*>(pcm16_banks_[i].data()),
                    static_cast<Uint32>(pcm16_banks_[i].size() * sizeof(Sint16)));
            }
            using_sdl_mixer_ = true;
            initialized_ = true;
            return true;
        }
#endif
        SDL_AudioSpec want{};
        want.freq = kSampleRate;
        want.format = AUDIO_F32SYS;
        want.channels = 1;
        want.samples = 512;
        want.callback = &AudioEngine::sdl_audio_callback;
        want.userdata = this;

        SDL_AudioSpec have{};
        device_id_ = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
        if (device_id_ == 0) {
            return false;
        }
        SDL_PauseAudioDevice(device_id_, 0);
        initialized_ = true;
        return true;
    }

    void shutdown() {
        if (!initialized_) {
            return;
        }
#if defined(MALL_HAS_SDL2_MIXER)
        if (using_sdl_mixer_) {
            Mix_HaltChannel(-1);
            for (auto*& chunk : mix_chunks_) {
                if (chunk) {
                    Mix_FreeChunk(chunk);
                    chunk = nullptr;
                }
            }
            Mix_CloseAudio();
            using_sdl_mixer_ = false;
            initialized_ = false;
            return;
        }
#endif
        if (device_id_ != 0) {
            SDL_LockAudioDevice(device_id_);
            voices_ = {};
            SDL_UnlockAudioDevice(device_id_);
            SDL_CloseAudioDevice(device_id_);
            device_id_ = 0;
        }
        initialized_ = false;
    }

    bool is_initialized() const { return initialized_; }

    AudioSettings& settings() { return settings_; }
    const AudioSettings& settings() const { return settings_; }

    void play(SfxId id, float gain = 1.0f) {
        if (settings_.effective_gain() <= 0.0f) {
            return;
        }
        const std::size_t idx = static_cast<std::size_t>(id);
        if (idx >= banks_.size() || banks_[idx].empty()) {
            return;
        }
#if defined(MALL_HAS_SDL2_MIXER)
        if (using_sdl_mixer_ && mix_chunks_[idx]) {
            const int vol = static_cast<int>(std::clamp(
                settings_.effective_gain() * gain * 128.0f, 0.0f, 128.0f));
            Mix_VolumeChunk(mix_chunks_[idx], vol);
            Mix_PlayChannel(-1, mix_chunks_[idx], 0);
            return;
        }
#endif
        std::lock_guard<std::mutex> lock(voice_mutex_);
        // Find a free voice or steal the oldest/furthest-along voice.
        std::size_t target = 0;
        std::size_t max_cursor = 0;
        for (std::size_t i = 0; i < kMaxVoices; ++i) {
            if (!voices_[i].active) {
                target = i;
                break;
            }
            if (voices_[i].cursor >= max_cursor) {
                max_cursor = voices_[i].cursor;
                target = i;
            }
        }
        voices_[target] = Voice{id, 0, std::clamp(gain, 0.0f, 1.5f), true};
    }

    std::size_t active_voice_count() const {
        std::lock_guard<std::mutex> lock(voice_mutex_);
        std::size_t count = 0;
        for (const auto& v : voices_) {
            if (v.active) {
                ++count;
            }
        }
        return count;
    }

    /**
     * @brief Mix active voices into a mono float buffer [-1.0, 1.0].
     * Exposed publicly for deterministic headless CTest verification.
     */
    void mix_samples(float* out, int num_frames) {
        if (!out || num_frames <= 0) {
            return;
        }
        std::fill(out, out + num_frames, 0.0f);
        const float master_gain = settings_.effective_gain();

        std::lock_guard<std::mutex> lock(voice_mutex_);
        for (auto& v : voices_) {
            if (!v.active) {
                continue;
            }
            const auto& bank = banks_[static_cast<std::size_t>(v.id)];
            const float voice_gain = v.gain * master_gain;
            for (int i = 0; i < num_frames; ++i) {
                if (v.cursor >= bank.size()) {
                    v.active = false;
                    break;
                }
                out[i] += bank[v.cursor++] * voice_gain;
            }
            if (v.cursor >= bank.size()) {
                v.active = false;
            }
        }

        // Soft clip to prevent harsh digital distortion when many zombies die at once.
        for (int i = 0; i < num_frames; ++i) {
            out[i] = std::tanh(out[i]);
        }
    }

    const std::vector<float>& bank(SfxId id) const {
        return banks_[static_cast<std::size_t>(id)];
    }

    static std::vector<float> synthesize_sfx(SfxId id) {
        constexpr float kTwoPi = 6.28318530718f;
        auto noise = [](std::size_t i) -> float {
            // Deterministic LCG-style hash noise in [-1, 1]
            std::uint32_t x = static_cast<std::uint32_t>(i * 747796405u + 2891336453u);
            x = ((x >> ((x >> 28u) + 4u)) ^ x) * 277803737u;
            x = (x >> 22u) ^ x;
            return (static_cast<float>(x & 0xFFFFu) / 32767.5f) - 1.0f;
        };

        auto make_buf = [](float seconds) {
            return std::vector<float>(static_cast<std::size_t>(kSampleRate * seconds), 0.0f);
        };

        switch (id) {
            case SfxId::Swing: {
                auto buf = make_buf(0.11f);
                for (std::size_t i = 0; i < buf.size(); ++i) {
                    const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
                    const float env = std::sin(3.1415926f * static_cast<float>(i) / static_cast<float>(buf.size()));
                    const float freq = 420.0f - 260.0f * (t / 0.11f);
                    buf[i] = env * (0.45f * std::sin(kTwoPi * freq * t) + 0.35f * noise(i));
                }
                return buf;
            }
            case SfxId::Hit: {
                auto buf = make_buf(0.12f);
                for (std::size_t i = 0; i < buf.size(); ++i) {
                    const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
                    const float env = std::exp(-t * 28.0f);
                    const float thump = std::sin(kTwoPi * (160.0f * std::exp(-t * 14.0f) + 55.0f) * t);
                    buf[i] = env * (0.65f * thump + 0.35f * noise(i));
                }
                return buf;
            }
            case SfxId::ZombieGroan: {
                auto buf = make_buf(0.28f);
                for (std::size_t i = 0; i < buf.size(); ++i) {
                    const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
                    const float env = std::sin(3.1415926f * static_cast<float>(i) / static_cast<float>(buf.size()));
                    const float f = 92.0f - 24.0f * (t / 0.28f) + 6.0f * std::sin(kTwoPi * 14.0f * t);
                    const float saw = 2.0f * std::fmod(f * t, 1.0f) - 1.0f;
                    buf[i] = 0.45f * env * (0.7f * saw + 0.3f * noise(i));
                }
                return buf;
            }
            case SfxId::ZombieKill: {
                auto buf = make_buf(0.16f);
                for (std::size_t i = 0; i < buf.size(); ++i) {
                    const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
                    const float env = std::exp(-t * 20.0f);
                    const float tone = std::sin(kTwoPi * (220.0f - 140.0f * (t / 0.16f)) * t);
                    buf[i] = env * (0.5f * tone + 0.5f * noise(i));
                }
                return buf;
            }
            case SfxId::Alarm: {
                auto buf = make_buf(0.32f);
                for (std::size_t i = 0; i < buf.size(); ++i) {
                    const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
                    const float pulse = (std::fmod(t, 0.16f) < 0.08f) ? 1.0f : 0.2f;
                    const float freq = (std::fmod(t, 0.16f) < 0.08f) ? 880.0f : 660.0f;
                    buf[i] = 0.42f * pulse * std::sin(kTwoPi * freq * t);
                }
                return buf;
            }
            case SfxId::MenuMove: {
                auto buf = make_buf(0.045f);
                for (std::size_t i = 0; i < buf.size(); ++i) {
                    const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
                    const float env = std::exp(-t * 60.0f);
                    buf[i] = 0.4f * env * std::sin(kTwoPi * 620.0f * t);
                }
                return buf;
            }
            case SfxId::MenuSelect: {
                auto buf = make_buf(0.14f);
                for (std::size_t i = 0; i < buf.size(); ++i) {
                    const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
                    const float env = std::exp(-t * 18.0f);
                    const float freq = (t < 0.06f) ? 523.25f : 783.99f;
                    buf[i] = 0.45f * env * std::sin(kTwoPi * freq * t);
                }
                return buf;
            }
            case SfxId::Craft: {
                auto buf = make_buf(0.28f);
                for (std::size_t i = 0; i < buf.size(); ++i) {
                    const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
                    const float env = std::exp(-t * 9.0f);
                    float freq = 440.0f;
                    if (t >= 0.08f && t < 0.16f) freq = 554.37f;
                    else if (t >= 0.16f) freq = 659.25f;
                    buf[i] = 0.48f * env * std::sin(kTwoPi * freq * t);
                }
                return buf;
            }
            case SfxId::Pickup: {
                auto buf = make_buf(0.10f);
                for (std::size_t i = 0; i < buf.size(); ++i) {
                    const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
                    const float env = std::exp(-t * 25.0f);
                    const float freq = 587.33f + 293.66f * (t / 0.10f);
                    buf[i] = 0.42f * env * std::sin(kTwoPi * freq * t);
                }
                return buf;
            }
            case SfxId::Hurt: {
                auto buf = make_buf(0.18f);
                for (std::size_t i = 0; i < buf.size(); ++i) {
                    const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
                    const float env = std::exp(-t * 16.0f);
                    const float sq = (std::sin(kTwoPi * 110.0f * t) >= 0.0f) ? 1.0f : -1.0f;
                    buf[i] = 0.5f * env * (0.6f * sq + 0.4f * noise(i));
                }
                return buf;
            }
            case SfxId::Count:
                break;
        }
        return {};
    }

private:
    static void SDLCALL sdl_audio_callback(void* userdata, Uint8* stream, int len) {
        auto* self = static_cast<AudioEngine*>(userdata);
        const int num_frames = len / static_cast<int>(sizeof(float));
        self->mix_samples(reinterpret_cast<float*>(stream), num_frames);
    }

    void build_all_banks() {
        for (std::size_t i = 0; i < static_cast<std::size_t>(SfxId::Count); ++i) {
            banks_[i] = synthesize_sfx(static_cast<SfxId>(i));
        }
    }

    std::array<std::vector<float>, static_cast<std::size_t>(SfxId::Count)> banks_{};
    std::array<Voice, kMaxVoices> voices_{};
    mutable std::mutex voice_mutex_;
    AudioSettings settings_{};
    SDL_AudioDeviceID device_id_ = 0;
    bool initialized_ = false;
#if defined(MALL_HAS_SDL2_MIXER)
    std::array<std::vector<Sint16>, static_cast<std::size_t>(SfxId::Count)> pcm16_banks_{};
    std::array<Mix_Chunk*, static_cast<std::size_t>(SfxId::Count)> mix_chunks_{};
    bool using_sdl_mixer_ = false;
#endif
};

} // namespace mall
