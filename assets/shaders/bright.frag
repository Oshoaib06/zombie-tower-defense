#version 330 core

// Bloom bright pass: keeps the part of each pixel brighter than the threshold.
// A soft knee avoids a hard edge between glowing and non-glowing areas.

in vec2 vUV;
uniform sampler2D uScene;
uniform float uThreshold;
out vec4 FragColor;

void main() {
    vec3 c = texture(uScene, vUV).rgb;
    float brightness = max(c.r, max(c.g, c.b));
    float knee = uThreshold * 0.5;
    float soft = clamp(brightness - uThreshold + knee, 0.0, 2.0 * knee);
    soft = soft * soft / (4.0 * knee + 1e-4);
    float contribution = max(soft, brightness - uThreshold) / max(brightness, 1e-4);
    FragColor = vec4(c * contribution, 1.0);
}
