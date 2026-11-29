#version 430 core

in vec2 localPos;
in vec4 color;

layout(location = 0) out vec4 FragColor;

void main() {
    vec2 d = localPos * 3.0;

    float weight = exp(-0.5 * dot(d, d));

    FragColor = vec4(color.rgb, color.a * weight);
}