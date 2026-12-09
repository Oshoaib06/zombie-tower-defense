#version 330 core

// Billboard particles: each instance is a quad that always faces the camera.
// The corner offset is applied along the camera's right/up axes in world space.

layout(location = 0) in vec2 aCorner;        // (-0.5..0.5, -0.5..0.5)
layout(location = 1) in vec4 aPositionSize;  // xyz = center, w = size
layout(location = 2) in vec4 aColor;

uniform mat4 uViewProj;
uniform vec3 uCamRight;
uniform vec3 uCamUp;

out vec2 vUV;
out vec4 vColor;

void main() {
    vec3 world = aPositionSize.xyz + (uCamRight * aCorner.x + uCamUp * aCorner.y) * aPositionSize.w;
    vUV = aCorner * 2.0;  // -1..1
    vColor = aColor;
    gl_Position = uViewProj * vec4(world, 1.0);
}
