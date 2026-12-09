#version 330 core

// Procedural round sprite: soft falloff from the center, no texture needed.

in vec2 vUV;
in vec4 vColor;

out vec4 FragColor;

void main() {
    float r = length(vUV);
    if (r > 1.0) discard;
    float a = 1.0 - smoothstep(0.0, 1.0, r);
    FragColor = vec4(vColor.rgb, vColor.a * a);
}
