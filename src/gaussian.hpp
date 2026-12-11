#pragma once

#include <glm/glm.hpp>
#include <cmath>

#include "read_splat.hpp"

struct alignas(16) Gaussian {
    glm::vec4 position;
    glm::vec4 scale;
    glm::vec4 rotation;
    glm::vec4 color;
};

Gaussian convertGaussian(const RawGaussian& raw) {
    constexpr float SH_C0 = 0.28209479177387814f;

    Gaussian g;

    g.position = glm::vec4(raw.x, raw.y, raw.z, 1.0f);

    //stored in log scale raw
    g.scale = glm::vec4(std::exp(raw.scale[0]), std::exp(raw.scale[1]), std::exp(raw.scale[2]), 0.0f);

    // Convert PLY (w, x, y, z) to shader (x, y, z, w). Use double for the squared norm.
    const glm::dvec4 rotation(raw.rotation[1], raw.rotation[2], raw.rotation[3], raw.rotation[0]);
    const double lengthSquared = glm::dot(rotation, rotation);
    g.rotation = (lengthSquared > 0.0 && std::isfinite(lengthSquared))
        ? glm::vec4(rotation / std::sqrt(lengthSquared))
        : glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);

    const float opacityExp = std::exp(-std::abs(raw.opacity));
    const float opacity = (raw.opacity >= 0.0f ? 1.0f : opacityExp) / (1.0f + opacityExp);

    //recovers RGB from ( RGB-0.5 )/ SH_C0
    g.color = glm::vec4(
        glm::clamp(0.5f + SH_C0 * raw.f_dc[0], 0.0f, 1.0f),
        glm::clamp(0.5f + SH_C0 * raw.f_dc[1], 0.0f, 1.0f),
        glm::clamp(0.5f + SH_C0 * raw.f_dc[2], 0.0f, 1.0f),
        opacity
    );

    return g;
}