#pragma once
#include <cmath>
#include <algorithm>

// Dimensionless spring compression. 0 = natural size; negative = compressed.
// Semi-implicit Euler integrated with capped substeps to prevent visible jumps.
struct IslandSpring {
    float offset = 0.0f;
    float velocity = 0.0f;
    bool pressed = false;
    void reset() { offset = 0.0f; velocity = 0.0f; pressed = false; }
    void step(float dt) {
        dt = std::clamp(dt, 0.0f, 0.05f);
        while (dt > 0.0f) {
            const float h = std::min(dt, 1.0f / 120.0f);
            const float target = pressed ? -0.080f : 0.0f;
            const float acceleration = (target - offset) * 520.0f - velocity * 29.0f;
            velocity += acceleration * h;
            offset += velocity * h;
            dt -= h;
        }
        offset = std::clamp(offset, -0.095f, 0.035f);
    }
};
