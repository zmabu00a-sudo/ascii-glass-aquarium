#pragma once

#include "../core/AppConfig.h"
#include <array>

namespace aq {

inline constexpr size_t kMaxCreatures = 64;

struct CreatureAsciiView {
    const wchar_t* lines[3] = { nullptr, nullptr, nullptr };
    int lineCount = 1;
    int maxChars = 1;
};

struct Creature {
    bool active = false;
    SpeciesId species = SpeciesId::CyanFish;

    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    bool facingRight = true;

    float animTimer = 0.0f;
    int animFrame = 0;

    float phase = 0.0f;          // Continuous oscillation & color motion phase
    float wanderTimer = 0.0f;
    float targetVx = 0.0f;
    float targetVy = 0.0f;

    float scareTimer = 0.0f;     // >0 when startled by glass tap (1.2s)
    float socialCooldown = 0.0f; // 10-15s cooldown between hi! / <3
    float bubbleTimer = 0.0f;    // Turtle 3-bubble trail / Whale 3-4 bubble spout
    int pendingBurstBubbles = 0;
    float burstBubbleTimer = 0.0f;

    float growthScale = 1.0f;    // Subtle growth from Care XP (1.00 .. 1.12)
    float colorPhase = 0.0f;     // Per-creature color motion phase offset

    // Chill Update: RESTING state (periodically glides to a gentle hover/pause)
    bool resting = false;
    float restTimer = 0.0f;      // Remaining seconds of current RESTING state (2..4s)
    float restCooldown = 8.0f;   // Countdown until next rest opportunity (6..14s)

    // Poetic Update: Bioluminescent wake timer for Jellyfish & MiniWhale (0.6..1.0s)
    float wakeTimer = 0.8f;
};

// Returns static UTF-16 ASCII art lines for a creature (zero heap allocation).
CreatureAsciiView GetCreatureAscii(SpeciesId species, bool facingRight, int animFrame);

// Computes subtle visual scale multiplier based on Care XP (1.00 .. 1.12).
float ComputeGrowthScale(int careXp);

// Returns true if this species is calm and ignores glass-tap scatter (Turtle & MiniWhale).
bool IsCalmSpecies(SpeciesId species);

// Returns base horizontal cruise speed in logical px/sec (at 1.0 DPI scale).
float GetBaseSpeed(SpeciesId species);

// Initializes a newly spawned creature inside the tank work area.
void InitCreature(Creature& c,
                  SpeciesId species,
                  float workLeft,
                  float workTop,
                  float workRight,
                  float workBottom,
                  float dpiScale,
                  int careXp,
                  uint32_t& rngState);

// Reconciles active creatures in the fixed pool with AppConfig species enable/count flags.
// Preserves existing creatures wherever possible and never kills them arbitrarily.
void SyncCreaturesWithConfig(std::array<Creature, kMaxCreatures>& pool,
                             const AppConfig& config,
                             float workLeft,
                             float workTop,
                             float workRight,
                             float workBottom,
                             float dpiScale,
                             uint32_t& rngState);

} // namespace aq
