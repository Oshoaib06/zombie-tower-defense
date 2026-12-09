#version 330 core

layout(location = 0) in vec3 aPos;

uniform mat4 uViewProj;  // view without translation

out vec3 vDir;

void main() {
    vDir = aPos;
    vec4 p = uViewProj * vec4(aPos, 1.0);
    // z = w -> depth = 1.0 after the perspective divide: the sky is always at the far plane.
    gl_Position = p.xyww;
}
