#include "Creatures.h"
#include <algorithm>
#include <cmath>

namespace aq {

namespace {

inline float NextRand01(uint32_t& state) {
    // xorshift32
    uint32_t x = state ? state : 0x6D2B79F5u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    state = x;
    return static_cast<float>(x & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

inline float RandRange(uint32_t& state, float lo, float hi) {
    return lo + (hi - lo) * NextRand01(state);
}

} // namespace

CreatureAsciiView GetCreatureAscii(SpeciesId species, bool facingRight, int animFrame) {
    CreatureAsciiView view{};
    switch (species) {
        case SpeciesId::CyanFish:
            view.lineCount = 1;
            view.maxChars = 7;
            view.lines[0] = facingRight ? L"><(((o>" : L"<o)))><";
            break;

        case SpeciesId::AmberFish:
            view.lineCount = 1;
            view.maxChars = 7;
            view.lines[0] = facingRight ? L"><(((^>" : L"<^)))><";
            break;

        case SpeciesId::MiniSchool:
            view.lineCount = 1;
            view.maxChars = 3;
            view.lines[0] = facingRight ? L"><>" : L"<><";
            break;

        case SpeciesId::Crab:
            view.lineCount = 3;
            view.maxChars = 8;
            if ((animFrame & 1) == 0) {
                view.lines[0] = L" \\/   \\/";
                view.lines[1] = L" (o _ o)";
                view.lines[2] = L" /|   |\\";
            } else {
                view.lines[0] = L" ()   ()";
                view.lines[1] = L" (o _ o)";
                view.lines[2] = L" \\|   |/";
            }
            break;

        case SpeciesId::Jellyfish:
            view.lineCount = 3;
            view.maxChars = 6;
            view.lines[0] = L" .--. ";
            view.lines[1] = L"( \u00B0\u00B0 )";
            view.lines[2] = (animFrame & 1) == 0 ? L" /|\\|\\" : L" |||||";
            break;

        case SpeciesId::Turtle:
            view.lineCount = 1;
            view.maxChars = 8;
            view.lines[0] = facingRight ? L"=((#))>\u00B0" : L"\u00B0<((#))=";
            break;

        case SpeciesId::MiniWhale:
            view.lineCount = 3;
            view.maxChars = 12;
            if (facingRight) {
                view.lines[0] = L"      .     ";
                view.lines[1] = L"  .--' '-.  ";
                view.lines[2] = L"<(   o    )>";
            } else {
                view.lines[0] = L"     .      ";
                view.lines[1] = L"  .-' '--.  ";
                view.lines[2] = L"<(    o   )>";
            }
            break;

        default:
            view.lineCount = 1;
            view.maxChars = 7;
            view.lines[0] = L"><(((o>";
            break;
    }
    return view;
}

float ComputeGrowthScale(int careXp) {
    if (careXp <= 0) return 1.0f;
    // Gentle logarithmic-like growth up to +12% around 200+ Care XP
    const float t = std::clamp(static_cast<float>(careXp) / 200.0f, 0.0f, 1.0f);
    return 1.0f + 0.12f * std::sqrt(t);
}

bool IsCalmSpecies(SpeciesId species) {
    return species == SpeciesId::Turtle || species == SpeciesId::MiniWhale;
}

float GetBaseSpeed(SpeciesId species) {
    switch (species) {
        case SpeciesId::CyanFish:   return 52.0f;
        case SpeciesId::AmberFish:  return 52.0f * 1.15f; // 15% faster than Classic Cyan
        case SpeciesId::MiniSchool: return 62.0f;
        case SpeciesId::Crab:       return 26.0f;
        case SpeciesId::Jellyfish:  return 18.0f;
        case SpeciesId::Turtle:     return 28.0f;
        case SpeciesId::MiniWhale:  return 24.0f;
        default:                    return 48.0f;
    }
}

void InitCreature(Creature& c,
                  SpeciesId species,
                  float workLeft,
                  float workTop,
                  float workRight,
                  float workBottom,
                  float dpiScale,
                  int careXp,
                  uint32_t& rngState) {
    c = Creature{};
    c.active = true;
    c.species = species;

    const float padX = 80.0f * dpiScale;
    const float minX = workLeft + padX;
    const float maxX = (std::max)(minX + 40.0f, workRight - padX);
    const float tankH = (std::max)(120.0f, workBottom - workTop);

    c.x = RandRange(rngState, minX, maxX);
    c.facingRight = NextRand01(rngState) >= 0.5f;

    const float dir = c.facingRight ? 1.0f : -1.0f;
    const float speed = GetBaseSpeed(species) * dpiScale * RandRange(rngState, 0.85f, 1.15f);

    switch (species) {
        case SpeciesId::Crab:
            // Sit cleanly above the 28px minimalist desk/shelf (3-line tall) and left of the FISH FOOD box
            c.x = RandRange(rngState, minX, (std::max)(minX + 40.0f, workRight - 170.0f * dpiScale));
            c.y = workBottom - 62.0f * dpiScale;
            c.vx = dir * speed;
            c.vy = 0.0f;
            break;

        case SpeciesId::Jellyfish:
            c.y = workTop + tankH * RandRange(rngState, 0.22f, 0.68f);
            c.vx = dir * speed * 0.55f;
            c.vy = -8.0f * dpiScale;
            break;

        case SpeciesId::Turtle:
            c.y = workTop + tankH * RandRange(rngState, 0.30f, 0.68f);
            c.vx = dir * speed;
            c.vy = RandRange(rngState, -4.0f, 4.0f) * dpiScale;
            break;

        case SpeciesId::MiniWhale:
            c.y = workTop + tankH * RandRange(rngState, 0.20f, 0.48f);
            c.vx = dir * speed;
            c.vy = 0.0f;
            break;

        case SpeciesId::MiniSchool:
            c.y = workTop + tankH * RandRange(rngState, 0.18f, 0.72f);
            c.vx = dir * speed;
            c.vy = RandRange(rngState, -10.0f, 10.0f) * dpiScale;
            break;

        case SpeciesId::CyanFish:
        case SpeciesId::AmberFish:
        default:
            c.y = workTop + tankH * RandRange(rngState, 0.14f, 0.76f);
            c.vx = dir * speed;
            c.vy = RandRange(rngState, -8.0f, 8.0f) * dpiScale;
            break;
    }

    c.targetVx = c.vx;
    c.targetVy = c.vy;
    c.phase = RandRange(rngState, 0.0f, 6.283185f);
    c.colorPhase = RandRange(rngState, 0.0f, 6.283185f);
    c.wanderTimer = RandRange(rngState, 1.5f, 4.5f);
    c.socialCooldown = RandRange(rngState, 4.0f, 12.0f);
    c.bubbleTimer = RandRange(rngState, 3.5f, 8.5f);
    c.growthScale = ComputeGrowthScale(careXp);
    c.resting = false;
    c.restTimer = 0.0f;
    c.restCooldown = RandRange(rngState, 6.0f, 14.0f);
    c.wakeTimer = RandRange(rngState, 0.6f, 1.0f);
}

void SyncCreaturesWithConfig(std::array<Creature, kMaxCreatures>& pool,
                             const AppConfig& config,
                             float workLeft,
                             float workTop,
                             float workRight,
                             float workBottom,
                             float dpiScale,
                             uint32_t& rngState) {
    const float growth = ComputeGrowthScale(config.careXp);

    for (size_t s = 0; s < kSpeciesCount; ++s) {
        const SpeciesId species = static_cast<SpeciesId>(s);
        const auto& cfg = config.creatures[s];
        const int desired = cfg.enabled
            ? std::clamp(cfg.count, 0, kSpeciesTable[s].maxCount)
            : 0;

        int current = 0;
        for (auto& c : pool) {
            if (c.active && c.species == species) {
                c.growthScale = growth;
                ++current;
            }
        }

        // Remove excess (from the back so older creatures persist)
        if (current > desired) {
            for (int i = static_cast<int>(pool.size()) - 1; i >= 0 && current > desired; --i) {
                if (pool[i].active && pool[i].species == species) {
                    pool[i].active = false;
                    --current;
                }
            }
        }

        // Add missing into free slots
        if (current < desired) {
            for (size_t i = 0; i < pool.size() && current < desired; ++i) {
                if (!pool[i].active) {
                    InitCreature(pool[i], species, workLeft, workTop, workRight, workBottom,
                                 dpiScale, config.careXp, rngState);
                    ++current;
                }
            }
        }
    }
}

} // namespace aq
