#version 430 core

in vec2 localPos;
in vec4 color;
flat in mat2 invCov2d;

layout(location = 0) out vec4 FragColor;

void main() {
    float d2 = dot(localPos, invCov2d * localPos);

    if (d2 > 9.0)
        discard;

    float weight = exp(-0.5 * d2);

    FragColor = vec4(color.rgb, color.a * weight);
}