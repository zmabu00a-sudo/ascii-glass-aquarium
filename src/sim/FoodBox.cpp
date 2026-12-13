#include "FoodBox.h"
#include <algorithm>
#include <cmath>

namespace aq {

namespace {

constexpr const wchar_t* kFoodBoxLines[FoodBox::kBoxLineCount] = {
    L"FISH",
    L"FOOD",
    L"><(((o>",
    L"FLAKES"
};

inline float EaseOutCubic(float t) {
    const float inv = 1.0f - std::clamp(t, 0.0f, 1.0f);
    return 1.0f - inv * inv * inv;
}

} // namespace

const wchar_t* const* FoodBox::GetAsciiLines() {
    return kFoodBoxLines;
}

void FoodBox::UpdateLayout(float workLeft,
                           float workTop,
                           float workRight,
                           float workBottom,
                           float dpiScale,
                           float charWidth,
                           float charHeight) {
    (void)workTop;
    dpiScale_ = (std::max)(0.5f, dpiScale);

    // Desk/shelf surface sits 28 logical px above workBottom (taskbar top)
    const float deskTopY = workBottom - 28.0f * dpiScale_;

    // Vertical shaker-style FISH FOOD box (~78 x 110 logical px) resting on the desk
    const float boxW = 78.0f * dpiScale_;
    const float boxH = 110.0f * dpiScale_;
    lidHeight_ = 9.0f * dpiScale_;

    const float marginRight = 28.0f * dpiScale_;

    dockRect_.right = workRight - marginRight;
    dockRect_.left = dockRect_.right - boxW;
    dockRect_.bottom = deskTopY;
    dockRect_.top = dockRect_.bottom - boxH;

    // Bottom-left drop zone resting just above the desk surface
    const float dropW = (std::max)(118.0f * dpiScale_, charWidth * 11.0f + 20.0f * dpiScale_);
    const float dropH = (std::max)(42.0f * dpiScale_, charHeight * 2.0f + 10.0f * dpiScale_);
    const float marginLeft = 28.0f * dpiScale_;

    dropZoneRect_.left = workLeft + marginLeft;
    dropZoneRect_.right = dropZoneRect_.left + dropW;
    dropZoneRect_.bottom = deskTopY - 4.0f * dpiScale_;
    dropZoneRect_.top = dropZoneRect_.bottom - dropH;

    if (state_ == FoodBoxState::Docked) {
        curX_ = dockRect_.CenterX();
        curY_ = dockRect_.CenterY();
        curRotDeg_ = 0.0f;
    }
}

void FoodBox::Update(float dt) {
    const float targetDropAlpha = IsHoldingOrFeeding() ? 1.0f : 0.0f;
    const float fadeSpeed = 6.0f;
    if (dropZoneAlpha_ < targetDropAlpha) {
        dropZoneAlpha_ = (std::min)(targetDropAlpha, dropZoneAlpha_ + dt * fadeSpeed);
    } else if (dropZoneAlpha_ > targetDropAlpha) {
        dropZoneAlpha_ = (std::max)(targetDropAlpha, dropZoneAlpha_ - dt * fadeSpeed);
    }

    const float targetLift = (state_ == FoodBoxState::Docked && hovered_) ? (3.0f * dpiScale_) : 0.0f;
    hoverLift_ += (targetLift - hoverLift_) * (std::min)(1.0f, dt * 16.0f);

    switch (state_) {
        case FoodBoxState::Docked:
            curX_ = dockRect_.CenterX();
            curY_ = dockRect_.CenterY() - hoverLift_;
            curRotDeg_ = 0.0f;
            break;

        case FoodBoxState::Holding:
            curX_ = mouseX_;
            curY_ = mouseY_;
            // Ready-to-pour tilt (-24 degrees)
            curRotDeg_ += (-24.0f - curRotDeg_) * (std::min)(1.0f, dt * 14.0f);
            break;

        case FoodBoxState::Feeding: {
            feedTimer_ -= dt;
            curX_ = mouseX_;
            curY_ = mouseY_;
            if (feedTimer_ <= 0.0f) {
                feedTimer_ = 0.0f;
                state_ = FoodBoxState::Holding;
            } else {
                // Tip downward ~135 degrees like pouring from a shaker bottle + gentle shake
                const float progress = 1.0f - (feedTimer_ / kFeedShakeDuration);
                const float shake = std::sin(progress * 6.283185f * 2.5f) * (1.0f - progress * 0.35f);
                const float targetPourDeg = -135.0f + shake * 8.0f;
                curRotDeg_ += (targetPourDeg - curRotDeg_) * (std::min)(1.0f, dt * 28.0f);
                curY_ += std::fabs(shake) * 3.5f * dpiScale_;
            }
            break;
        }

        case FoodBoxState::ReturnToDock: {
            returnTimer_ += dt;
            const float t = EaseOutCubic(returnTimer_ / kReturnDuration);
            curX_ = returnStartX_ + (dockRect_.CenterX() - returnStartX_) * t;
            curY_ = returnStartY_ + (dockRect_.CenterY() - returnStartY_) * t;
            curRotDeg_ = returnStartRot_ * (1.0f - t);

            if (returnTimer_ >= kReturnDuration) {
                state_ = FoodBoxState::Docked;
                curX_ = dockRect_.CenterX();
                curY_ = dockRect_.CenterY();
                curRotDeg_ = 0.0f;
            }
            break;
        }
    }
}

void FoodBox::OnMouseMove(float x, float y) {
    mouseX_ = x;
    mouseY_ = y;

    // Include protruding lid in hover/click hitbox
    RectF hitRect = dockRect_;
    hitRect.top -= lidHeight_;
    hovered_ = (state_ == FoodBoxState::Docked) && hitRect.Contains(x, y);
    dropZoneHovered_ = IsHoldingOrFeeding() && dropZoneRect_.Contains(x, y);

    if (state_ == FoodBoxState::Holding || state_ == FoodBoxState::Feeding) {
        curX_ = x;
        curY_ = y;
    }
}

FoodBoxClickResult FoodBox::OnLeftClick(float x,
                                        float y,
                                        bool visible,
                                        float& outPourX,
                                        float& outPourY) {
    mouseX_ = x;
    mouseY_ = y;

    if (!visible) {
        if (state_ != FoodBoxState::Docked) {
            ForceDock();
        }
        return FoodBoxClickResult::None;
    }

    RectF hitRect = dockRect_;
    hitRect.top -= lidHeight_;

    if (state_ == FoodBoxState::Docked) {
        if (hitRect.Contains(x, y)) {
            state_ = FoodBoxState::Holding;
            curX_ = x;
            curY_ = y;
            hovered_ = false;
            return FoodBoxClickResult::PickedUp;
        }
        return FoodBoxClickResult::None;
    }

    if (state_ == FoodBoxState::Holding || state_ == FoodBoxState::Feeding) {
        // Method 2 to return box: left-click in bottom-left drop zone
        if (dropZoneRect_.Contains(x, y)) {
            BeginReturnToDock();
            return FoodBoxClickResult::ReturnedToDock;
        }

        // Sprinkle food from the tipped shaker lid mouth (~135 degrees down-left)
        state_ = FoodBoxState::Feeding;
        feedTimer_ = kFeedShakeDuration;
        curRotDeg_ = -135.0f;

        // Top lid center is at local (0, -(boxH*0.5 + lidH)) rotated by -135 deg:
        // dx = -0.7071 * R, dy = +0.7071 * R
        const float mouthDist = dockRect_.Height() * 0.5f + lidHeight_;
        outPourX = x - 0.7071f * mouthDist;
        outPourY = y + 0.7071f * mouthDist;
        return FoodBoxClickResult::Fed;
    }

    return FoodBoxClickResult::None;
}

bool FoodBox::OnRightClick(bool visible) {
    if (!visible) {
        ForceDock();
        return false;
    }

    // Method 1 to return box: right-click anywhere on Desktop
    if (state_ == FoodBoxState::Holding || state_ == FoodBoxState::Feeding) {
        BeginReturnToDock();
        return true;
    }
    return false;
}

void FoodBox::ForceDock() {
    state_ = FoodBoxState::Docked;
    curX_ = dockRect_.CenterX();
    curY_ = dockRect_.CenterY();
    curRotDeg_ = 0.0f;
    hoverLift_ = 0.0f;
    feedTimer_ = 0.0f;
    returnTimer_ = 0.0f;
    hovered_ = false;
    dropZoneHovered_ = false;
    dropZoneAlpha_ = 0.0f;
}

void FoodBox::BeginReturnToDock() {
    state_ = FoodBoxState::ReturnToDock;
    returnTimer_ = 0.0f;
    returnStartX_ = curX_;
    returnStartY_ = curY_;
    returnStartRot_ = curRotDeg_;
    dropZoneHovered_ = false;
}

FoodBoxRenderState FoodBox::GetRenderState() const {
    FoodBoxRenderState rs{};
    rs.state = state_;
    rs.centerX = curX_;
    rs.centerY = curY_;
    rs.width = dockRect_.Width();
    rs.height = dockRect_.Height();
    rs.lidHeight = lidHeight_;
    rs.rotationDeg = curRotDeg_;
    rs.hoverLift = hoverLift_;
    rs.hovered = hovered_;
    rs.dockRect = dockRect_;
    rs.dropZoneRect = dropZoneRect_;
    rs.dropZoneAlpha = dropZoneAlpha_;
    rs.dropZoneHovered = dropZoneHovered_;
    return rs;
}

} // namespace aq
