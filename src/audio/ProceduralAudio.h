#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

namespace aq {

enum class SoundEffect : uint8_t {
    Bubble = 0,
    Chomp,
    Tap,
    Puff
};

// Zero-asset procedural WinMM audio synthesizer.
// - Short SFX (Bubble, Chomp, Tap): 16-bit signed mono 22050 Hz PCM WAV in RAM via PlaySoundW.
// - Ambient Tank Loop: 4.0s seamless low-passed brown noise + warm deep bubbles via independent waveOut stream.
class ProceduralAudio {
public:
    ProceduralAudio() = default;
    ~ProceduralAudio();

    ProceduralAudio(const ProceduralAudio&) = delete;
    ProceduralAudio& operator=(const ProceduralAudio&) = delete;

    // Generates SFX & seamless ambient loop PCM buffers in memory.
    bool Initialize();

    // Stops any active SFX & ambient waveOut playback and releases buffers.
    void Shutdown();

    void SetEnabled(bool enabled) { m_enabled = enabled; }
    bool IsEnabled() const { return m_enabled; }

    // Independent ambient aquarium filter/air-stone murmur controls
    void SetAmbientEnabled(bool enabled);
    bool IsAmbientEnabled() const { return m_ambientEnabled.load(std::memory_order_relaxed); }

    void SetAmbientVolume(float volume); // 0.0f .. 1.0f
    float GetAmbientVolume() const { return m_ambientVolume.load(std::memory_order_relaxed); }

    // Automatically suspends ambient waveOut when aquarium is paused or hibernating
    void SetAmbientSuspended(bool suspended);

    // Smoothly mixes gentle surface rain patter into the ambient waveOut stream (0.0 .. 1.0)
    void SetAmbientRainIntensity(float intensity);

    void SetMinIntervalMs(uint64_t minIntervalMs) { m_minIntervalMs = minIntervalMs; }

    void Play(SoundEffect effect);
    void PlayBubble() { Play(SoundEffect::Bubble); }
    void PlayChomp() { Play(SoundEffect::Chomp); }
    void PlayTap() { Play(SoundEffect::Tap); }
    void PlayPuff() { Play(SoundEffect::Puff); }

private:
    static std::vector<uint8_t> BuildWavBuffer(const std::vector<int16_t>& samples, uint32_t sampleRate);
    void SynthesizeBubble();
    void SynthesizeChomp();
    void SynthesizeTap();
    void SynthesizePuff();
    void SynthesizeAmbientLoop();
    void SynthesizeRainLoop();

    void UpdateAmbientPlaybackState();
    void StartAmbientStream();
    void StopAmbientStream();
    static unsigned long __stdcall AmbientThreadEntry(void* param);
    void RunAmbientLoop();

    static constexpr uint32_t kSampleRate = 22050;

    std::vector<uint8_t> m_wavBubble;
    std::vector<uint8_t> m_wavChomp;
    std::vector<uint8_t> m_wavTap;
    std::vector<uint8_t> m_wavPuff;
    std::vector<int16_t> m_ambientLoop; // Seamless ~4.0s mono 16-bit PCM
    std::vector<int16_t> m_rainLoop;    // Seamless ~4.0s soft surface rain patter PCM

    bool m_initialized = false;
    bool m_enabled = true;
    uint64_t m_lastPlayTick = 0;
    uint64_t m_minIntervalMs = 80;

    // Independent waveOut ambient playback state
    std::atomic<bool> m_ambientEnabled{true};
    std::atomic<bool> m_ambientSuspended{false};
    std::atomic<float> m_ambientVolume{0.25f};
    std::atomic<float> m_rainIntensity{0.0f};
    std::atomic<bool> m_ambientStopRequested{false};
    void* m_ambientThread = nullptr;     // HANDLE
    void* m_ambientWakeEvent = nullptr;  // HANDLE
};

} // namespace aq
