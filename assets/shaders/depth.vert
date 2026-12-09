#version 330 core

// Shadow pass: only positions, transformed into the light's clip space.

layout(location = 0) in vec3 aPos;
layout(location = 3) in mat4 aInstanceModel;

uniform bool uInstanced;
uniform mat4 uModel;
uniform mat4 uLightSpace;
uniform float uTime;
uniform float uSway;  // must match phong.vert so shadows move with the leaves

void main() {
    mat4 model = uInstanced ? aInstanceModel : uModel;
    vec4 world = model * vec4(aPos, 1.0);
    if (uSway > 0.0) {
        float gust = sin(uTime * 1.7 + world.x * 0.35 + world.z * 0.27) + 0.4 * sin(uTime * 4.1 + world.z);
        world.xz += vec2(1.0, 0.45) * gust * uSway * clamp(aPos.y + 0.5, 0.0, 1.0);
    }
    gl_Position = uLightSpace * world;
}
