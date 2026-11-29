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

    g.rotation = glm::normalize(
        glm::vec4(raw.rotation[1],raw.rotation[2],raw.rotation[3],raw.rotation[0])
    );

    //recovers RGB from ( RGB-0.5 )/ SH_C0
    g.color = glm::vec4(
        glm::clamp(0.5f + SH_C0 * raw.f_dc[0], 0.0f, 1.0f),
        glm::clamp(0.5f + SH_C0 * raw.f_dc[1], 0.0f, 1.0f),
        glm::clamp(0.5f + SH_C0 * raw.f_dc[2], 0.0f, 1.0f),
        1.0f / (1.0f + std::exp(-raw.opacity))
    );

    return g;
}