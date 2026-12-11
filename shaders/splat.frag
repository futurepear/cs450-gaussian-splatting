#version 430 core

in vec2 localPos;
in vec4 color;
flat in mat2 invCov2d;

layout(location = 0) out vec4 FragColor;

void main() {
    float d2 = dot(localPos, invCov2d * localPos);

    if (!(d2 >= 0.0 && d2 <= 9.0))
        discard;

    float weight = exp(-0.5 * d2);

    float alpha = min(0.99, color.a * weight);
    if (alpha < 1.0 / 255.0)
        discard;

    FragColor = vec4(color.rgb, alpha);
}