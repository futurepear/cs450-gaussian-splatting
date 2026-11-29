#version 430 core

struct Gaussian {
    vec4 position;
    vec4 scale;
    vec4 rotation;
    vec4 color; 
};

layout(std430, binding = 0) readonly buffer GaussianBuffer {
    Gaussian gaussians[];
};

uniform mat4 view;
uniform mat4 projection;
uniform vec2 screenSize;

out vec2 gaussianCoord;
flat out vec4 gaussianColor;

void main() {
    Gaussian g = gaussians[gl_VertexID];

    gl_Position = projection * view * vec4(g.position.xyz, 1.0); 
}