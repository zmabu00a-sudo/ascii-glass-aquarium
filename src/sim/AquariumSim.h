#pragma once

#include "../core/AppConfig.h"
#include "Creatures.h"
#include "FoodBox.h"
#include <array>
#include <cstdint>

namespace aq {

inline constexpr size_t kMaxSeaweeds = 16;
inline constexpr size_t kMaxBubbles = 96;
inline constexpr size_t kMaxFoodPellets = 64;
inline constexpr size_t kMaxPopups = 32;
inline constexpr size_t kMaxRipples = 12;
inline constexpr size_t kMarineSnowCount = 24;
inline constexpr size_t kMaxRainDrops = 28;
inline constexpr size_t kMaxRainRipples = 24;
inline constexpr size_t kBiolumWaveCount = 32;
inline constexpr size_t kMaxPetals = 8;
inline constexpr size_t kMaxWakeSpecks = 32;

struct DriftingPetal {
    bool active = false;
    bool inWater = false;
    float x = 0.0f;
    float y = 0.0f;
    float baseX = 0.0f;
    float vy = 0.0f;
    float driftX = 0.0f;
    float swayPhase = 0.0f;
    float swayFreq = 1.1f;
    float swayAmp = 18.0f;
    float age = 0.0f;
    float maxWaterLife = 9.0f;
    bool warmIvory = false;
    wchar_t glyph = L',';
};

struct WakeSpeck {
    bool active = false;
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float age = 0.0f;
    float duration = 1.2f;
    bool fromJellyfish = false;
    wchar_t glyph = L'\u00B7';
};

struct RainDrop {
    bool active = false;
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;      // Slight gentle slant
    float vy = 0.0f;      // Gentle raindrop fall speed
    float length = 12.0f;
    float alpha = 0.45f;
};

struct RainRipple {
    bool active = false;
    float x = 0.0f;
    float y = 0.0f;
    float age = 0.0f;
    float duration = 0.55f; // '°' -> '~' -> fade out
};

struct BiolumParticle {
    bool active = false;
    float x = 0.0f;
    float baseY = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float waveOffset = 0.0f;
    float waveAmp = 18.0f;
    float twinklePhase = 0.0f;
    float twinkleFreq = 1.2f;
    float baseAlpha = 0.65f;
    bool warmGold = false;    // false = emerald-cyan, true = soft warm gold
    wchar_t glyph = L'.';     // '.', '·', '*'
};

struct MarineSnowParticle {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;          // Very gentle horizontal undercurrent
    float bobPhase = 0.0f;
    float bobFreq = 0.5f;
    float bobAmp = 3.0f;
    float twinklePhase = 0.0f;
    float twinkleFreq = 0.7f; // Slow bioluminescent breathing cycle
    float baseAlpha = 0.36f;  // 0.28 .. 0.45
    wchar_t glyph = L'.';     // '.', '·', or '°'
};

struct SeaweedClump {
    bool active = false;
    bool isBackground = false; // true = distant tall muted layer (4..6 tiers), false = foreground (2..3 tiers)
    float x = 0.0f;
    int tiers = 3;             // 4..6 background, 2..3 foreground
    float swayTimer = 0.0f;
    float swayInterval = 0.85f;
    int phase = 0;             // 0 or 1
};

struct Bubble {
    bool active = false;
    float x = 0.0f;
    float y = 0.0f;
    float vy = 0.0f;
    float swayPhase = 0.0f;
    float swayAmp = 0.0f;
    float alpha = 1.0f;
    wchar_t glyph = L'\u00B0'; // '°', 'o', 'O', or '*' when popping
    bool popping = false;
    float popTimer = 0.0f;
};

struct FoodPellet {
    bool active = false;
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float swayPhase = 0.0f;
    float age = 0.0f;
    float maxLife = 13.5f;  // 12..15s
    bool onFloor = false;
    wchar_t glyph = L'o';   // '.', 'o', '*'
};

struct TextPopup {
    bool active = false;
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float age = 0.0f;
    float duration = 1.0f;
    const wchar_t* text = nullptr; // Points to static literal (zero heap alloc)
    bool isAccent = false;         // true for stars/chomp, false for social hi!/<3
};

struct TapRipple {
    bool active = false;
    float x = 0.0f;
    float y = 0.0f;
    float age = 0.0f;
    float duration = 0.6f;
};

enum class RareEventType : uint8_t {
    Submarine = 0,
    Pufferfish = 1,
    Anglerfish = 2,
    SurfaceRain = 3,
    PaperBoat = 4,
    BiolumWave = 5,
    Count = 6
};

struct RareEventState {
    bool active = false;
    RareEventType type = RareEventType::Submarine;
    float x = 0.0f;
    float y = 0.0f;
    float baseY = 0.0f;
    float vx = 0.0f;
    bool facingRight = true;
    float phase = 0.0f;
    float duration = 0.0f;     // Timed duration for SurfaceRain (25-35s) & BiolumWave (20s)
    float tiltDeg = 0.0f;      // Gentle wave rocking tilt for PaperBoat
    float bubbleTimer = 0.0f;  // Submarine propeller bubble timer
    bool puffed = false;       // Pufferfish PUFFED state
    float puffTimer = 0.0f;    // Remaining PUFFED duration (~4.5s)
    float puffCooldown = 0.0f; // Brief cooldown after deflating
};

struct SimFrameEvents {
    bool playBubble = false;
    bool playChomp = false;
    bool playTap = false;
    bool playPuff = false;
    int careXpGained = 0;
    bool unlockedNewSpecies = false;
};

class AquariumSim {
public:
    AquariumSim();

    // Initializes or resizes tank bounds & work area (above taskbar).
    void Resize(float width,
                float height,
                float workLeft,
                float workTop,
                float workRight,
                float workBottom,
                float dpiScale,
                float charWidth,
                float charHeight);

    // Reconciles active creatures with AppConfig without resetting existing positions.
    void SyncWithConfig(const AppConfig& config);

    // Advances physics & AI by dt (seconds, clamped <= 0.05s).
    // Updates config.careXp and unlocks milestones automatically when creatures eat.
    SimFrameEvents Update(float dt, AppConfig& config);

    // Desktop interaction inputs (client-space pixels).
    void OnMouseMove(float x, float y);
    void OnMouseLeftClick(float x, float y, const AppConfig& config);
    void OnMouseDoubleClick(float x, float y, const AppConfig& config);
    void OnMouseRightClick(const AppConfig& config);
    void OnKeyboardActivity();

    // Read-only accessors for renderer (zero-copy, fixed-capacity pools).
    const std::array<Creature, kMaxCreatures>& GetCreatures() const { return creatures_; }
    const std::array<SeaweedClump, kMaxSeaweeds>& GetSeaweeds() const { return seaweeds_; }
    const std::array<Bubble, kMaxBubbles>& GetBubbles() const { return bubbles_; }
    const std::array<FoodPellet, kMaxFoodPellets>& GetFoodPellets() const { return pellets_; }
    const std::array<TextPopup, kMaxPopups>& GetPopups() const { return popups_; }
    const std::array<TapRipple, kMaxRipples>& GetRipples() const { return ripples_; }
    const std::array<MarineSnowParticle, kMarineSnowCount>& GetMarineSnow() const { return marineSnow_; }
    const std::array<RainDrop, kMaxRainDrops>& GetRainDrops() const { return rainDrops_; }
    const std::array<RainRipple, kMaxRainRipples>& GetRainRipples() const { return rainRipples_; }
    const std::array<BiolumParticle, kBiolumWaveCount>& GetBiolumWave() const { return biolumWave_; }
    const std::array<DriftingPetal, kMaxPetals>& GetDriftingPetals() const { return petals_; }
    const std::array<WakeSpeck, kMaxWakeSpecks>& GetWakeSpecks() const { return wakeSpecks_; }
    const RareEventState& GetRareEvent() const { return rareEvent_; }
    const FoodBox& GetFoodBox() const { return foodBox_; }

    float GetRainIntensity() const { return rainIntensity_; }
    float GetBiolumWaveFade() const;

    // Manually triggers the next rare event in 6-event rotation.
    void TriggerNextRareEvent();

    float GetTimeSec() const { return timeSec_; }
    float GetWorkBottom() const { return workBottom_; }
    float GetDeskTopY() const { return workBottom_ - 28.0f * dpiScale_; }
    float GetWaterSurfaceY() const { return workTop_ + 14.0f * dpiScale_; }
    float GetAirStoneX() const { return workLeft_ + (workRight_ - workLeft_) * 0.28f; }
    float GetAirStoneY() const { return GetDeskTopY() - 11.0f * dpiScale_; }
    float GetWorkTop() const { return workTop_; }
    float GetWorkLeft() const { return workLeft_; }
    float GetWorkRight() const { return workRight_; }
    float GetDpiScale() const { return dpiScale_; }

    void FillRuntimeCounts(int& activeCreatures, int& activeFood, int& activeBubbles) const;

private:
    void RebuildSeaweed();
    void RebuildMarineSnow();
    void SpawnBubble(float x, float y, bool smallOnly = false, float speedScale = 1.0f);
    void SpawnFoodBurst(float x, float y);
    void SpawnPopup(float x, float y, const wchar_t* text, float vx, float vy, float duration, bool isAccent);
    void SpawnTapRipple(float x, float y);

    void UpdateSeaweed(float dt);
    void UpdateMarineSnow(float dt);
    void UpdateBubbles(float dt);
    void UpdateFoodPellets(float dt);
    void UpdatePopups(float dt);
    void UpdateRipples(float dt);
    void UpdateCreatures(float dt, AppConfig& config, SimFrameEvents& events);
    void SpawnRareEvent(RareEventType type, bool immediateEntry);
    void UpdateRareEvent(float dt, const AppConfig& config, SimFrameEvents& events);
    void TriggerPufferfishPuff(bool fromInputCallback, SimFrameEvents* events);
    void SpawnRainDrop();
    void SpawnRainRipple(float x, float y);
    void UpdateRain(float dt, const AppConfig& config);
    void InitBiolumWave();
    void SpawnPetal();
    void UpdatePetals(float dt, const AppConfig& config);
    void SpawnWakeSpeck(float x, float y, float vx, float vy, bool fromJellyfish);
    void UpdateWakeSpecks(float dt);

    float NextRand01();
    float RandRange(float lo, float hi);

    std::array<Creature, kMaxCreatures> creatures_{};
    std::array<SeaweedClump, kMaxSeaweeds> seaweeds_{};
    std::array<Bubble, kMaxBubbles> bubbles_{};
    std::array<FoodPellet, kMaxFoodPellets> pellets_{};
    std::array<TextPopup, kMaxPopups> popups_{};
    std::array<TapRipple, kMaxRipples> ripples_{};
    std::array<MarineSnowParticle, kMarineSnowCount> marineSnow_{};
    std::array<RainDrop, kMaxRainDrops> rainDrops_{};
    std::array<RainRipple, kMaxRainRipples> rainRipples_{};
    std::array<BiolumParticle, kBiolumWaveCount> biolumWave_{};
    std::array<DriftingPetal, kMaxPetals> petals_{};
    std::array<WakeSpeck, kMaxWakeSpecks> wakeSpecks_{};
    RareEventState rareEvent_{};
    FoodBox foodBox_{};

    float width_ = 1920.0f;
    float height_ = 1080.0f;
    float workLeft_ = 0.0f;
    float workTop_ = 0.0f;
    float workRight_ = 1920.0f;
    float workBottom_ = 1040.0f;
    float dpiScale_ = 1.0f;
    float charWidth_ = 10.5f;
    float charHeight_ = 22.0f;

    float timeSec_ = 0.0f;
    float ambientBubbleTimer_ = 0.8f;
    float airStoneTimer_ = 0.6f;
    int airStonePending_ = 0;
    float airStoneBurstTimer_ = 0.0f;
    float rareEventCooldown_ = 220.0f;
    int lastRareEventType_ = -1;
    int manualTriggerCycle_ = 0;
    float rainIntensity_ = 0.0f;
    float rainSpawnTimer_ = 0.0f;
    float petalSpawnTimer_ = 2.0f;

    // Mouse tracking for slow curiosity vs fast swipe dodge
    bool hasMouse_ = false;
    float mouseX_ = 0.0f;
    float mouseY_ = 0.0f;
    float mouseVx_ = 0.0f;
    float mouseVy_ = 0.0f;
    float mouseSpeed_ = 0.0f;
    float mouseIdleTimer_ = 10.0f;

    // Deferred audio flags from input events (delivered on next Update)
    bool pendingBubbleSfx_ = false;
    bool pendingTapSfx_ = false;
    bool pendingPuffSfx_ = false;

    uint32_t rngState_ = 0xA5C11A01u;
    bool initialized_ = false;
};

} // namespace aq
