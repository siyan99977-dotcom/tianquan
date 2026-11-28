#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>

// V6: ratios measured from user-provided screenshot (698x1536 pixels).
// The pill is approximately 305x56 px at (196,17), a 5.45:1 capsule.
// Use the *short* screen edge in BOTH orientations so landscape is the same
// capsule rotated, rather than 30% of the long screen edge.
// Dimensions below are the unrotated, horizontal capsule.
struct HxIslandDimensions {
    float width;
    float height;
};

inline HxIslandDimensions hx_island_dimensions(float screen_w, float screen_h) {
    if (screen_w <= 0.0f || screen_h <= 0.0f) return {0.0f, 0.0f};
    const float short_edge = std::min(screen_w, screen_h);
    // 高度沿用原设计的 56/698；宽度改按苹果灵动岛比例（约 3.4:1），
    // 原设计 305/698（5.45:1）太宽，横跨整条状态栏会挡界面。
    const float h = short_edge * (56.0f / 698.0f);
    return {h * 3.40f, h};
}

struct HxIslandPlacement {
    bool landscape;
    float center_x;
    float center_y;
};

inline HxIslandPlacement hx_island_placement(float screen_w, float screen_h,
                                            float top_px,
                                            HxIslandDimensions dims) {
    const bool landscape = screen_w > screen_h;
    // Negative top_px means auto placement using reference-image top margin.
    const float inset = top_px >= 0.0f ? top_px :
                        std::min(screen_w, screen_h) * (17.0f / 698.0f);
    const float half_long = dims.width * 0.5f;
    const float half_short = dims.height * 0.5f;
    if (landscape) {
        // In landscape, physical camera side: left-middle of screen.
        return {true,
            std::clamp(inset + half_short, half_short,
                       std::max(half_short, screen_w - half_short)),
            std::clamp(screen_h * 0.50f, half_long,
                       std::max(half_long, screen_h - half_long))};
    }
    return {false,
        std::clamp(screen_w * 0.50f, half_long,
                   std::max(half_long, screen_w - half_long)),
        std::clamp(inset + half_short, half_short,
                   std::max(half_short, screen_h - half_short))};
}

struct HxIslandTypography { float title; float status; float dot; };
inline HxIslandTypography hx_island_typography(HxIslandDimensions dims) {
    // Capsule thickness determines typography in both orientations.
    return {
        std::clamp(dims.height * 0.40f, 12.0f, 46.0f),
        std::clamp(dims.height * 0.19f, 9.0f, 23.0f),
        std::clamp(dims.height * 0.15f, 3.0f, 16.0f)
    };
}
// No animation in idle state: 15 fps minimizes Vulkan present + CPU overhead.
// Touch spring is still rendered at 60 fps. Worker state is visually static.
inline int hx_select_fps(bool pressed, float displacement, float velocity, bool busy) {
    if (pressed || std::fabs(displacement) > 0.0025f || std::fabs(velocity) > 0.025f)
        return 60;
    return busy ? 24 : 15;
}

// Require the new dimensions/orientation to remain stable before recreating
// SurfaceFlinger + Vulkan swapchain. Prevents repeated reinitialization while
// the display reports transient sizes during a rotation.
struct HxRotationDebouncer {
    using Clock = std::chrono::steady_clock;
    int candidate_w = 0;
    int candidate_h = 0;
    int candidate_orientation = -1;
    bool pending = false;
    Clock::time_point observed_at{};

    void reset() { pending = false; }
    bool stable(bool resize_required, int w, int h, int orientation,
                Clock::time_point now,
                std::chrono::milliseconds hold = std::chrono::milliseconds(320)) {
        if (!resize_required || w <= 0 || h <= 0) {
            reset();
            return false;
        }
        if (!pending || candidate_w != w || candidate_h != h ||
            candidate_orientation != orientation) {
            candidate_w = w;
            candidate_h = h;
            candidate_orientation = orientation;
            observed_at = now;
            pending = true;
            return false;
        }
        return now - observed_at >= hold;
    }
};
