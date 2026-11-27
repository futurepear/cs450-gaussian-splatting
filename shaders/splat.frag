#version 430 core

in vec2 gaussianCoord;
flat in vec4 gaussianColor;

layout(location = 0) out vec4 FragColor;

void main() {


    FragColor = vec4(0, 0, 0, 0);
}