#include "ProceduralAudio.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#ifdef _MSC_VER
#pragma comment(lib, "winmm.lib")
#endif

namespace aq {

namespace {

constexpr double kPi = 3.14159265358979323846;

inline int16_t FloatToPcm16(double v) {
    v = std::clamp(v, -1.0, 1.0);
    return static_cast<int16_t>(std::lrint(v * 32767.0));
}

inline double NextRandSigned(uint32_t& state) {
    uint32_t x = state ? state : 0x6D2B79F5u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    state = x;
    return (static_cast<double>(x & 0x00FFFFFFu) / static_cast<double>(0x00800000u)) - 1.0;
}

inline double NextRand01(uint32_t& state) {
    return (NextRandSigned(state) + 1.0) * 0.5;
}

void AppendU16LE(std::vector<uint8_t>& out, uint16_t v) {
    out.push_back(static_cast<uint8_t>(v & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
}

void AppendU32LE(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>(v & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
}

void AppendFourCC(std::vector<uint8_t>& out, const char tag[4]) {
    out.insert(out.end(), tag, tag + 4);
}

} // namespace

ProceduralAudio::~ProceduralAudio() {
    Shutdown();
}

bool ProceduralAudio::Initialize() {
    if (m_initialized) {
        return true;
    }

    SynthesizeBubble();
    SynthesizeChomp();
    SynthesizeTap();
    SynthesizePuff();
    SynthesizeAmbientLoop();
    SynthesizeRainLoop();

    m_lastPlayTick = 0;
    m_initialized = !m_wavBubble.empty() && !m_wavChomp.empty() && !m_wavTap.empty()
        && !m_wavPuff.empty() && !m_ambientLoop.empty() && !m_rainLoop.empty();
    return m_initialized;
}

void ProceduralAudio::Shutdown() {
    StopAmbientStream();
    if (m_initialized) {
        // Stop any asynchronous memory playback before releasing the WAV buffers.
        PlaySoundW(nullptr, nullptr, 0);
        m_wavBubble.clear();
        m_wavChomp.clear();
        m_wavTap.clear();
        m_wavPuff.clear();
        m_ambientLoop.clear();
        m_rainLoop.clear();
        m_initialized = false;
    }
}

void ProceduralAudio::SetAmbientEnabled(bool enabled) {
    m_ambientEnabled.store(enabled, std::memory_order_relaxed);
    UpdateAmbientPlaybackState();
}

void ProceduralAudio::SetAmbientVolume(float volume) {
    m_ambientVolume.store(std::clamp(volume, 0.0f, 1.0f), std::memory_order_relaxed);
}

void ProceduralAudio::SetAmbientSuspended(bool suspended) {
    const bool prev = m_ambientSuspended.exchange(suspended, std::memory_order_relaxed);
    if (prev != suspended) {
        UpdateAmbientPlaybackState();
    }
}

void ProceduralAudio::SetAmbientRainIntensity(float intensity) {
    m_rainIntensity.store(std::clamp(intensity, 0.0f, 1.0f), std::memory_order_relaxed);
}

void ProceduralAudio::UpdateAmbientPlaybackState() {
    if (!m_initialized || m_ambientLoop.empty()) return;
    const bool shouldPlay = m_ambientEnabled.load(std::memory_order_relaxed)
        && !m_ambientSuspended.load(std::memory_order_relaxed);
    if (shouldPlay) {
        StartAmbientStream();
    } else {
        StopAmbientStream();
    }
}

void ProceduralAudio::StartAmbientStream() {
    if (m_ambientThread != nullptr) {
        return;
    }

    m_ambientStopRequested.store(false, std::memory_order_release);
    if (!m_ambientWakeEvent) {
        m_ambientWakeEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    }

    HANDLE hThread = CreateThread(nullptr, 0, AmbientThreadEntry, this, 0, nullptr);
    if (hThread) {
        SetThreadPriority(hThread, THREAD_PRIORITY_BELOW_NORMAL);
        m_ambientThread = hThread;
    }
}

void ProceduralAudio::StopAmbientStream() {
    if (m_ambientThread != nullptr) {
        m_ambientStopRequested.store(true, std::memory_order_release);
        if (m_ambientWakeEvent) {
            SetEvent(static_cast<HANDLE>(m_ambientWakeEvent));
        }
        WaitForSingleObject(static_cast<HANDLE>(m_ambientThread), 1500);
        CloseHandle(static_cast<HANDLE>(m_ambientThread));
        m_ambientThread = nullptr;
    }
    if (m_ambientWakeEvent) {
        CloseHandle(static_cast<HANDLE>(m_ambientWakeEvent));
        m_ambientWakeEvent = nullptr;
    }
}

unsigned long __stdcall ProceduralAudio::AmbientThreadEntry(void* param) {
    auto* self = static_cast<ProceduralAudio*>(param);
    if (self) {
        self->RunAmbientLoop();
    }
    return 0;
}

void ProceduralAudio::RunAmbientLoop() {
    if (m_ambientLoop.empty()) return;

    HANDLE hDoneEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!hDoneEvent) return;

    WAVEFORMATEX wfx{};
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = 1;
    wfx.nSamplesPerSec = kSampleRate;
    wfx.wBitsPerSample = 16;
    wfx.nBlockAlign = 2;
    wfx.nAvgBytesPerSec = kSampleRate * 2;
    wfx.cbSize = 0;

    HWAVEOUT hWaveOut = nullptr;
    if (waveOutOpen(&hWaveOut, WAVE_MAPPER, &wfx,
                    reinterpret_cast<DWORD_PTR>(hDoneEvent), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        CloseHandle(hDoneEvent);
        return;
    }

    constexpr size_t kChunkSamples = 4096; // ~185 ms per buffer -> only ~5 wakeups/sec
    std::vector<int16_t> bufA(kChunkSamples, 0);
    std::vector<int16_t> bufB(kChunkSamples, 0);
    WAVEHDR hdr[2]{};
    hdr[0].lpData = reinterpret_cast<LPSTR>(bufA.data());
    hdr[0].dwBufferLength = static_cast<DWORD>(kChunkSamples * sizeof(int16_t));
    hdr[1].lpData = reinterpret_cast<LPSTR>(bufB.data());
    hdr[1].dwBufferLength = static_cast<DWORD>(kChunkSamples * sizeof(int16_t));

    waveOutPrepareHeader(hWaveOut, &hdr[0], sizeof(WAVEHDR));
    waveOutPrepareHeader(hWaveOut, &hdr[1], sizeof(WAVEHDR));

    size_t readPos = 0;
    size_t rainReadPos = 0;
    const size_t loopLen = m_ambientLoop.size();
    const size_t rainLen = m_rainLoop.size();
    float smoothedGain = 0.0f;     // Starts at 0 for click-free fade-in
    float smoothedRainGain = 0.0f; // Smooth fade-in/out when rain starts/stops

    auto fillAndSubmit = [&](WAVEHDR& h, std::vector<int16_t>& dst) {
        const float targetGain = m_ambientStopRequested.load(std::memory_order_acquire)
            ? 0.0f
            : m_ambientVolume.load(std::memory_order_relaxed);
        const float targetRain = m_rainIntensity.load(std::memory_order_relaxed);
        // Smooth per-sample ramp -> zero zipper/click on volume drag, resume, or rain fade
        constexpr float kAlpha = 0.0032f;
        constexpr float kRainAlpha = 0.0012f;
        for (size_t i = 0; i < kChunkSamples; ++i) {
            smoothedGain += (targetGain - smoothedGain) * kAlpha;
            smoothedRainGain += (targetRain - smoothedRainGain) * kRainAlpha;
            const float baseSample = static_cast<float>(m_ambientLoop[readPos]);
            const float rainSample = (rainLen > 0)
                ? (static_cast<float>(m_rainLoop[rainReadPos]) * smoothedRainGain * 0.85f)
                : 0.0f;
            const float sample = (baseSample + rainSample) * smoothedGain;
            dst[i] = static_cast<int16_t>(std::clamp(sample, -32767.0f, 32767.0f));
            ++readPos;
            if (readPos >= loopLen) readPos = 0;
            if (rainLen > 0) {
                ++rainReadPos;
                if (rainReadPos >= rainLen) rainReadPos = 0;
            }
        }
        h.dwFlags &= ~WHDR_DONE;
        waveOutWrite(hWaveOut, &h, sizeof(WAVEHDR));
    };

    fillAndSubmit(hdr[0], bufA);
    fillAndSubmit(hdr[1], bufB);

    HANDLE waitHandles[2] = { hDoneEvent, static_cast<HANDLE>(m_ambientWakeEvent) };
    const DWORD handleCount = m_ambientWakeEvent ? 2u : 1u;

    while (!m_ambientStopRequested.load(std::memory_order_acquire)) {
        WaitForMultipleObjects(handleCount, waitHandles, FALSE, 250);
        if (m_ambientStopRequested.load(std::memory_order_acquire)) {
            break;
        }
        if (hdr[0].dwFlags & WHDR_DONE) {
            fillAndSubmit(hdr[0], bufA);
        }
        if (hdr[1].dwFlags & WHDR_DONE) {
            fillAndSubmit(hdr[1], bufB);
        }
    }

    waveOutReset(hWaveOut);
    waveOutUnprepareHeader(hWaveOut, &hdr[0], sizeof(WAVEHDR));
    waveOutUnprepareHeader(hWaveOut, &hdr[1], sizeof(WAVEHDR));
    waveOutClose(hWaveOut);
    CloseHandle(hDoneEvent);
}

void ProceduralAudio::Play(SoundEffect effect) {
    if (!m_enabled || !m_initialized) {
        return;
    }

    const uint64_t now = GetTickCount64();
    if (m_lastPlayTick != 0 && (now - m_lastPlayTick) < m_minIntervalMs) {
        return;
    }

    const std::vector<uint8_t>* buf = nullptr;
    switch (effect) {
        case SoundEffect::Bubble:
            buf = &m_wavBubble;
            break;
        case SoundEffect::Chomp:
            buf = &m_wavChomp;
            break;
        case SoundEffect::Tap:
            buf = &m_wavTap;
            break;
        case SoundEffect::Puff:
            buf = &m_wavPuff;
            break;
    }

    if (buf == nullptr || buf->empty()) {
        return;
    }

    m_lastPlayTick = now;
    PlaySoundW(
        reinterpret_cast<LPCWSTR>(buf->data()),
        nullptr,
        SND_MEMORY | SND_ASYNC | SND_NODEFAULT
    );
}

std::vector<uint8_t> ProceduralAudio::BuildWavBuffer(const std::vector<int16_t>& samples, uint32_t sampleRate) {
    constexpr uint16_t kChannels = 1;
    constexpr uint16_t kBitsPerSample = 16;
    const uint32_t byteRate = sampleRate * kChannels * (kBitsPerSample / 8);
    const uint16_t blockAlign = kChannels * (kBitsPerSample / 8);
    const uint32_t dataBytes = static_cast<uint32_t>(samples.size() * sizeof(int16_t));
    const uint32_t riffSize = 36 + dataBytes;

    std::vector<uint8_t> wav;
    wav.reserve(44 + dataBytes);

    AppendFourCC(wav, "RIFF");
    AppendU32LE(wav, riffSize);
    AppendFourCC(wav, "WAVE");

    AppendFourCC(wav, "fmt ");
    AppendU32LE(wav, 16); // PCM fmt chunk size
    AppendU16LE(wav, 1);  // AudioFormat = 1 (PCM)
    AppendU16LE(wav, kChannels);
    AppendU32LE(wav, sampleRate);
    AppendU32LE(wav, byteRate);
    AppendU16LE(wav, blockAlign);
    AppendU16LE(wav, kBitsPerSample);

    AppendFourCC(wav, "data");
    AppendU32LE(wav, dataBytes);

    const size_t offset = wav.size();
    wav.resize(offset + dataBytes);
    if (dataBytes > 0) {
        std::memcpy(wav.data() + offset, samples.data(), dataBytes);
    }
    return wav;
}

void ProceduralAudio::SynthesizeBubble() {
    // ~45 ms upward sine sweep (400 Hz -> 850 Hz) with smooth fade-in/out envelope, gentle volume.
    constexpr double durationSec = 0.045;
    const size_t count = static_cast<size_t>(kSampleRate * durationSec);
    std::vector<int16_t> samples(count);

    double phase = 0.0;
    for (size_t i = 0; i < count; ++i) {
        const double u = static_cast<double>(i) / static_cast<double>(count - 1);
        const double freq = 400.0 + (850.0 - 400.0) * (u * u * 0.6 + u * 0.4);
        phase += 2.0 * kPi * freq / static_cast<double>(kSampleRate);

        // Smooth raised-cosine (Hann) envelope for click-free fade-in/out.
        const double env = 0.5 * (1.0 - std::cos(2.0 * kPi * u));
        const double signal = std::sin(phase) * env * 0.22;
        samples[i] = FloatToPcm16(signal);
    }

    m_wavBubble = BuildWavBuffer(samples, kSampleRate);
}

void ProceduralAudio::SynthesizeChomp() {
    // ~55 ms crisp low-mid pop (pitch drop 340 Hz -> 140 Hz + light crisp transient), gentle volume.
    constexpr double durationSec = 0.055;
    const size_t count = static_cast<size_t>(kSampleRate * durationSec);
    std::vector<int16_t> samples(count);

    double phaseBody = 0.0;
    double phaseSnap = 0.0;
    for (size_t i = 0; i < count; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(kSampleRate);
        const double u = static_cast<double>(i) / static_cast<double>(count - 1);

        const double bodyFreq = 140.0 + 200.0 * std::exp(-t * 55.0);
        phaseBody += 2.0 * kPi * bodyFreq / static_cast<double>(kSampleRate);

        const double snapFreq = 620.0 + 240.0 * (1.0 - u);
        phaseSnap += 2.0 * kPi * snapFreq / static_cast<double>(kSampleRate);

        const double attack = std::min(1.0, u / 0.08);
        const double decay = std::exp(-t * 48.0);
        const double snapDecay = std::exp(-t * 140.0);

        const double body = std::sin(phaseBody) * attack * decay;
        const double snap = std::sin(phaseSnap) * attack * snapDecay * 0.35;
        const double tailFade = (u > 0.85) ? ((1.0 - u) / 0.15) : 1.0;

        samples[i] = FloatToPcm16((body + snap) * tailFade * 0.28);
    }

    m_wavChomp = BuildWavBuffer(samples, kSampleRate);
}

void ProceduralAudio::SynthesizeTap() {
    // ~35 ms soft glass tap (1200-1600 Hz resonant dual-tone with rapid exponential decay).
    constexpr double durationSec = 0.035;
    const size_t count = static_cast<size_t>(kSampleRate * durationSec);
    std::vector<int16_t> samples(count);

    for (size_t i = 0; i < count; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(kSampleRate);
        const double u = static_cast<double>(i) / static_cast<double>(count - 1);

        const double attack = std::min(1.0, u / 0.04);
        const double env = attack * std::exp(-t * 135.0);
        const double tailFade = (u > 0.85) ? ((1.0 - u) / 0.15) : 1.0;

        const double tone1 = std::sin(2.0 * kPi * 1280.0 * t);
        const double tone2 = std::sin(2.0 * kPi * 1560.0 * t) * 0.45;
        const double signal = (tone1 + tone2) * env * tailFade * 0.22;
        samples[i] = FloatToPcm16(signal);
    }

    m_wavTap = BuildWavBuffer(samples, kSampleRate);
}

void ProceduralAudio::SynthesizePuff() {
    // ~75 ms soft comedic inflation "pup!" (warm pitch arc 155 -> 310 -> 215 Hz + muffled air whoosh)
    constexpr double durationSec = 0.075;
    const size_t count = static_cast<size_t>(kSampleRate * durationSec);
    std::vector<int16_t> samples(count);

    double phase = 0.0;
    double lpNoise = 0.0;
    uint32_t rng = 0x9F2C417Du;

    for (size_t i = 0; i < count; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(kSampleRate);
        const double u = static_cast<double>(i) / static_cast<double>(count - 1);

        // Quick rising-then-settling pitch arc
        const double freq = (u < 0.35)
            ? (155.0 + (310.0 - 155.0) * (u / 0.35))
            : (310.0 - (310.0 - 215.0) * ((u - 0.35) / 0.65));
        phase += 2.0 * kPi * freq / static_cast<double>(kSampleRate);

        const double attack = std::min(1.0, u / 0.08);
        const double decay = std::exp(-t * 36.0);
        const double tailFade = (u > 0.80) ? (0.5 * (1.0 + std::cos(kPi * (u - 0.80) / 0.20))) : 1.0;

        const double w = NextRandSigned(rng);
        lpNoise += (w - lpNoise) * 0.16;

        const double body = std::sin(phase) * attack * decay;
        const double air = lpNoise * attack * std::exp(-t * 50.0) * 0.18;
        samples[i] = FloatToPcm16((body + air) * tailFade * 0.30);
    }

    m_wavPuff = BuildWavBuffer(samples, kSampleRate);
}

void ProceduralAudio::SynthesizeAmbientLoop() {
    // Seamless 4.0-second warm aquarium filter / air-stone hum:
    // - Heavily low-passed brown noise (2-pole LP ~230 Hz, zero harsh white-noise hiss)
    // - Gentle DC/sub-bass blocker (~32 Hz)
    // - Sparse, ultra-soft low-pitched water bubble pulses (140..290 Hz) wrapped modulo N
    // - 0.45s equal-power crossfade between tail and head -> click-free infinite loop
    constexpr double kDurationSec = 4.0;
    constexpr double kCrossfadeSec = 0.45;
    const size_t N = static_cast<size_t>(kSampleRate * kDurationSec);
    const size_t fadeLen = static_cast<size_t>(kSampleRate * kCrossfadeSec);
    const size_t totalGen = N + fadeLen + 4096; // extra warmup prefix

    std::vector<double> raw(totalGen, 0.0);
    uint32_t rng = 0x51A7C0DEu;

    // 2nd-order cascaded low-pass at ~230 Hz (2*pi*230 / (2*pi*230 + 22050) ~= 0.0615)
    constexpr double kLpAlpha = 0.0615;
    // Gentle high-pass DC blocker (~32 Hz)
    constexpr double kHpCoeff = 0.991;

    double brown = 0.0;
    double lp1 = 0.0;
    double lp2 = 0.0;
    double hpOut = 0.0;
    double hpPrevIn = 0.0;

    for (size_t i = 0; i < totalGen; ++i) {
        const double w = NextRandSigned(rng);
        brown = std::clamp(brown * 0.992 + w * 0.055, -1.0, 1.0);

        lp1 += (brown - lp1) * kLpAlpha;
        lp2 += (lp1 - lp2) * kLpAlpha;

        hpOut = kHpCoeff * (hpOut + lp2 - hpPrevIn);
        hpPrevIn = lp2;

        raw[i] = hpOut;
    }

    // Discard 4096-sample filter warmup, then equal-power crossfade [N .. N+fadeLen) into [0 .. fadeLen)
    const size_t baseOff = 4096;
    std::vector<double> loop(N, 0.0);
    for (size_t i = 0; i < N; ++i) {
        loop[i] = raw[baseOff + i];
    }
    for (size_t i = 0; i < fadeLen; ++i) {
        const double u = static_cast<double>(i) / static_cast<double>(fadeLen);
        const double wHead = std::sin(u * (kPi * 0.5));
        const double wTail = std::cos(u * (kPi * 0.5));
        loop[i] = raw[baseOff + i] * wHead + raw[baseOff + N + i] * wTail;
    }

    // Subtle organic slow water-flow swell (exact integer cycle over 4.0s -> seamless)
    for (size_t i = 0; i < N; ++i) {
        const double u = static_cast<double>(i) / static_cast<double>(N);
        const double swell = 0.88 + 0.12 * std::sin(2.0 * kPi * u);
        loop[i] *= swell;
    }

    // Normalize base hum RMS/peak before layering subtle low-frequency bubble pulses
    double maxAbs = 1e-6;
    for (double s : loop) {
        maxAbs = std::max(maxAbs, std::fabs(s));
    }
    const double humScale = 0.34 / maxAbs;
    for (double& s : loop) {
        s *= humScale;
    }

    // Layer ~12 sparse, muffled low-frequency water bubble blips (wrapped modulo N)
    constexpr int kBubbleCount = 12;
    for (int b = 0; b < kBubbleCount; ++b) {
        const size_t startIdx = static_cast<size_t>(NextRand01(rng) * static_cast<double>(N)) % N;
        const double durSec = 0.042 + 0.028 * NextRand01(rng);
        const size_t bLen = static_cast<size_t>(kSampleRate * durSec);
        const double f0 = 135.0 + 65.0 * NextRand01(rng);
        const double f1 = f0 + 75.0 + 45.0 * NextRand01(rng);
        const double amp = 0.032 + 0.024 * NextRand01(rng);

        double phase = 0.0;
        for (size_t j = 0; j < bLen; ++j) {
            const double u = static_cast<double>(j) / static_cast<double>(bLen - 1);
            const double freq = f0 + (f1 - f0) * (u * u * 0.5 + u * 0.5);
            phase += 2.0 * kPi * freq / static_cast<double>(kSampleRate);
            const double env = 0.5 * (1.0 - std::cos(2.0 * kPi * u));
            loop[(startIdx + j) % N] += std::sin(phase) * env * amp;
        }
    }

    // Final gentle safety limiter & convert to 16-bit PCM
    m_ambientLoop.resize(N);
    for (size_t i = 0; i < N; ++i) {
        m_ambientLoop[i] = FloatToPcm16(std::tanh(loop[i] * 1.15) * 0.85);
    }
}

void ProceduralAudio::SynthesizeRainLoop() {
    // Seamless 4.0-second soft muffled surface rain patter ("lop bop" on water, zero shrill hiss)
    constexpr double kDurationSec = 4.0;
    constexpr double kCrossfadeSec = 0.45;
    const size_t N = static_cast<size_t>(kSampleRate * kDurationSec);
    const size_t fadeLen = static_cast<size_t>(kSampleRate * kCrossfadeSec);
    const size_t totalGen = N + fadeLen + 4096;

    std::vector<double> raw(totalGen, 0.0);
    uint32_t rng = 0x7A31E905u;

    // Soft band-limited warm rain bed (2-pole LP ~580 Hz + HP ~110 Hz)
    constexpr double kLpAlpha = 0.14;
    constexpr double kHpCoeff = 0.968;

    double lp1 = 0.0;
    double lp2 = 0.0;
    double hpOut = 0.0;
    double hpPrevIn = 0.0;

    for (size_t i = 0; i < totalGen; ++i) {
        const double w = NextRandSigned(rng);
        lp1 += (w - lp1) * kLpAlpha;
        lp2 += (lp1 - lp2) * kLpAlpha;
        hpOut = kHpCoeff * (hpOut + lp2 - hpPrevIn);
        hpPrevIn = lp2;
        raw[i] = hpOut;
    }

    const size_t baseOff = 4096;
    std::vector<double> loop(N, 0.0);
    for (size_t i = 0; i < N; ++i) {
        loop[i] = raw[baseOff + i];
    }
    for (size_t i = 0; i < fadeLen; ++i) {
        const double u = static_cast<double>(i) / static_cast<double>(fadeLen);
        const double wHead = std::sin(u * (kPi * 0.5));
        const double wTail = std::cos(u * (kPi * 0.5));
        loop[i] = raw[baseOff + i] * wHead + raw[baseOff + N + i] * wTail;
    }

    double maxAbs = 1e-6;
    for (double s : loop) maxAbs = std::max(maxAbs, std::fabs(s));
    const double bedScale = 0.11 / maxAbs;
    for (double& s : loop) s *= bedScale;

    // Layer ~90 soft muffled raindrop patters wrapped modulo N
    constexpr int kDropCount = 90;
    for (int d = 0; d < kDropCount; ++d) {
        const size_t startIdx = static_cast<size_t>(NextRand01(rng) * static_cast<double>(N)) % N;
        const double durSec = 0.014 + 0.012 * NextRand01(rng);
        const size_t dLen = static_cast<size_t>(kSampleRate * durSec);
        const double f0 = 380.0 + 380.0 * NextRand01(rng);
        const double f1 = f0 + 90.0 * (NextRand01(rng) - 0.35);
        const double amp = 0.045 + 0.050 * NextRand01(rng);

        double phase = 0.0;
        for (size_t j = 0; j < dLen; ++j) {
            const double t = static_cast<double>(j) / static_cast<double>(kSampleRate);
            const double u = static_cast<double>(j) / static_cast<double>(dLen - 1);
            const double freq = f0 + (f1 - f0) * u;
            phase += 2.0 * kPi * freq / static_cast<double>(kSampleRate);
            const double attack = std::min(1.0, u / 0.12);
            const double env = attack * std::exp(-t * 115.0);
            loop[(startIdx + j) % N] += std::sin(phase) * env * amp;
        }
    }

    // Gentle 1-pole rounding pass so every raindrop sounds warm & never sharp
    double smooth = loop[N - 1];
    m_rainLoop.resize(N);
    for (size_t i = 0; i < N; ++i) {
        smooth += (loop[i] - smooth) * 0.24;
        m_rainLoop[i] = FloatToPcm16(std::tanh(smooth * 1.2) * 0.80);
    }
}

} // namespace aq
