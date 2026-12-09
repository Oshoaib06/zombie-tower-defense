#version 330 core

// Flat-colored geometry: overlays, health bars, tracers, range circles.

layout(location = 0) in vec3 aPos;

uniform mat4 uModel;
uniform mat4 uViewProj;

void main() {
    gl_Position = uViewProj * uModel * vec4(aPos, 1.0);
}
