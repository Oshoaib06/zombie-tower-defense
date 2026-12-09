#version 330 core

// One direction of a separable 9-tap Gaussian blur.
// Weights are a normalized Gaussian (sigma ~ 2 texels).

in vec2 vUV;
uniform sampler2D uImage;
uniform bool uHorizontal;
out vec4 FragColor;

const float weights[5] = float[](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);

void main() {
    vec2 texel = 1.0 / vec2(textureSize(uImage, 0));
    vec2 dir = uHorizontal ? vec2(texel.x, 0.0) : vec2(0.0, texel.y);
    vec3 sum = texture(uImage, vUV).rgb * weights[0];
    for (int i = 1; i < 5; ++i) {
        sum += texture(uImage, vUV + dir * float(i)).rgb * weights[i];
        sum += texture(uImage, vUV - dir * float(i)).rgb * weights[i];
    }
    FragColor = vec4(sum, 1.0);
}
