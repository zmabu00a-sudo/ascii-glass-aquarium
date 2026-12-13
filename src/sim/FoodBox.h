#pragma once

#include "../core/AppConfig.h"

namespace aq {

enum class FoodBoxState : int {
    Docked = 0,
    Holding = 1,
    Feeding = 2,
    ReturnToDock = 3
};

enum class FoodBoxClickResult : int {
    None = 0,
    PickedUp = 1,
    Fed = 2,
    ReturnedToDock = 3
};

struct RectF {
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;

    float Width() const { return right - left; }
    float Height() const { return bottom - top; }
    float CenterX() const { return (left + right) * 0.5f; }
    float CenterY() const { return (top + bottom) * 0.5f; }

    bool Contains(float x, float y) const {
        return x >= left && x <= right && y >= top && y <= bottom;
    }
};

struct FoodBoxRenderState {
    FoodBoxState state = FoodBoxState::Docked;
    float centerX = 0.0f;
    float centerY = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    float lidHeight = 0.0f;
    float rotationDeg = 0.0f;
    float hoverLift = 0.0f;
    bool hovered = false;

    RectF dockRect{};
    RectF dropZoneRect{};
    float dropZoneAlpha = 0.0f;
    bool dropZoneHovered = false;
};

class FoodBox {
public:
    static constexpr int kBoxLineCount = 4;
    static const wchar_t* const* GetAsciiLines();

    void UpdateLayout(float workLeft,
                      float workTop,
                      float workRight,
                      float workBottom,
                      float dpiScale,
                      float charWidth,
                      float charHeight);

    void Update(float dt);

    void OnMouseMove(float x, float y);

    FoodBoxClickResult OnLeftClick(float x,
                                   float y,
                                   bool visible,
                                   float& outPourX,
                                   float& outPourY);

    bool OnRightClick(bool visible);

    void ForceDock();

    FoodBoxState GetState() const { return state_; }
    bool IsHoldingOrFeeding() const {
        return state_ == FoodBoxState::Holding || state_ == FoodBoxState::Feeding;
    }
    bool IsPointInDock(float x, float y) const { return dockRect_.Contains(x, y); }

    FoodBoxRenderState GetRenderState() const;

private:
    void BeginReturnToDock();

    FoodBoxState state_ = FoodBoxState::Docked;

    RectF dockRect_{};
    RectF dropZoneRect_{};
    float dpiScale_ = 1.0f;

    float curX_ = 0.0f;
    float curY_ = 0.0f;
    float curRotDeg_ = 0.0f;

    float mouseX_ = 0.0f;
    float mouseY_ = 0.0f;
    bool hovered_ = false;
    bool dropZoneHovered_ = false;

    // Feeding pour tilt (~135 deg) & shake (~240 ms)
    float feedTimer_ = 0.0f;
    static constexpr float kFeedShakeDuration = 0.24f;

    // Smooth hover lift when docked (0 .. 3px * dpiScale)
    float hoverLift_ = 0.0f;
    float lidHeight_ = 9.0f;

    // Return-to-dock smooth lerp (~0.25 s)
    float returnTimer_ = 0.0f;
    float returnStartX_ = 0.0f;
    float returnStartY_ = 0.0f;
    float returnStartRot_ = 0.0f;
    static constexpr float kReturnDuration = 0.25f;

    // Drop zone fade alpha
    float dropZoneAlpha_ = 0.0f;
};

} // namespace aq
