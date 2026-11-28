#pragma once

#include "ply.h"
#include <cstddef>
#include <vector>
#include <stdexcept>

#define PROP(name, offset) \
    { const_cast<char*>(name), Float32, Float32, \
      (int)(offset), PLY_SCALAR, 0, 0, 0 }

struct RawGaussian {
    float x, y, z;

    float f_dc[3];

    float opacity;
    float scale[3];
    float rotation[4];
};


PlyProperty gaussianProperties[] = {
    PROP("x", offsetof(RawGaussian, x)),
    PROP("y", offsetof(RawGaussian, y)),
    PROP("z", offsetof(RawGaussian, z)),

    PROP("f_dc_0", offsetof(RawGaussian, f_dc[0])),
    PROP("f_dc_1", offsetof(RawGaussian, f_dc[1])),
    PROP("f_dc_2", offsetof(RawGaussian, f_dc[2])),

    PROP("opacity", offsetof(RawGaussian, opacity)),

    PROP("scale_0", offsetof(RawGaussian, scale[0])),
    PROP("scale_1", offsetof(RawGaussian, scale[1])),
    PROP("scale_2", offsetof(RawGaussian, scale[2])),

    PROP("rot_0", offsetof(RawGaussian, rotation[0])),
    PROP("rot_1", offsetof(RawGaussian, rotation[1])),
    PROP("rot_2", offsetof(RawGaussian, rotation[2])),
    PROP("rot_3", offsetof(RawGaussian, rotation[3]))
};

#undef PROP


std::vector<RawGaussian> readGaussianSplatPLY(const char* path) {
    FILE* file = fopen(path, "rb");

    if (!file)
        throw std::runtime_error("Failed to open PLY file");

    PlyFile* ply = read_ply(file);

    if (!ply) {
        fclose(file);
        throw std::runtime_error("Failed to parse PLY file");
    }

    int count;
    char* name = setup_element_read_ply(ply, 0, &count);

    if (!name || !equal_strings(name, "vertex") ||
        ply->file_type == PLY_BINARY_BE) {
        close_ply(ply);
        free_ply(ply);
        throw std::runtime_error("Unsupported PLY layout");
    }

    for (auto& prop : gaussianProperties) {
        ply_get_property(ply, name, &prop);
    }

    std::vector<RawGaussian> gaussians(count);

    for (int i = 0; i < count; i++) {
        get_element_ply(ply, &gaussians[i]);
    }

    close_ply(ply);
    free_ply(ply);

    return gaussians;
}