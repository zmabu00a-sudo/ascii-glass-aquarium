#include "AquariumSim.h"
#include <algorithm>
#include <cmath>

namespace aq {

namespace {

constexpr const wchar_t* kChompWords[3] = {
    L"*chomp*",
    L"*crunch*",
    L"*gulp*"
};

constexpr const wchar_t* kStarText = L"*";
constexpr const wchar_t* kHiText = L"hi!";
constexpr const wchar_t* kHeartText = L"<3";
constexpr const wchar_t* kPuffText = L"*puff!*";

inline float ClampVal(float v, float lo, float hi) {
    return (std::max)(lo, (std::min)(v, hi));
}

} // namespace

AquariumSim::AquariumSim() {
    RebuildSeaweed();
    RebuildMarineSnow();
    rareEventCooldown_ = RandRange(180.0f, 300.0f);
}

float AquariumSim::NextRand01() {
    uint32_t x = rngState_ ? rngState_ : 0x6D2B79F5u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rngState_ = x;
    return static_cast<float>(x & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

float AquariumSim::RandRange(float lo, float hi) {
    return lo + (hi - lo) * NextRand01();
}

void AquariumSim::Resize(float width,
                         float height,
                         float workLeft,
                         float workTop,
                         float workRight,
                         float workBottom,
                         float dpiScale,
                         float charWidth,
                         float charHeight) {
    width_ = (std::max)(320.0f, width);
    height_ = (std::max)(240.0f, height);
    workLeft_ = workLeft;
    workTop_ = workTop;
    workRight_ = (std::max)(workLeft + 320.0f, workRight);
    workBottom_ = (std::max)(workTop + 240.0f, workBottom);
    dpiScale_ = (std::max)(0.5f, dpiScale);
    charWidth_ = (std::max)(6.0f, charWidth);
    charHeight_ = (std::max)(12.0f, charHeight);

    foodBox_.UpdateLayout(workLeft_, workTop_, workRight_, workBottom_, dpiScale_, charWidth_, charHeight_);
    RebuildSeaweed();
    RebuildMarineSnow();

    // Clamp existing active creatures inside updated work area (above desk/shelf)
    const float marginX = 48.0f * dpiScale_;
    const float minY = workTop_ + 40.0f * dpiScale_;
    const float deskTopY = GetDeskTopY();
    const float crabFloorY = deskTopY - charHeight_ * 1.38f;
    const float crabMaxX = (std::max)(workLeft_ + marginX + 40.0f, foodBox_.GetRenderState().dockRect.left - 52.0f * dpiScale_);
    for (auto& c : creatures_) {
        if (!c.active) continue;
        if (c.species == SpeciesId::Crab) {
            c.x = ClampVal(c.x, workLeft_ + marginX, crabMaxX);
            c.y = crabFloorY;
        } else {
            c.x = ClampVal(c.x, workLeft_ + marginX, workRight_ - marginX);
            c.y = ClampVal(c.y, minY, deskTopY - 46.0f * dpiScale_);
        }
    }

    initialized_ = true;
}

void AquariumSim::SyncWithConfig(const AppConfig& config) {
    if (!config.foodBoxVisible && foodBox_.GetState() != FoodBoxState::Docked) {
        foodBox_.ForceDock();
    }
    SyncCreaturesWithConfig(creatures_, config, workLeft_, workTop_, workRight_, workBottom_, dpiScale_, rngState_);
}

void AquariumSim::RebuildSeaweed() {
    for (auto& s : seaweeds_) {
        s.active = false;
    }

    const float usableLeft = workLeft_ + 96.0f * dpiScale_;
    // Leave clear space on the right for the docked FISH FOOD box
    const float usableRight = (std::max)(usableLeft + 180.0f, workRight_ - 195.0f * dpiScale_);
    const float span = usableRight - usableLeft;
    const float airX = GetAirStoneX();
    const float airClear = 36.0f * dpiScale_;

    // Layer 1 (Background): 6-8 taller muted clumps (4..6 tiers), slower sway
    const int bgCount = std::clamp(static_cast<int>(span / (205.0f * dpiScale_)), 6, 8);
    // Layer 2 (Foreground): 5-6 shorter crisp clumps (2..3 tiers)
    const int fgCount = std::clamp(static_cast<int>(span / (260.0f * dpiScale_)), 5, 6);

    size_t idx = 0;
    const float bgStep = span / static_cast<float>(bgCount);
    for (int i = 0; i < bgCount && idx < seaweeds_.size(); ++i, ++idx) {
        auto& s = seaweeds_[idx];
        s.active = true;
        s.isBackground = true;
        float x = usableLeft + bgStep * (static_cast<float>(i) + 0.18f + 0.56f * NextRand01());
        if (std::fabs(x - airX) < airClear) {
            x += (x < airX ? -airClear : airClear);
        }
        s.x = ClampVal(x, usableLeft, usableRight);
        s.tiers = 4 + static_cast<int>(NextRand01() * 3.0f); // 4..6 tiers
        if (s.tiers > 6) s.tiers = 6;
        s.swayInterval = RandRange(1.05f, 1.55f);
        s.swayTimer = RandRange(0.0f, s.swayInterval);
        s.phase = (NextRand01() >= 0.5f) ? 1 : 0;
    }

    const float fgStep = span / static_cast<float>(fgCount);
    for (int i = 0; i < fgCount && idx < seaweeds_.size(); ++i, ++idx) {
        auto& s = seaweeds_[idx];
        s.active = true;
        s.isBackground = false;
        float x = usableLeft + fgStep * (static_cast<float>(i) + 0.25f + 0.50f * NextRand01());
        if (std::fabs(x - airX) < airClear) {
            x += (x < airX ? -airClear : airClear);
        }
        s.x = ClampVal(x, usableLeft, usableRight);
        s.tiers = 2 + static_cast<int>(NextRand01() * 2.0f); // 2..3 tiers
        if (s.tiers > 3) s.tiers = 3;
        s.swayInterval = RandRange(0.75f, 1.15f);
        s.swayTimer = RandRange(0.0f, s.swayInterval);
        s.phase = (NextRand01() >= 0.5f) ? 1 : 0;
    }
}

void AquariumSim::RebuildMarineSnow() {
    const float topY = GetWaterSurfaceY() + 20.0f * dpiScale_;
    const float botY = (std::max)(topY + 40.0f, GetDeskTopY() - 22.0f * dpiScale_);
    const float leftX = workLeft_ + 16.0f * dpiScale_;
    const float rightX = (std::max)(leftX + 80.0f, workRight_ - 16.0f * dpiScale_);

    for (size_t i = 0; i < marineSnow_.size(); ++i) {
        auto& p = marineSnow_[i];
        p.x = RandRange(leftX, rightX);
        p.y = RandRange(topY, botY);
        // Gentle drifting undercurrent across screen
        p.vx = RandRange(5.0f, 11.5f) * dpiScale_;
        p.bobPhase = RandRange(0.0f, 6.283185f);
        p.bobFreq = RandRange(0.35f, 0.78f);
        p.bobAmp = RandRange(2.0f, 4.8f) * dpiScale_;
        p.twinklePhase = RandRange(0.0f, 6.283185f);
        p.twinkleFreq = RandRange(0.55f, 1.15f); // Slow underwater firefly pulse
        p.baseAlpha = RandRange(0.28f, 0.45f);
        const float r = NextRand01();
        if (r < 0.40f) p.glyph = L'.';
        else if (r < 0.76f) p.glyph = L'\u00B7';
        else p.glyph = L'\u00B0';
    }
}

void AquariumSim::SpawnBubble(float x, float y, bool smallOnly, float speedScale) {
    for (auto& b : bubbles_) {
        if (!b.active) {
            b.active = true;
            b.x = x;
            b.y = y;
            b.vy = -RandRange(24.0f, 48.0f) * dpiScale_ * speedScale;
            b.swayPhase = RandRange(0.0f, 6.283185f);
            b.swayAmp = RandRange(6.0f, 16.0f) * dpiScale_ * (0.5f + 0.5f * speedScale);
            b.alpha = RandRange(0.75f, 1.0f);
            b.popping = false;
            b.popTimer = 0.0f;
            const float r = NextRand01();
            if (smallOnly) {
                b.glyph = (r < 0.65f) ? L'\u00B0' : L'o';
            } else {
                if (r < 0.50f) b.glyph = L'\u00B0';
                else if (r < 0.85f) b.glyph = L'o';
                else b.glyph = L'O';
            }
            return;
        }
    }
}

void AquariumSim::SpawnFoodBurst(float x, float y) {
    const int count = 3 + static_cast<int>(NextRand01() * 3.0f); // 3..5 pellets
    static constexpr wchar_t kPelletGlyphs[3] = { L'.', L'o', L'*' };

    for (int i = 0; i < count; ++i) {
        for (auto& p : pellets_) {
            if (!p.active) {
                p.active = true;
                p.x = x + RandRange(-14.0f, 14.0f) * dpiScale_;
                p.y = y + RandRange(-6.0f, 8.0f) * dpiScale_;
                p.vx = RandRange(-38.0f, 38.0f) * dpiScale_;
                p.vy = RandRange(18.0f, 46.0f) * dpiScale_;
                p.swayPhase = RandRange(0.0f, 6.283185f);
                p.age = 0.0f;
                p.maxLife = RandRange(12.0f, 15.0f);
                p.onFloor = false;
                p.glyph = kPelletGlyphs[static_cast<int>(NextRand01() * 3.0f) % 3];
                break;
            }
        }
    }
}

void AquariumSim::SpawnPopup(float x,
                             float y,
                             const wchar_t* text,
                             float vx,
                             float vy,
                             float duration,
                             bool isAccent) {
    for (auto& pop : popups_) {
        if (!pop.active) {
            pop.active = true;
            pop.x = x;
            pop.y = y;
            pop.vx = vx;
            pop.vy = vy;
            pop.age = 0.0f;
            pop.duration = duration;
            pop.text = text;
            pop.isAccent = isAccent;
            return;
        }
    }
}

void AquariumSim::SpawnTapRipple(float x, float y) {
    for (auto& r : ripples_) {
        if (!r.active) {
            r.active = true;
            r.x = x;
            r.y = y;
            r.age = 0.0f;
            r.duration = 0.60f;
            return;
        }
    }
}

void AquariumSim::OnMouseMove(float x, float y) {
    if (hasMouse_) {
        const float dx = x - mouseX_;
        const float dy = y - mouseY_;
        // Exponential smoothing for instantaneous speed estimate
        const float instVx = dx * 30.0f;
        const float instVy = dy * 30.0f;
        mouseVx_ = mouseVx_ * 0.55f + instVx * 0.45f;
        mouseVy_ = mouseVy_ * 0.55f + instVy * 0.45f;
        mouseSpeed_ = std::sqrt(mouseVx_ * mouseVx_ + mouseVy_ * mouseVy_);
    }
    hasMouse_ = true;
    mouseX_ = x;
    mouseY_ = y;
    mouseIdleTimer_ = 0.0f;

    foodBox_.OnMouseMove(x, y);
}

void AquariumSim::OnMouseLeftClick(float x, float y, const AppConfig& config) {
    float pourX = x;
    float pourY = y;
    const FoodBoxClickResult res = foodBox_.OnLeftClick(x, y, config.foodBoxVisible, pourX, pourY);
    if (res == FoodBoxClickResult::Fed) {
        SpawnFoodBurst(pourX, pourY);
        SpawnBubble(pourX, pourY, true);
        pendingBubbleSfx_ = true;
    }
}

void AquariumSim::OnMouseDoubleClick(float x, float y, const AppConfig& config) {
    // Only tap glass when NOT holding the food box and NOT clicking the docked food box
    if (foodBox_.GetState() != FoodBoxState::Docked) {
        return;
    }
    if (config.foodBoxVisible && foodBox_.IsPointInDock(x, y)) {
        return;
    }

    SpawnTapRipple(x, y);
    pendingTapSfx_ = true;

    // Startled Pufferfish rare event: double-clicking within ~260 px triggers PUFFED state
    if (rareEvent_.active && rareEvent_.type == RareEventType::Pufferfish && !rareEvent_.puffed) {
        const float pdx = rareEvent_.x - x;
        const float pdy = rareEvent_.y - y;
        const float puffR = 260.0f * dpiScale_;
        if ((pdx * pdx + pdy * pdy) <= puffR * puffR) {
            TriggerPufferfishPuff(true, nullptr);
        }
    }

    const float scatterRadius = 220.0f * dpiScale_;
    const float scatterRadiusSq = scatterRadius * scatterRadius;

    for (auto& c : creatures_) {
        if (!c.active || IsCalmSpecies(c.species)) {
            continue;
        }

        const float dx = c.x - x;
        const float dy = c.y - y;
        const float distSq = dx * dx + dy * dy;
        if (distSq < scatterRadiusSq) {
            const float dist = (std::max)(1.0f, std::sqrt(distSq));
            const float nx = dx / dist;
            const float ny = dy / dist;

            // MiniSchool is the most skittish species
            const float skittishMult = (c.species == SpeciesId::MiniSchool) ? 2.8f : 2.1f;
            const float burstSpeed = GetBaseSpeed(c.species) * dpiScale_ * skittishMult;

            c.scareTimer = 1.20f;
            c.vx = nx * burstSpeed;
            if (c.species != SpeciesId::Crab) {
                c.vy = ny * burstSpeed * 0.75f;
            }
            if (std::fabs(c.vx) > 2.0f) {
                c.facingRight = (c.vx >= 0.0f);
            }
        }
    }
}

void AquariumSim::OnMouseRightClick(const AppConfig& config) {
    foodBox_.OnRightClick(config.foodBoxVisible);
}

void AquariumSim::OnKeyboardActivity() {
    // Privacy-safe: only spawns 1-2 gentle small bubbles from just above the desk/shelf
    const int count = (NextRand01() < 0.55f) ? 1 : 2;
    const float deskTopY = GetDeskTopY();
    for (int i = 0; i < count; ++i) {
        const float bx = RandRange(workLeft_ + 60.0f * dpiScale_, workRight_ - 130.0f * dpiScale_);
        const float by = deskTopY - RandRange(8.0f, 22.0f) * dpiScale_;
        SpawnBubble(bx, by, true);
    }
    pendingBubbleSfx_ = true;
}

SimFrameEvents AquariumSim::Update(float dt, AppConfig& config) {
    dt = ClampVal(dt, 0.0f, kMaxDeltaTime);
    timeSec_ += dt;

    SimFrameEvents events{};
    if (pendingBubbleSfx_) {
        events.playBubble = true;
        pendingBubbleSfx_ = false;
    }
    if (pendingTapSfx_) {
        events.playTap = true;
        pendingTapSfx_ = false;
    }
    if (pendingPuffSfx_) {
        events.playPuff = true;
        pendingPuffSfx_ = false;
    }

    if (!config.foodBoxVisible && foodBox_.GetState() != FoodBoxState::Docked) {
        foodBox_.ForceDock();
    }

    // Decay mouse velocity smoothly when cursor stops moving
    mouseIdleTimer_ += dt;
    const float mouseDecay = std::exp(-5.0f * dt);
    mouseVx_ *= mouseDecay;
    mouseVy_ *= mouseDecay;
    mouseSpeed_ *= mouseDecay;

    foodBox_.Update(dt);
    UpdateSeaweed(dt);
    UpdateMarineSnow(dt);
    UpdateBubbles(dt);
    UpdateFoodPellets(dt);
    UpdatePopups(dt);
    UpdateRipples(dt);
    UpdateCreatures(dt, config, events);
    UpdateRareEvent(dt, config, events);
    UpdatePetals(dt, config);
    UpdateWakeSpecks(dt);
    UpdateRain(dt, config);

    const bool superChill = (config.aquariumPace == AquariumPace::SuperChill);

    // Air stone mini-stream at bottom-left
    // Super Chill: gentler, sparser (1-2 bubbles every 1.5-2.8s, ~30% slower rise)
    // Normal: 2-3 bubbles every 0.8-1.5s
    airStoneTimer_ -= dt;
    if (airStoneTimer_ <= 0.0f) {
        airStoneTimer_ = superChill ? RandRange(1.5f, 2.8f) : RandRange(0.8f, 1.5f);
        airStonePending_ = superChill
            ? ((NextRand01() < 0.55f) ? 1 : 2)
            : ((NextRand01() < 0.5f) ? 2 : 3);
        airStoneBurstTimer_ = 0.0f;
    }
    if (airStonePending_ > 0) {
        airStoneBurstTimer_ -= dt;
        if (airStoneBurstTimer_ <= 0.0f) {
            const float bx = GetAirStoneX() + RandRange(-9.0f, 9.0f) * dpiScale_;
            const float by = GetAirStoneY() - 6.0f * dpiScale_;
            SpawnBubble(bx, by, true, superChill ? 0.70f : 1.0f);
            --airStonePending_;
            airStoneBurstTimer_ = superChill ? RandRange(0.18f, 0.28f) : RandRange(0.11f, 0.18f);
        }
    }

    // Occasional ambient bottom bubble
    ambientBubbleTimer_ -= dt;
    if (ambientBubbleTimer_ <= 0.0f) {
        ambientBubbleTimer_ = superChill ? RandRange(2.4f, 4.8f) : RandRange(1.4f, 3.2f);
        const float bx = RandRange(workLeft_ + 95.0f * dpiScale_, workRight_ - 130.0f * dpiScale_);
        const float by = GetDeskTopY() - 10.0f * dpiScale_;
        SpawnBubble(bx, by, false, superChill ? 0.75f : 1.0f);
    }

    return events;
}

void AquariumSim::UpdateSeaweed(float dt) {
    for (auto& s : seaweeds_) {
        if (!s.active) continue;
        s.swayTimer += dt;
        if (s.swayTimer >= s.swayInterval) {
            s.swayTimer -= s.swayInterval;
            s.phase ^= 1;
        }
    }
}

void AquariumSim::UpdateMarineSnow(float dt) {
    const float topY = GetWaterSurfaceY() + 18.0f * dpiScale_;
    const float botY = (std::max)(topY + 40.0f, GetDeskTopY() - 18.0f * dpiScale_);
    const float leftX = workLeft_ - 10.0f * dpiScale_;
    const float rightX = workRight_ + 10.0f * dpiScale_;

    for (auto& p : marineSnow_) {
        p.x += p.vx * dt;
        p.bobPhase += p.bobFreq * dt;
        p.twinklePhase += p.twinkleFreq * dt;
        p.y += std::sin(p.bobPhase) * p.bobAmp * dt;

        if (p.x > rightX) {
            p.x = leftX;
            p.y = RandRange(topY, botY);
        }
        if (p.y < topY) p.y = topY;
        else if (p.y > botY) p.y = botY;
    }
}

void AquariumSim::UpdateBubbles(float dt) {
    const float surfaceY = GetWaterSurfaceY();
    constexpr float kPopDuration = 0.15f; // ~150 ms gentle '*' pop

    for (auto& b : bubbles_) {
        if (!b.active) continue;

        if (b.popping) {
            b.popTimer += dt;
            if (b.popTimer >= kPopDuration) {
                b.active = false;
            } else {
                const float t = b.popTimer / kPopDuration;
                b.alpha = 0.88f * (1.0f - t);
            }
            continue;
        }

        b.y += b.vy * dt;
        b.swayPhase += dt * 3.2f;
        b.x += std::sin(b.swayPhase) * b.swayAmp * dt;

        if (b.y <= surfaceY) {
            b.y = surfaceY;
            b.vy = 0.0f;
            b.popping = true;
            b.popTimer = 0.0f;
            b.glyph = L'*';
            b.alpha = 0.88f;
        }
    }
}

void AquariumSim::UpdateFoodPellets(float dt) {
    const float floorY = GetDeskTopY() - 8.0f * dpiScale_;
    const float drag = std::exp(-2.8f * dt);
    const float terminalSink = 24.0f * dpiScale_;

    for (auto& p : pellets_) {
        if (!p.active) continue;
        p.age += dt;
        if (p.age >= p.maxLife) {
            p.active = false;
            continue;
        }

        if (!p.onFloor) {
            p.vx *= drag;
            p.vy = p.vy * drag + terminalSink * (1.0f - drag);
            p.swayPhase += dt * 3.6f;

            p.x += (p.vx + std::sin(p.swayPhase) * 14.0f * dpiScale_) * dt;
            p.y += p.vy * dt;

            p.x = ClampVal(p.x, workLeft_ + 18.0f * dpiScale_, workRight_ - 18.0f * dpiScale_);
            if (p.y >= floorY) {
                p.y = floorY;
                p.vx = 0.0f;
                p.vy = 0.0f;
                p.onFloor = true;
            }
        }
    }
}

void AquariumSim::UpdatePopups(float dt) {
    for (auto& pop : popups_) {
        if (!pop.active) continue;
        pop.age += dt;
        if (pop.age >= pop.duration) {
            pop.active = false;
            continue;
        }
        pop.x += pop.vx * dt;
        pop.y += pop.vy * dt;
        pop.vx *= std::exp(-2.2f * dt);
    }
}

void AquariumSim::TriggerNextRareEvent() {
    constexpr int kCount = static_cast<int>(RareEventType::Count);
    const RareEventType type = static_cast<RareEventType>(manualTriggerCycle_ % kCount);
    manualTriggerCycle_ = (manualTriggerCycle_ + 1) % kCount;
    SpawnRareEvent(type, true);
    rareEventCooldown_ = RandRange(180.0f, 300.0f);
}

float AquariumSim::GetBiolumWaveFade() const {
    if (!rareEvent_.active || rareEvent_.type != RareEventType::BiolumWave || rareEvent_.duration <= 0.0f) {
        return 0.0f;
    }
    const float fadeIn = ClampVal(rareEvent_.phase / 2.5f, 0.0f, 1.0f);
    const float fadeOut = ClampVal((rareEvent_.duration - rareEvent_.phase) / 3.5f, 0.0f, 1.0f);
    return fadeIn * fadeOut;
}

void AquariumSim::InitBiolumWave() {
    const float surfaceY = GetWaterSurfaceY();
    const float deskTopY = GetDeskTopY();
    const float tankH = (std::max)(140.0f, deskTopY - surfaceY);
    const float spanW = (std::max)(200.0f, workRight_ - workLeft_);
    const float centerY = surfaceY + tankH * RandRange(0.36f, 0.58f);
    const float dir = rareEvent_.facingRight ? 1.0f : -1.0f;

    for (auto& p : biolumWave_) {
        p.active = true;
        // Stagger across ~55% of tank width entering from starting side so it streams in smoothly
        const float offsetFrac = NextRand01() * 0.55f;
        p.x = rareEvent_.facingRight
            ? (workLeft_ + spanW * offsetFrac - spanW * 0.15f)
            : (workRight_ - spanW * offsetFrac + spanW * 0.15f);
        p.baseY = ClampVal(centerY + RandRange(-52.0f, 52.0f) * dpiScale_,
                           surfaceY + 32.0f * dpiScale_,
                           deskTopY - 32.0f * dpiScale_);
        p.y = p.baseY;
        p.vx = dir * RandRange(54.0f, 84.0f) * dpiScale_;
        p.waveOffset = RandRange(0.0f, 6.283185f);
        p.waveAmp = RandRange(14.0f, 30.0f) * dpiScale_;
        p.twinklePhase = RandRange(0.0f, 6.283185f);
        p.twinkleFreq = RandRange(0.95f, 1.85f);
        p.baseAlpha = RandRange(0.45f, 0.78f);
        p.warmGold = (NextRand01() < 0.40f);
        const float r = NextRand01();
        if (r < 0.35f) p.glyph = L'.';
        else if (r < 0.70f) p.glyph = L'\u00B7';
        else p.glyph = L'*';
    }
}

void AquariumSim::SpawnRareEvent(RareEventType type, bool immediateEntry) {
    for (auto& p : biolumWave_) p.active = false;

    rareEvent_ = RareEventState{};
    rareEvent_.active = true;
    rareEvent_.type = type;
    lastRareEventType_ = static_cast<int>(type);
    rareEvent_.facingRight = (NextRand01() >= 0.5f);

    const float dir = rareEvent_.facingRight ? 1.0f : -1.0f;
    const float surfaceY = GetWaterSurfaceY();
    const float deskTopY = GetDeskTopY();
    const float tankH = (std::max)(140.0f, deskTopY - surfaceY);

    if (immediateEntry) {
        rareEvent_.x = rareEvent_.facingRight
            ? (workLeft_ + 22.0f * dpiScale_)
            : (workRight_ - 22.0f * dpiScale_);
    } else {
        rareEvent_.x = rareEvent_.facingRight
            ? (workLeft_ - 90.0f * dpiScale_)
            : (workRight_ + 90.0f * dpiScale_);
    }

    switch (type) {
        case RareEventType::Submarine:
            rareEvent_.y = surfaceY + tankH * RandRange(0.46f, 0.68f);
            rareEvent_.vx = dir * 28.0f * dpiScale_;
            rareEvent_.bubbleTimer = RandRange(0.7f, 1.4f);
            break;

        case RareEventType::Pufferfish:
            rareEvent_.y = surfaceY + tankH * RandRange(0.30f, 0.62f);
            rareEvent_.vx = dir * 34.0f * dpiScale_;
            break;

        case RareEventType::Anglerfish:
            rareEvent_.y = (std::min)(deskTopY - 52.0f * dpiScale_, surfaceY + tankH * RandRange(0.64f, 0.80f));
            rareEvent_.vx = dir * 22.0f * dpiScale_;
            break;

        case RareEventType::SurfaceRain:
            rareEvent_.duration = RandRange(25.0f, 35.0f);
            rareEvent_.y = surfaceY;
            rareEvent_.vx = 0.0f;
            break;

        case RareEventType::PaperBoat:
            rareEvent_.y = surfaceY + 1.0f * dpiScale_;
            rareEvent_.vx = dir * 16.0f * dpiScale_;
            rareEvent_.tiltDeg = 0.0f;
            break;

        case RareEventType::BiolumWave:
        default:
            rareEvent_.duration = 20.0f;
            rareEvent_.y = surfaceY + tankH * 0.48f;
            rareEvent_.vx = 0.0f;
            InitBiolumWave();
            break;
    }

    rareEvent_.baseY = rareEvent_.y;
}

void AquariumSim::TriggerPufferfishPuff(bool fromInputCallback, SimFrameEvents* events) {
    rareEvent_.puffed = true;
    rareEvent_.puffTimer = 4.5f;
    rareEvent_.vx *= 0.25f;

    SpawnPopup(rareEvent_.x,
               rareEvent_.y - charHeight_ * 1.45f,
               kPuffText,
               0.0f,
               -24.0f * dpiScale_,
               1.25f,
               true);
    SpawnBubble(rareEvent_.x, rareEvent_.y - charHeight_ * 0.8f, true, 0.85f);

    if (fromInputCallback) {
        pendingPuffSfx_ = true;
    } else if (events) {
        events->playPuff = true;
    }
}

void AquariumSim::UpdateRareEvent(float dt, const AppConfig& config, SimFrameEvents& events) {
    if (!rareEvent_.active) {
        if (config.rareEventsEnabled) {
            rareEventCooldown_ -= dt;
            if (rareEventCooldown_ <= 0.0f) {
                constexpr int kCount = static_cast<int>(RareEventType::Count);
                int nextType = (lastRareEventType_ + 1 + kCount) % kCount;
                for (int tries = 0; tries < 10; ++tries) {
                    const int cand = static_cast<int>(NextRand01() * static_cast<float>(kCount)) % kCount;
                    if (cand == lastRareEventType_) continue;
                    if (config.continuousSurfaceRain && cand == static_cast<int>(RareEventType::SurfaceRain)) continue;
                    nextType = cand;
                    break;
                }
                if (config.continuousSurfaceRain && nextType == static_cast<int>(RareEventType::SurfaceRain)) {
                    nextType = (nextType + 1) % kCount;
                }
                SpawnRareEvent(static_cast<RareEventType>(nextType), false);
                rareEventCooldown_ = RandRange(180.0f, 300.0f);
            }
        }
        return;
    }

    rareEvent_.phase += dt;
    const float paceMult = (config.aquariumPace == AquariumPace::SuperChill) ? 0.72f : 1.0f;
    const float dir = rareEvent_.facingRight ? 1.0f : -1.0f;
    const float surfaceY = GetWaterSurfaceY();
    const float deskTopY = GetDeskTopY();

    switch (rareEvent_.type) {
        case RareEventType::Submarine: {
            const float targetVx = dir * 28.0f * dpiScale_ * paceMult;
            rareEvent_.vx += (targetVx - rareEvent_.vx) * (std::min)(1.0f, dt * 2.0f);
            rareEvent_.x += rareEvent_.vx * dt;
            rareEvent_.y = rareEvent_.baseY + std::sin(rareEvent_.phase * 0.85f) * 5.0f * dpiScale_;

            rareEvent_.bubbleTimer -= dt;
            if (rareEvent_.bubbleTimer <= 0.0f) {
                rareEvent_.bubbleTimer = RandRange(1.0f, 2.1f);
                const float propX = rareEvent_.x - dir * charWidth_ * 7.2f;
                const float propY = rareEvent_.y + charHeight_ * 0.55f;
                SpawnBubble(propX, propY, true, 0.75f);
            }
            break;
        }

        case RareEventType::Pufferfish: {
            // Fast mouse swipe nearby also startles Pufferfish into PUFFED state
            if (!rareEvent_.puffed && rareEvent_.puffCooldown <= 0.0f
                && hasMouse_ && !foodBox_.IsHoldingOrFeeding()
                && mouseIdleTimer_ < 0.8f && mouseSpeed_ > 560.0f * dpiScale_) {
                const float dx = rareEvent_.x - mouseX_;
                const float dy = rareEvent_.y - mouseY_;
                const float swipeR = 160.0f * dpiScale_;
                if ((dx * dx + dy * dy) <= swipeR * swipeR) {
                    TriggerPufferfishPuff(false, &events);
                }
            }

            if (rareEvent_.puffed) {
                rareEvent_.puffTimer -= dt;
                const float targetVx = dir * 8.0f * dpiScale_;
                rareEvent_.vx += (targetVx - rareEvent_.vx) * (std::min)(1.0f, dt * 3.0f);
                rareEvent_.x += rareEvent_.vx * dt;
                rareEvent_.baseY = (std::max)(surfaceY + 42.0f * dpiScale_,
                                              rareEvent_.baseY - 4.0f * dpiScale_ * dt);
                rareEvent_.y = rareEvent_.baseY + std::sin(rareEvent_.phase * 2.5f) * 3.0f * dpiScale_;

                if (rareEvent_.puffTimer <= 0.0f) {
                    rareEvent_.puffed = false;
                    rareEvent_.puffCooldown = 1.6f;
                    rareEvent_.baseY = rareEvent_.y;
                }
            } else {
                if (rareEvent_.puffCooldown > 0.0f) {
                    rareEvent_.puffCooldown = (std::max)(0.0f, rareEvent_.puffCooldown - dt);
                }
                const float targetVx = dir * 34.0f * dpiScale_ * paceMult;
                rareEvent_.vx += (targetVx - rareEvent_.vx) * (std::min)(1.0f, dt * 2.2f);
                rareEvent_.x += rareEvent_.vx * dt;
                rareEvent_.y = rareEvent_.baseY + std::sin(rareEvent_.phase * 1.6f) * 5.0f * dpiScale_;
            }
            break;
        }

        case RareEventType::Anglerfish: {
            const float targetVx = dir * 22.0f * dpiScale_ * paceMult;
            rareEvent_.vx += (targetVx - rareEvent_.vx) * (std::min)(1.0f, dt * 2.0f);
            rareEvent_.x += rareEvent_.vx * dt;
            rareEvent_.y = rareEvent_.baseY + std::sin(rareEvent_.phase * 0.72f) * 4.0f * dpiScale_;
            break;
        }

        case RareEventType::SurfaceRain: {
            if (rareEvent_.phase >= rareEvent_.duration) {
                rareEvent_.active = false;
            }
            return;
        }

        case RareEventType::PaperBoat: {
            const float targetVx = dir * 16.0f * dpiScale_ * paceMult;
            rareEvent_.vx += (targetVx - rareEvent_.vx) * (std::min)(1.0f, dt * 2.0f);
            rareEvent_.x += rareEvent_.vx * dt;

            const float cellW = (std::max)(6.0f, charWidth_ * 0.68f);
            const float waveArg = ((rareEvent_.x - workLeft_) / cellW) * 0.34f + timeSec_ * 1.15f;
            rareEvent_.y = rareEvent_.baseY + std::sin(waveArg) * 2.2f * dpiScale_;
            rareEvent_.tiltDeg = std::cos(waveArg) * 4.5f;
            break;
        }

        case RareEventType::BiolumWave:
        default: {
            const bool allowWrap = (rareEvent_.phase < rareEvent_.duration - 4.0f);
            for (auto& p : biolumWave_) {
                if (!p.active) continue;
                p.x += p.vx * dt;
                p.twinklePhase += p.twinkleFreq * dt;
                p.y = ClampVal(p.baseY + std::sin(p.x * 0.008f + rareEvent_.phase * 0.9f + p.waveOffset) * p.waveAmp,
                               surfaceY + 24.0f * dpiScale_,
                               deskTopY - 24.0f * dpiScale_);

                if (rareEvent_.facingRight && p.x > workRight_ + 36.0f * dpiScale_) {
                    if (allowWrap) p.x = workLeft_ - 24.0f * dpiScale_;
                    else p.active = false;
                } else if (!rareEvent_.facingRight && p.x < workLeft_ - 36.0f * dpiScale_) {
                    if (allowWrap) p.x = workRight_ + 24.0f * dpiScale_;
                    else p.active = false;
                }
            }
            if (rareEvent_.phase >= rareEvent_.duration) {
                rareEvent_.active = false;
                for (auto& p : biolumWave_) p.active = false;
            }
            return;
        }
    }

    const float exitPad = (rareEvent_.type == RareEventType::PaperBoat) ? (120.0f * dpiScale_) : (175.0f * dpiScale_);
    if ((rareEvent_.facingRight && rareEvent_.x > workRight_ + exitPad)
        || (!rareEvent_.facingRight && rareEvent_.x < workLeft_ - exitPad)) {
        rareEvent_.active = false;
    }
}

void AquariumSim::SpawnRainDrop() {
    for (auto& d : rainDrops_) {
        if (!d.active) {
            d.active = true;
            d.x = RandRange(workLeft_ + 16.0f * dpiScale_, workRight_ - 16.0f * dpiScale_);
            d.y = workTop_ - RandRange(2.0f, 10.0f) * dpiScale_;
            d.vx = -RandRange(22.0f, 36.0f) * dpiScale_;
            d.vy = RandRange(105.0f, 155.0f) * dpiScale_;
            d.length = RandRange(9.0f, 14.0f) * dpiScale_;
            d.alpha = RandRange(0.36f, 0.54f);
            return;
        }
    }
}

void AquariumSim::SpawnRainRipple(float x, float y) {
    for (auto& r : rainRipples_) {
        if (!r.active) {
            r.active = true;
            r.x = x;
            r.y = y;
            r.age = 0.0f;
            r.duration = RandRange(0.45f, 0.65f);
            return;
        }
    }
}

void AquariumSim::UpdateRain(float dt, const AppConfig& config) {
    const bool rainWanted = config.continuousSurfaceRain
        || (rareEvent_.active
            && rareEvent_.type == RareEventType::SurfaceRain
            && rareEvent_.phase < (rareEvent_.duration - 3.0f));

    if (rainWanted) {
        rainIntensity_ = ClampVal(rainIntensity_ + dt / 2.2f, 0.0f, 1.0f);
    } else {
        rainIntensity_ = ClampVal(rainIntensity_ - dt / 2.8f, 0.0f, 1.0f);
    }

    if (rainIntensity_ > 0.03f) {
        rainSpawnTimer_ -= dt;
        if (rainSpawnTimer_ <= 0.0f) {
            SpawnRainDrop();
            rainSpawnTimer_ = RandRange(0.045f, 0.105f) / (std::max)(0.25f, rainIntensity_);
        }
    }

    const float surfaceY = GetWaterSurfaceY();
    for (auto& d : rainDrops_) {
        if (!d.active) continue;
        d.x += d.vx * dt;
        d.y += d.vy * dt;
        if (d.y >= surfaceY) {
            SpawnRainRipple(d.x, surfaceY);
            d.active = false;
        }
    }

    for (auto& r : rainRipples_) {
        if (!r.active) continue;
        r.age += dt;
        if (r.age >= r.duration) {
            r.active = false;
        }
    }
}

void AquariumSim::UpdateRipples(float dt) {
    for (auto& r : ripples_) {
        if (!r.active) continue;
        r.age += dt;
        if (r.age >= r.duration) {
            r.active = false;
        }
    }
}

void AquariumSim::SpawnPetal() {
    for (auto& p : petals_) {
        if (!p.active) {
            p.active = true;
            p.inWater = false;
            const float minX = workLeft_ + 60.0f * dpiScale_;
            const float maxX = (std::max)(minX + 60.0f * dpiScale_, workRight_ - 140.0f * dpiScale_);
            p.x = RandRange(minX, maxX);
            p.y = workTop_ - RandRange(2.0f, 8.0f) * dpiScale_;
            p.baseX = p.x;
            p.vy = RandRange(20.0f, 32.0f) * dpiScale_;
            p.driftX = RandRange(-6.0f, 10.0f) * dpiScale_;
            p.swayPhase = RandRange(0.0f, 6.283185f);
            p.swayFreq = RandRange(0.85f, 1.35f);
            p.swayAmp = RandRange(16.0f, 30.0f) * dpiScale_;
            p.age = 0.0f;
            p.maxWaterLife = RandRange(8.0f, 10.0f);
            p.warmIvory = (NextRand01() < 0.42f);
            const float r = NextRand01();
            if (r < 0.36f) p.glyph = L',';
            else if (r < 0.70f) p.glyph = L'\'';
            else p.glyph = L'~';
            return;
        }
    }
}

void AquariumSim::UpdatePetals(float dt, const AppConfig& config) {
    if (config.driftingPetalsEnabled) {
        petalSpawnTimer_ -= dt;
        if (petalSpawnTimer_ <= 0.0f) {
            petalSpawnTimer_ = RandRange(3.0f, 6.0f);
            int activeCount = 0;
            for (const auto& p : petals_) {
                if (p.active) ++activeCount;
            }
            if (activeCount < 7) {
                SpawnPetal();
            }
        }
    }

    const float surfaceY = GetWaterSurfaceY();
    const float deskTopY = GetDeskTopY();
    const float floorLimitY = deskTopY - 22.0f * dpiScale_;
    const float minX = workLeft_ + 16.0f * dpiScale_;
    const float maxX = workRight_ - 16.0f * dpiScale_;

    for (auto& p : petals_) {
        if (!p.active) continue;
        if (!p.inWater) {
            p.y += p.vy * dt;
            p.x += std::sin(p.swayPhase + p.y * 0.08f) * 8.0f * dpiScale_ * dt;
            if (p.y >= surfaceY) {
                p.y = surfaceY;
                p.inWater = true;
                p.baseX = p.x;
                p.age = 0.0f;
                const float targetDepth = (std::max)(80.0f * dpiScale_, (deskTopY - surfaceY) * 0.72f);
                p.vy = (targetDepth / p.maxWaterLife) * RandRange(0.76f, 0.98f);
                SpawnRainRipple(p.x, surfaceY);
            }
        } else {
            p.age += dt;
            if (p.age >= p.maxWaterLife || p.y >= floorLimitY) {
                p.active = false;
                continue;
            }
            p.swayPhase += p.swayFreq * dt;
            p.baseX += p.driftX * dt;
            p.x = ClampVal(p.baseX + std::sin(p.swayPhase) * p.swayAmp, minX, maxX);
            p.y += p.vy * dt;
        }
    }
}

void AquariumSim::SpawnWakeSpeck(float x, float y, float vx, float vy, bool fromJellyfish) {
    for (auto& w : wakeSpecks_) {
        if (!w.active) {
            w.active = true;
            w.x = x;
            w.y = y;
            w.vx = vx;
            w.vy = vy;
            w.age = 0.0f;
            w.duration = 1.2f;
            w.fromJellyfish = fromJellyfish;
            w.glyph = (NextRand01() < 0.60f) ? L'\u00B7' : L'\u00B0';
            return;
        }
    }
}

void AquariumSim::UpdateWakeSpecks(float dt) {
    const float drag = std::exp(-1.6f * dt);
    for (auto& w : wakeSpecks_) {
        if (!w.active) continue;
        w.age += dt;
        if (w.age >= w.duration) {
            w.active = false;
            continue;
        }
        w.x += w.vx * dt;
        w.y += w.vy * dt;
        w.vx *= drag;
        w.vy *= drag;
    }
}

void AquariumSim::UpdateCreatures(float dt, AppConfig& config, SimFrameEvents& events) {
    const float minX = workLeft_ + 54.0f * dpiScale_;
    const float maxX = (std::max)(minX + 60.0f, workRight_ - 54.0f * dpiScale_);
    const float deskTopY = GetDeskTopY();
    const float minY = workTop_ + 46.0f * dpiScale_;
    const float floorY = deskTopY - charHeight_ * 1.38f;
    const float swimMaxY = (std::max)(minY + 40.0f, deskTopY - 56.0f * dpiScale_);

    // Prevent Bottom Crab from ever walking into/behind the FISH FOOD box zone at bottom-right
    const float foodDockLeft = foodBox_.GetRenderState().dockRect.left;
    const float crabMinX = minX;
    const float crabMaxX = config.foodBoxVisible
        ? (std::max)(crabMinX + 60.0f, (std::min)(maxX, foodDockLeft - 52.0f * dpiScale_))
        : maxX;

    const float foodSearchRadius = 360.0f * dpiScale_;
    const float eatRadius = 26.0f * dpiScale_;
    const float socialDist = 70.0f * dpiScale_;
    const bool superChill = (config.aquariumPace == AquariumPace::SuperChill);
    const float paceSpeedMult = superChill ? 0.62f : 1.0f;
    const float turnEaseRate = superChill ? 0.85f : 1.4f;

    for (size_t i = 0; i < creatures_.size(); ++i) {
        auto& c = creatures_[i];
        if (!c.active) continue;

        c.phase += dt;
        if (c.scareTimer > 0.0f) c.scareTimer = (std::max)(0.0f, c.scareTimer - dt);
        if (c.socialCooldown > 0.0f) c.socialCooldown = (std::max)(0.0f, c.socialCooldown - dt);

        if (!superChill) {
            c.resting = false;
        }

        const float baseSpeed = GetBaseSpeed(c.species) * dpiScale_ * paceSpeedMult;

        // --- Species-specific timers & animations ---
        if (c.species == SpeciesId::Crab) {
            const float crabAnimInterval = c.resting ? 1.85f : (superChill ? 0.55f : 0.35f);
            c.animTimer += dt;
            if (c.animTimer >= crabAnimInterval) {
                c.animTimer -= crabAnimInterval;
                c.animFrame ^= 1;
            }
        } else if (c.species == SpeciesId::Jellyfish) {
            c.animTimer += dt;
            if (c.animTimer >= 1.15f) {
                c.animTimer -= 1.15f;
                c.animFrame ^= 1;
                if (c.animFrame == 1) {
                    // Contract -> gentle upward pulse
                    c.vy = -34.0f * dpiScale_;
                }
            }
            // Relax -> slow gravity sink
            c.vy += 20.0f * dpiScale_ * dt;
            c.vy = ClampVal(c.vy, -40.0f * dpiScale_, 18.0f * dpiScale_);

            // Bioluminescent wake specks trailing gently under jellyfish tentacles
            c.wakeTimer -= dt;
            if (c.wakeTimer <= 0.0f) {
                c.wakeTimer = RandRange(0.6f, 1.0f);
                SpawnWakeSpeck(
                    c.x + RandRange(-6.0f, 6.0f) * dpiScale_,
                    c.y + charHeight_ * 1.10f,
                    -c.vx * 0.12f,
                    RandRange(2.0f, 6.0f) * dpiScale_,
                    true);
            }
        } else if (c.species == SpeciesId::Turtle) {
            c.bubbleTimer -= dt;
            if (c.bubbleTimer <= 0.0f) {
                c.bubbleTimer = RandRange(6.5f, 11.5f);
                c.pendingBurstBubbles = 3;
                c.burstBubbleTimer = 0.0f;
            }
            if (c.pendingBurstBubbles > 0) {
                c.burstBubbleTimer -= dt;
                if (c.burstBubbleTimer <= 0.0f) {
                    const float mouthOff = c.facingRight ? (28.0f * dpiScale_) : (-28.0f * dpiScale_);
                    SpawnBubble(c.x + mouthOff, c.y - 4.0f * dpiScale_, true);
                    --c.pendingBurstBubbles;
                    c.burstBubbleTimer = 0.22f;
                }
            }
        } else if (c.species == SpeciesId::MiniWhale) {
            c.bubbleTimer -= dt;
            if (c.bubbleTimer <= 0.0f) {
                c.bubbleTimer = RandRange(7.5f, 13.0f);
                c.pendingBurstBubbles = (NextRand01() < 0.5f) ? 3 : 4;
                c.burstBubbleTimer = 0.0f;
            }
            if (c.pendingBurstBubbles > 0) {
                c.burstBubbleTimer -= dt;
                if (c.burstBubbleTimer <= 0.0f) {
                    const float spoutOffY = -charHeight_ * 1.4f;
                    SpawnBubble(c.x + RandRange(-6.0f, 6.0f) * dpiScale_, c.y + spoutOffY, false);
                    --c.pendingBurstBubbles;
                    c.burstBubbleTimer = 0.14f;
                }
            }

            // Bioluminescent wake specks trailing gently behind Mini Whale tail
            c.wakeTimer -= dt;
            if (c.wakeTimer <= 0.0f) {
                c.wakeTimer = RandRange(0.6f, 1.0f);
                const float tailX = c.x + (c.facingRight ? -charWidth_ * 6.2f : charWidth_ * 6.2f);
                const float tailY = c.y + charHeight_ * 0.45f + RandRange(-5.0f, 5.0f) * dpiScale_;
                SpawnWakeSpeck(
                    tailX,
                    tailY,
                    -c.vx * 0.10f,
                    RandRange(-3.0f, 3.0f) * dpiScale_,
                    false);
            }
        }

        // --- Steering: Food seeking ---
        int targetPelletIdx = -1;
        float bestPelletDistSq = foodSearchRadius * foodSearchRadius;

        if (c.scareTimer <= 0.0f && c.species != SpeciesId::MiniWhale) {
            for (size_t pi = 0; pi < pellets_.size(); ++pi) {
                const auto& p = pellets_[pi];
                if (!p.active) continue;

                // Crab specifically eats sunken pellets near the bottom floor (and outside food-box zone)
                if (c.species == SpeciesId::Crab) {
                    if (!p.onFloor && (floorY - p.y) > 95.0f * dpiScale_) continue;
                    if (p.x > crabMaxX + 12.0f * dpiScale_) continue;
                }

                const float dx = p.x - c.x;
                const float dy = p.y - c.y;
                const float dSq = dx * dx + dy * dy;
                if (dSq < bestPelletDistSq) {
                    bestPelletDistSq = dSq;
                    targetPelletIdx = static_cast<int>(pi);
                }
            }
        }

        if (targetPelletIdx >= 0) {
            c.resting = false;
            auto& p = pellets_[static_cast<size_t>(targetPelletIdx)];
            const float dx = p.x - c.x;
            const float dy = p.y - c.y;
            const float dist = (std::max)(1.0f, std::sqrt(dx * dx + dy * dy));

            const float chaseSpeed = baseSpeed * 1.55f;
            const float desiredVx = (dx / dist) * chaseSpeed;
            const float desiredVy = (c.species == SpeciesId::Crab) ? 0.0f : ((dy / dist) * chaseSpeed);

            c.vx += (desiredVx - c.vx) * (std::min)(1.0f, dt * 4.5f);
            if (c.species != SpeciesId::Crab && c.species != SpeciesId::Jellyfish) {
                c.vy += (desiredVy - c.vy) * (std::min)(1.0f, dt * 4.5f);
            }

            // Eat pellet!
            const bool crabReach = (c.species == SpeciesId::Crab)
                && (std::fabs(dx) < 32.0f * dpiScale_)
                && (p.onFloor || std::fabs(dy) < 34.0f * dpiScale_);

            if (dist <= eatRadius || crabReach) {
                p.active = false;
                events.playChomp = true;

                // Chomp word popup
                const wchar_t* word = kChompWords[static_cast<int>(NextRand01() * 3.0f) % 3];
                SpawnPopup(c.x, c.y - 16.0f * dpiScale_, word, 0.0f, -26.0f * dpiScale_, 1.05f, true);

                // 2-3 small star sparkles '*'
                const int stars = (NextRand01() < 0.5f) ? 2 : 3;
                for (int s = 0; s < stars; ++s) {
                    SpawnPopup(c.x + RandRange(-14.0f, 14.0f) * dpiScale_,
                               c.y + RandRange(-10.0f, 6.0f) * dpiScale_,
                               kStarText,
                               RandRange(-24.0f, 24.0f) * dpiScale_,
                               -RandRange(18.0f, 38.0f) * dpiScale_,
                               0.75f,
                               true);
                }

                // 1 celebration bubble
                SpawnBubble(c.x, c.y - 8.0f * dpiScale_, true);

                // Care XP & Milestone Unlocks
                const int prevXp = config.careXp;
                config.careXp += 1;
                events.careXpGained += 1;
                if (config.CheckAndApplyXpUnlocks(prevXp)) {
                    events.unlockedNewSpecies = true;
                }
                const float newGrowth = ComputeGrowthScale(config.careXp);
                for (auto& cr : creatures_) {
                    if (cr.active) cr.growthScale = newGrowth;
                }
            }
        } else if (c.scareTimer <= 0.0f) {
            // --- Chill Update: periodic RESTING state (hovering/resting 2-4s every 6-14s) ---
            if (superChill) {
                if (c.resting) {
                    c.restTimer -= dt;
                    const float restBrake = std::exp(-2.6f * dt);
                    c.vx *= restBrake;
                    if (c.species != SpeciesId::Jellyfish) {
                        c.vy *= restBrake;
                    }
                    if (c.restTimer <= 0.0f) {
                        c.resting = false;
                        c.restCooldown = RandRange(6.0f, 14.0f);
                        const float resumeDir = (NextRand01() < 0.72f)
                            ? (c.facingRight ? 1.0f : -1.0f)
                            : (c.facingRight ? -1.0f : 1.0f);
                        c.targetVx = resumeDir * baseSpeed * RandRange(0.70f, 1.05f);
                        c.targetVy = (c.species == SpeciesId::Crab || c.species == SpeciesId::MiniWhale)
                            ? 0.0f
                            : RandRange(-8.0f, 8.0f) * dpiScale_;
                        c.wanderTimer = RandRange(2.5f, 5.5f);
                    }
                } else {
                    c.restCooldown -= dt;
                    if (c.restCooldown <= 0.0f) {
                        const float restProb = (c.species == SpeciesId::Crab) ? 0.50f : 0.55f;
                        if (NextRand01() < restProb) {
                            c.resting = true;
                            c.restTimer = RandRange(2.0f, 4.0f);
                        } else {
                            c.restCooldown = RandRange(6.0f, 14.0f);
                        }
                    }
                }
            }

            if (!c.resting) {
                // --- Normal wandering ---
                c.wanderTimer -= dt;
                if (c.wanderTimer <= 0.0f) {
                    c.wanderTimer = superChill ? RandRange(3.0f, 6.5f) : RandRange(2.2f, 5.2f);
                    const float dir = (NextRand01() < 0.72f) ? (c.facingRight ? 1.0f : -1.0f) : (c.facingRight ? -1.0f : 1.0f);
                    c.targetVx = dir * baseSpeed * RandRange(0.75f, 1.15f);
                    if (c.species == SpeciesId::Crab || c.species == SpeciesId::MiniWhale) {
                        c.targetVy = 0.0f;
                    } else {
                        c.targetVy = RandRange(-14.0f, 14.0f) * dpiScale_ * paceSpeedMult;
                    }
                }

                c.vx += (c.targetVx - c.vx) * (std::min)(1.0f, dt * turnEaseRate);
                if (c.species != SpeciesId::Crab && c.species != SpeciesId::Jellyfish) {
                    c.vy += (c.targetVy - c.vy) * (std::min)(1.0f, dt * turnEaseRate);
                }
            }

            // --- MiniSchool boids cohesion & alignment (groups of 3-5) ---
            if (!c.resting && c.species == SpeciesId::MiniSchool) {
                float sumX = 0.0f, sumY = 0.0f, sumVx = 0.0f, sumVy = 0.0f;
                float sepX = 0.0f, sepY = 0.0f;
                int neighbors = 0;
                const float flockRadius = 155.0f * dpiScale_;
                const float sepRadius = 38.0f * dpiScale_;

                for (size_t j = 0; j < creatures_.size() && neighbors < 5; ++j) {
                    if (i == j || !creatures_[j].active || creatures_[j].species != SpeciesId::MiniSchool) continue;
                    const float dx = creatures_[j].x - c.x;
                    const float dy = creatures_[j].y - c.y;
                    const float dSq = dx * dx + dy * dy;
                    if (dSq < flockRadius * flockRadius && dSq > 1.0f) {
                        sumX += creatures_[j].x;
                        sumY += creatures_[j].y;
                        sumVx += creatures_[j].vx;
                        sumVy += creatures_[j].vy;
                        ++neighbors;

                        if (dSq < sepRadius * sepRadius) {
                            const float d = std::sqrt(dSq);
                            sepX -= (dx / d) * (sepRadius - d);
                            sepY -= (dy / d) * (sepRadius - d);
                        }
                    }
                }
                if (neighbors > 0) {
                    const float invN = 1.0f / static_cast<float>(neighbors);
                    const float cohX = (sumX * invN - c.x) * 0.45f;
                    const float cohY = (sumY * invN - c.y) * 0.45f;
                    const float aliX = (sumVx * invN - c.vx) * 0.85f;
                    const float aliY = (sumVy * invN - c.vy) * 0.85f;
                    c.vx += (cohX + aliX + sepX * 1.6f) * dt;
                    c.vy += (cohY + aliY + sepY * 1.6f) * dt;
                }
            }

            // --- Happy Amber Fish likes swimming near Classic Cyan Fish ---
            if (!c.resting && c.species == SpeciesId::AmberFish) {
                float bestDistSq = (260.0f * dpiScale_) * (260.0f * dpiScale_);
                int cyanIdx = -1;
                for (size_t j = 0; j < creatures_.size(); ++j) {
                    if (!creatures_[j].active || creatures_[j].species != SpeciesId::CyanFish) continue;
                    const float dx = creatures_[j].x - c.x;
                    const float dy = creatures_[j].y - c.y;
                    const float dSq = dx * dx + dy * dy;
                    if (dSq < bestDistSq && dSq > (65.0f * dpiScale_) * (65.0f * dpiScale_)) {
                        bestDistSq = dSq;
                        cyanIdx = static_cast<int>(j);
                    }
                }
                if (cyanIdx >= 0) {
                    const float dx = creatures_[static_cast<size_t>(cyanIdx)].x - c.x;
                    const float dy = creatures_[static_cast<size_t>(cyanIdx)].y - c.y;
                    c.vx += dx * 0.25f * dt;
                    c.vy += dy * 0.25f * dt;
                }
            }

            // --- Upper-layer fish curiosity toward Drifting Paper Boat ---
            if (!c.resting && rareEvent_.active && rareEvent_.type == RareEventType::PaperBoat
                && (c.species == SpeciesId::CyanFish || c.species == SpeciesId::AmberFish || c.species == SpeciesId::MiniSchool)) {
                const float surfaceY = GetWaterSurfaceY();
                if (c.y < surfaceY + (deskTopY - surfaceY) * 0.46f) {
                    const float peekX = rareEvent_.x;
                    const float peekY = surfaceY + 46.0f * dpiScale_;
                    const float dx = peekX - c.x;
                    const float dy = peekY - c.y;
                    const float distSq = dx * dx + dy * dy;
                    const float maxR = 250.0f * dpiScale_;
                    const float minR = 56.0f * dpiScale_;
                    if (distSq < maxR * maxR && distSq > 1.0f) {
                        const float dist = std::sqrt(distSq);
                        if (dist > minR && std::sin(c.phase * 0.45f) > 0.15f) {
                            c.vx += (dx / dist) * baseSpeed * 0.48f * dt;
                            c.vy += (dy / dist) * baseSpeed * 0.48f * dt;
                        } else if (dist <= minR) {
                            // Gently swim back down after peeking at the boat hull
                            c.vy += baseSpeed * 0.35f * dt;
                        }
                    }
                }
            }

            // --- Mouse curiosity (slow) & swipe dodge (fast) when NOT holding food box ---
            if (hasMouse_ && !foodBox_.IsHoldingOrFeeding() && mouseIdleTimer_ < 1.5f
                && !IsCalmSpecies(c.species) && c.species != SpeciesId::Crab) {
                const float dx = mouseX_ - c.x;
                const float dy = mouseY_ - c.y;
                const float distSq = dx * dx + dy * dy;
                const float fastThreshold = 620.0f * dpiScale_;

                if (mouseSpeed_ > fastThreshold) {
                    const float dodgeR = 140.0f * dpiScale_;
                    if (distSq < dodgeR * dodgeR && distSq > 1.0f) {
                        c.resting = false;
                        const float dist = std::sqrt(distSq);
                        c.vx -= (dx / dist) * baseSpeed * 2.2f * dt;
                        c.vy -= (dy / dist) * baseSpeed * 2.2f * dt;
                    }
                } else if (!c.resting) {
                    const float curiousR = 230.0f * dpiScale_;
                    const float politeR = 60.0f * dpiScale_;
                    if (distSq < curiousR * curiousR && distSq > politeR * politeR) {
                        const float dist = std::sqrt(distSq);
                        c.vx += (dx / dist) * baseSpeed * 0.55f * dt;
                        c.vy += (dy / dist) * baseSpeed * 0.55f * dt;
                    }
                }
            }
        } else {
            // Decelerate smoothly during scare recovery
            c.resting = false;
            const float calmDecay = std::exp(-1.5f * dt);
            c.vx *= calmDecay;
            c.vy *= calmDecay;
        }

        // Clamp max speeds
        const float maxSpd = baseSpeed * (c.scareTimer > 0.0f ? 2.9f : 1.75f);
        const float curSpd = std::sqrt(c.vx * c.vx + c.vy * c.vy);
        if (curSpd > maxSpd && curSpd > 0.01f) {
            const float scale = maxSpd / curSpd;
            c.vx *= scale;
            c.vy *= scale;
        }

        // Integrate position
        c.x += c.vx * dt;
        if (c.species == SpeciesId::Crab) {
            c.y = floorY;
            c.vy = 0.0f;
        } else if (c.resting) {
            // Ultra-gentle vertical wave bob while resting/hovering
            c.y += (c.vy + std::sin(c.phase * 1.45f) * 2.4f * dpiScale_) * dt;
        } else if (c.species == SpeciesId::MiniWhale) {
            c.y += std::sin(c.phase * 0.9f) * 4.5f * dpiScale_ * dt;
        } else {
            c.y += (c.vy + std::sin(c.phase * 2.1f) * 5.0f * dpiScale_) * dt;
        }

        // Soft tank boundaries (turn back cleanly; Crab stops before air stone and FISH FOOD box)
        const float speciesMinX = (c.species == SpeciesId::Crab) ? crabMinX : minX;
        const float speciesMaxX = (c.species == SpeciesId::Crab) ? crabMaxX : maxX;
        if (c.x < speciesMinX) {
            c.x = speciesMinX;
            c.vx = std::fabs(c.vx);
            c.targetVx = std::fabs(c.targetVx);
        } else if (c.x > speciesMaxX) {
            c.x = speciesMaxX;
            c.vx = -std::fabs(c.vx);
            c.targetVx = -std::fabs(c.targetVx);
        }

        if (c.species != SpeciesId::Crab) {
            const float topLim = (c.species == SpeciesId::MiniWhale) ? (workTop_ + 84.0f * dpiScale_) : minY;
            const float botLim = (c.species == SpeciesId::MiniWhale) ? (workTop_ + (workBottom_ - workTop_) * 0.55f) : swimMaxY;
            if (c.y < topLim) {
                c.y = topLim;
                c.vy = std::fabs(c.vy) * 0.5f;
                c.targetVy = std::fabs(c.targetVy);
            } else if (c.y > botLim) {
                c.y = botLim;
                c.vy = -std::fabs(c.vy) * 0.5f;
                c.targetVy = -std::fabs(c.targetVy);
            }
        }

        // Facing direction (hysteresis prevents rapid flickering)
        if (c.vx > 6.0f * dpiScale_) {
            c.facingRight = true;
        } else if (c.vx < -6.0f * dpiScale_) {
            c.facingRight = false;
        }

        // --- Crab-to-crab anti-overlap (< 90 px horizontal -> reverse & optional 'hi!') ---
        if (c.species == SpeciesId::Crab) {
            const float crabMinDist = 90.0f * dpiScale_;
            for (size_t j = i + 1; j < creatures_.size(); ++j) {
                auto& other = creatures_[j];
                if (!other.active || other.species != SpeciesId::Crab) continue;

                const float dx = other.x - c.x;
                const float absDx = std::fabs(dx);
                if (absDx < crabMinDist) {
                    const float push = (crabMinDist - absDx) * 0.5f;
                    const float spdC = (std::max)(baseSpeed * 0.9f, std::fabs(c.vx));
                    const float spdO = (std::max)(baseSpeed * 0.9f, std::fabs(other.vx));

                    if (dx >= 0.0f) {
                        c.x = (std::max)(minX, c.x - push);
                        other.x = (std::min)(crabMaxX, other.x + push);
                        c.vx = -spdC;
                        c.targetVx = -spdC;
                        c.facingRight = false;
                        other.vx = spdO;
                        other.targetVx = spdO;
                        other.facingRight = true;
                    } else {
                        c.x = (std::min)(crabMaxX, c.x + push);
                        other.x = (std::max)(minX, other.x - push);
                        c.vx = spdC;
                        c.targetVx = spdC;
                        c.facingRight = true;
                        other.vx = -spdO;
                        other.targetVx = -spdO;
                        other.facingRight = false;
                    }

                    if (c.socialCooldown <= 0.0f && other.socialCooldown <= 0.0f && NextRand01() < 0.45f) {
                        SpawnPopup((c.x + other.x) * 0.5f,
                                   floorY - charHeight_ * 1.45f,
                                   kHiText,
                                   0.0f,
                                   -18.0f * dpiScale_,
                                   1.25f,
                                   false);
                        c.socialCooldown = RandRange(8.0f, 13.0f);
                        other.socialCooldown = RandRange(8.0f, 13.0f);
                    }
                }
            }
        }

        // --- Social greetings ('hi!' / '<3') with 10-15s cooldown ---
        if (c.socialCooldown <= 0.0f && c.scareTimer <= 0.0f
            && (c.species == SpeciesId::CyanFish || c.species == SpeciesId::AmberFish || c.species == SpeciesId::MiniSchool)) {
            for (size_t j = i + 1; j < creatures_.size(); ++j) {
                auto& other = creatures_[j];
                if (!other.active || other.socialCooldown > 0.0f || other.scareTimer > 0.0f) continue;
                if (other.species != SpeciesId::CyanFish
                    && other.species != SpeciesId::AmberFish
                    && other.species != SpeciesId::MiniSchool) {
                    continue;
                }

                const float dx = other.x - c.x;
                const float dy = other.y - c.y;
                if (dx * dx + dy * dy < socialDist * socialDist) {
                    const bool preferHeart = (c.species == SpeciesId::AmberFish || other.species == SpeciesId::AmberFish)
                        ? (NextRand01() < 0.65f)
                        : (NextRand01() < 0.28f);
                    const wchar_t* msg = preferHeart ? kHeartText : kHiText;

                    SpawnPopup((c.x + other.x) * 0.5f,
                               (std::min)(c.y, other.y) - 18.0f * dpiScale_,
                               msg,
                               0.0f,
                               -18.0f * dpiScale_,
                               1.25f,
                               false);

                    c.socialCooldown = RandRange(10.0f, 15.0f);
                    other.socialCooldown = RandRange(10.0f, 15.0f);
                    break;
                }
            }
        }
    }

    if (events.unlockedNewSpecies) {
        SyncWithConfig(config);
    }
}

void AquariumSim::FillRuntimeCounts(int& activeCreatures, int& activeFood, int& activeBubbles) const {
    activeCreatures = 0;
    activeFood = 0;
    activeBubbles = 0;
    for (const auto& c : creatures_) {
        if (c.active) ++activeCreatures;
    }
    for (const auto& p : pellets_) {
        if (p.active) ++activeFood;
    }
    for (const auto& b : bubbles_) {
        if (b.active) ++activeBubbles;
    }
}

} // namespace aq
